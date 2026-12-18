#ifndef PLC_MQTT_H
#define PLC_MQTT_H

/*
 * plc_mqtt.h - Layer 3 (PLC Application Services)
 *
 * MQTT Publish configuration (docs/plc_mqtt_design.md). SimplePLC only does
 * the LOGIC and HOLDS the data: there is no network client in this library
 * (decision 31). This header covers step E.2 (the configuration blocks,
 * their draft + COMMIT cycle, the Modbus register access and the status
 * block), step E.3 (the Flash image: plc_mqtt_outbound/broker_export/import, stored by
 * plc_rule_flash inside the Rule Table record) and step E.4 (the publish
 * scan: plc_mqtt_scan() decides WHEN a block fires and renders the payload;
 * the host's publish callback, registered with splc_mqtt_register(), does the
 * actual network send).
 *
 * Register map (MQTT map v2, splc_mqtt_wire.h):
 *   0x2000 + i*0x140 (i = 0..15) Outbound slot i, 320 registers (64 header + 256 template)   R/W
 *                                the 16 slots are ONE window, 0x2000..0x33FF
 *   0x3800..0x3853               Broker config, 84 registers       R/W
 *   0x3854..0x385F               Broker status, 12 registers       RO
 *   0x3860..0x387F               Last Will (LWT), 32 registers     R/W   (SPLC-SPEC-MQTT-004, see below)
 *   0x3900 + i*0x30 (i = 0..15)  HTTP Custom Headers of slot i, 48 registers, up to 0x3BFF   R/W
 * The old windows (0x0C00, 0x0E00, 0x1800) are gone, with no compatibility. The commit of ALL the MQTT
 * configuration (publish, subscribe, broker, Will) is 0x38E0, handled by plc_modbus_cfg.c.
 *
 * Staging (same idea as plc_fb, Step 8b):
 *   Host writes do NOT touch the running config. They go to a DRAFT and each
 *   block the Host wrote (any register of it) is flagged. The running config
 *   -- what FC03 returns -- only changes at COMMIT:
 *     plc_mqtt_validate_draft() : checks the WHOLE draft; false = reject the
 *                                 COMMIT, nothing was changed.
 *     plc_mqtt_commit_draft()   : flagged blocks take their draft content,
 *                                 blocks NOT written this time KEEP the
 *                                 running config (unlike plc_fb).
 *     plc_mqtt_discard_draft()  : throw the draft away.
 *   The draft is also dropped by plc_mqtt_init() (boot) and
 *   plc_mqtt_clear_all() (CLEAR_RULES / FACTORY_RESET).
 *
 * The Last Will region (0x3860..0x387F) is staged the same way as the broker region: its own
 * draft + draft bit, checked in plc_mqtt_validate_draft(), promoted in plc_mqtt_commit_draft(),
 * kept by a COMMIT that did not write it. Layout (offsets inside the 32 registers):
 *   +0        control: bit0 Enabled, bit1 Retain, bits2..3 QoS (0..2); the other bits are stored as written
 *   +1..+16   topic, 32 characters, two per register, first character in the high byte
 *   +17..+31  payload, 30 characters, same packing
 * COMMIT rule: Enabled=1 -> topic not empty, printable ASCII (0x20..0x7E) without the MQTT
 * wildcards '+' and '#', payload printable ASCII (it may be empty), QoS <= 2. Enabled=0 -> nothing
 * is checked and the content is kept as written. The layout was derived from the App's
 * MqttWillConfigCodec (no ICD yet) -- if the ICD differs, only plc_mqtt.c needs to follow.
 *
 * Content errors are caught at COMMIT, not at write time: the broker region
 * and the telemetry blocks always ACK a write that stays inside the map.
 *
 * Wire format: every register is stored as the 16-bit word the Host sent
 * (High Word first for 32-bit values, two characters per register with the
 * first character in the high byte). Nothing depends on the MCU endianness.
 *
 * Threading: single-threaded, engine context only (decision 31). Every
 * splc_mqtt_* function below must be called from the task that runs
 * plc_engine_poll().
 *
 * This file is transport-agnostic: it does not include nanomodbus.h.
 * plc_modbus_cfg.c maps the write results onto Modbus exceptions.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "splc_opt.h"
#include "splc_config_block.h"

#if SPLC_MQTT_ENABLE

#include "splc_mqtt_wire.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Outbound slots 0..15: one window of 5120 registers. plc_mqtt_telemetry_read/_write reach 0..5119; a
 * request that runs past 0x33FF is BAD_ADDRESS (0x3400 is the Subscribe area). */
#define PLC_MQTT_TELEMETRY_BASE      ((unsigned)SPLC_MODBUS_REG_MQTT_PUB_BASE)   /* 0x2000 */
#define PLC_MQTT_TELEMETRY_REGS      ((unsigned)SPLC_MQTT_PUB_REGS)              /* 5120 */
#define PLC_MQTT_BROKER_BASE         ((unsigned)SPLC_MODBUS_REG_MQTT_BROKER_BASE) /* 0x3800 */
#define PLC_MQTT_BROKER_CFG_REGS     ((unsigned)SPLC_OFF_BK_STATUS)  /* default 84: 0x3800..0x3853, writable */
#define PLC_MQTT_BROKER_REGS         ((unsigned)SPLC_BK_REGS)        /* default 96: 0x3800..0x385F, incl. 12 RO status registers */
#define PLC_MQTT_WILL_BASE           ((unsigned)SPLC_MODBUS_REG_MQTT_WILL_BASE)  /* 0x3860 */
#define PLC_MQTT_WILL_REGS           ((unsigned)SPLC_WL_REGS)        /* default 32: 0x3860..0x387F */

#define PLC_MQTT_WILL_CTRL_ENABLED_BIT  0x0001U
#define PLC_MQTT_WILL_CTRL_RETAIN_BIT   0x0002U
#define PLC_MQTT_WILL_CTRL_QOS_MASK     0x000CU
#define PLC_MQTT_WILL_CTRL_QOS_SHIFT    2U
#define PLC_MQTT_WILL_TOPIC_MAX_CHARS   ((unsigned)SPLC_CFG_WILL_TOPIC_CHARS)    /* default 32: +1..+16 */
#define PLC_MQTT_WILL_PAYLOAD_MAX_CHARS ((unsigned)SPLC_CFG_WILL_PAYLOAD_CHARS)  /* default 30: +17..+31 */

/* ------------------------------------------------------------------ lifecycle */

/* Boot: every block DISABLED, broker "not configured", draft dropped,
 * generation 0, counters 0. Call once, before plc_rule_flash_load(). */
void plc_mqtt_init(void);

/* ------------------------------------------------------------------ Modbus access */

/* FC03 of `quantity` registers starting at `offset` (0..2559) inside the
 * publish area. Returns the RUNNING config. offset + quantity must stay
 * inside the area (the caller clamps each pass). */
void plc_mqtt_telemetry_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out);

/* FC03 inside the broker area, offset 0..95. Returns the RUNNING config with
 * the password registers (offset 68..83) read as 0, followed by the live
 * status registers (offset 84..95). */
void plc_mqtt_broker_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out);

typedef enum {
    PLC_MQTT_WRITE_OK = 0,
    PLC_MQTT_WRITE_BAD_ADDRESS,    /* -> Modbus 0x02 */
    PLC_MQTT_WRITE_VALUE           /* -> Modbus 0x03 (only the commit register: a wrong magic) */
} plc_mqtt_write_result_t;

/* FC16 (FC06 arrives as quantity 1) into the DRAFT. A request that runs past
 * the end of the area is BAD_ADDRESS and changes nothing. No content check
 * here (see "Content errors" above). */
plc_mqtt_write_result_t plc_mqtt_telemetry_write(uint16_t offset, uint16_t quantity,
                                                 const uint16_t *registers);

/* Same for the broker area, offset 0..95. A write that covers the read-only
 * status registers (84..95) is accepted and those registers are skipped. */
plc_mqtt_write_result_t plc_mqtt_broker_write(uint16_t offset, uint16_t quantity,
                                              const uint16_t *registers);

/* FC03 inside the Last Will area, offset 0..31 (0x3860..0x387F): the RUNNING Will. */
void plc_mqtt_will_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out);

/* FC16 (FC06 as quantity 1) into the Last Will DRAFT, offset 0..31. A request that runs past
 * the end of the area is BAD_ADDRESS and changes nothing. No content check here. */
plc_mqtt_write_result_t plc_mqtt_will_write(uint16_t offset, uint16_t quantity,
                                            const uint16_t *registers);

/* HTTP Custom Headers of the 16 slots: 0x3900..0x3BFF, 48 registers per slot (95 characters + NUL).
 * Same draft / COMMIT (0x38E0) path as the slots. A slot that is not an enabled HTTP slot must have all
 * 48 registers at 0, otherwise COMMIT refuses with code 5 (SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO). */
#ifdef SPLC_BOARD_PROFILE_H
#define PLC_MQTT_HEADERS_BASE        ((unsigned)SPLC_BASE_HEADERS)
#else
#define PLC_MQTT_HEADERS_BASE        0x3900U
#endif
/* One Headers window per Pub/HTTP slot; its length follows SPLC_CFG_HDR_CHARS (formula, section 4.7). Default 768. */
#define PLC_MQTT_HEADERS_REGS        ((unsigned)(SPLC_MQTT_MAX_TELEMETRY_BLOCKS * SPLC_STRIDE_HEADERS))

/* FC03, offset 0..767: the RUNNING Headers. */
void plc_mqtt_headers_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out);

/* FC16 (FC06 as quantity 1) into the DRAFT. A request that runs past 0x3BFF is BAD_ADDRESS. */
plc_mqtt_write_result_t plc_mqtt_headers_write(uint16_t offset, uint16_t quantity, const uint16_t *registers);

/* The 48 RUNNING Headers registers of slot i (0..15), for plc_http. */
const uint16_t *plc_mqtt_headers(unsigned i);

/* ------------------------------------------------------------------ COMMIT */

/* Check the whole draft (blocks/broker the Host wrote this time; the rest of
 * the running config is not re-checked). true also when nothing was written.
 * Changes nothing. */
bool plc_mqtt_validate_draft(void);

/* Promote the draft to the running config (call only after
 * plc_mqtt_validate_draft() returned true). Clears the draft. */
void plc_mqtt_commit_draft(void);

/* Drop the draft and its flags; the running config is untouched. */
void plc_mqtt_discard_draft(void);

/* ------------------------------------------------------------------ Flash image (step E.3) */

/* Outbound image: the 64-register HEADER (+0..+63) of the 16 slots, 16 x 128 B = 2048 B, slot 0 first.
 * Each register is big-endian, exactly the word FC03 returns. */
/* mặc định 2048; SPLC_CONFIG_FLASH_* còn cố định (M3), lệch thì build firmware báo */
#define PLC_MQTT_FLASH_SIZE   ((unsigned)(SPLC_MQTT_MAX_TELEMETRY_BLOCKS * SPLC_MQTT_PUB_HEADER_REGS * 2))

/* Payload image: the template registers of every slot, SLOTS x TMPL_BYTES (default 16 x 512 = 8192 B),
 * kept in the Payload region (SPLC_FLASH_STORE_PAYLOAD_NUM sectors). */
#define PLC_MQTT_TMPL_FLASH_SIZE   ((unsigned)(SPLC_MQTT_MAX_TELEMETRY_BLOCKS * SPLC_CFG_TMPL_BYTES))

/* Broker image: 96 registers = 192 B, the 12 status registers stored as zero. */
#define PLC_MQTT_BROKER_FLASH_SIZE   (PLC_MQTT_BROKER_REGS * 2U)   /* default 192 */

/* Last Will image: 32 registers x 2 B, big-endian, exactly the words FC03 returns. It is a
 * SEPARATE section of the Config record (SPLC_CONFIG_FLASH_BIT_WILL) and
 * is not part of the broker image above.
 * plc_config_flash.c cross-checks the size with SPLC_CONFIG_FLASH_WILL_SIZE. */
#define PLC_MQTT_WILL_FLASH_SIZE   (PLC_MQTT_WILL_REGS * 2U)       /* default 64 */
#if SPLC_MQTT_CLUSTER_DEFAULT
_Static_assert(PLC_MQTT_BROKER_CFG_REGS == 84U && PLC_MQTT_BROKER_REGS == 96U && PLC_MQTT_WILL_REGS == 32U &&
               PLC_MQTT_BROKER_FLASH_SIZE == 192U && PLC_MQTT_WILL_FLASH_SIZE == 64U, "Broker/Will mac dinh phai bang V3");
#endif

/* Headers image: 16 slots x 96 B, a separate section of the Config record (bit 0x0200). */
#define PLC_MQTT_HEADERS_FLASH_SIZE   (PLC_MQTT_HEADERS_REGS * 2U)   /* default 1536 */
/* Firmware shares the Headers slot count with Pub/HTTP; table 0x0A40 reports HDR_SLOTS, so they must agree. */
/* Same for the Payload image: it is sized from PUB_SLOTS (plc_payload_flash.h), the firmware from the constant. */
_Static_assert(SPLC_CFG_PUB_SLOTS == SPLC_MQTT_MAX_TELEMETRY_BLOCKS, "PUB_SLOTS must equal the firmware slot count");
_Static_assert(SPLC_CFG_HDR_SLOTS == SPLC_MQTT_MAX_TELEMETRY_BLOCKS, "Headers: slot count must equal the Pub/HTTP slot count");
#if SPLC_CFG_HDR_CHARS == 95 && SPLC_MQTT_MAX_TELEMETRY_BLOCKS == 16
_Static_assert(PLC_MQTT_HEADERS_REGS == 768U && PLC_MQTT_HEADERS_FLASH_SIZE == 1536U, "Headers mac dinh phai bang V3");
#endif

/* Serialise the RUNNING Headers into `out` (PLC_MQTT_HEADERS_FLASH_SIZE bytes). */
void plc_mqtt_headers_export(uint8_t *out);

/* Load plc_mqtt_headers_export(); call AFTER plc_mqtt_outbound_import() (which empties the Headers).
 * Checked like COMMIT against the running slots; on failure nothing changes and false is returned. */
bool plc_mqtt_headers_import(const uint8_t *in);

/* Serialise the RUNNING slot headers (never the draft) into `out` (PLC_MQTT_FLASH_SIZE bytes). */
void plc_mqtt_outbound_export(uint8_t *out);

/* Registers +64..+319 of the RUNNING slots into `out` (PLC_MQTT_TMPL_FLASH_SIZE bytes). */
void plc_mqtt_tmpl_export(uint8_t *out);

/* Load plc_mqtt_outbound_export() together with plc_mqtt_tmpl_export(); `tmpl` NULL = all zero (the
 * caller disables the slots when the Payload sector is not valid). Every slot is checked with the same
 * rules as COMMIT; if one fails, NOTHING is applied and false is returned. Any draft is dropped. */
bool plc_mqtt_outbound_import(const uint8_t *hdr, const uint8_t *tmpl);

/* Serialise the RUNNING broker into `out` (PLC_MQTT_BROKER_FLASH_SIZE bytes). The password IS stored
 * (clear text in Flash; reading it back over Modbus still returns 0). */
void plc_mqtt_broker_export(uint8_t *out);

/* Load plc_mqtt_broker_export(), same rules as COMMIT; the 12 status registers must be zero. On
 * failure the running broker is left as it was. `generation` moves as for a COMMIT. Any draft is
 * dropped. */
bool plc_mqtt_broker_import(const uint8_t *in);

/* The 320 RUNNING registers of Outbound slot i (0..15), for plc_http. */
const uint16_t *plc_mqtt_slot(unsigned i);

/* The {device} token: the broker client_id, or the default device name while it is empty. */
#define PLC_MQTT_DEVICE_NAME_MAX   32U
void plc_mqtt_device_name(char out[PLC_MQTT_DEVICE_NAME_MAX + 1U]);

/* Why the last plc_mqtt_validate_draft() refused (SPLC_MQTT_COMMIT_ERR_*, 0 = it did not). */
uint8_t plc_mqtt_last_error(void);

/* MQTT Commit & Status Control, 0x38E0..0x38E5 (6 registers; 0x38E6 too in a build with SPLC_TCP_ENABLE = 1): the
 * commit of ALL the MQTT configuration (publish, subscribe, broker, Will) and of the TCP Client blocks.
 * The rule COMMIT 0xA000 no longer touches any of it. +6 (TCP build only) = active TCP blocks, read-only.
 *   +0 write 0xA5A5 = commit (reads 0)   +1 status   +2 error code   +3 active pub   +4 active sub   +5 active HTTP
 * A commit checks publish + broker + Will, then subscribe; if any fails NOTHING is applied and all the
 * drafts are dropped. On success the drafts become running and `save` (plc_rule_flash_save) is called;
 * a failed save keeps status SUCCESS and sets error SPLC_MQTT_COMMIT_ERR_FLASH, like 0xA000 does.
 * Write: only +0, quantity 1 (BAD_ADDRESS otherwise: +1..+5 are read-only); a value other than 0xA5A5
 * is PLC_MQTT_WRITE_VALUE and changes nothing. `save` may be NULL. */
#define PLC_MQTT_COMMIT_BASE   ((unsigned)SPLC_MODBUS_REG_MQTT_COMMIT_BASE)   /* 0x38E0 */
#if SPLC_TCP_ENABLE
#define PLC_MQTT_COMMIT_REGS   ((unsigned)SPLC_MQTT_COMMIT_REGS_TCP)          /* 7: +6 = active TCP blocks (RO) */
#else
#define PLC_MQTT_COMMIT_REGS   ((unsigned)SPLC_MQTT_COMMIT_REGS)              /* 6 */
#endif
void plc_mqtt_commit_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out);
plc_mqtt_write_result_t plc_mqtt_commit_write(uint16_t offset, uint16_t quantity, const uint16_t *registers,
                                              bool (*save)(void));

/* Number of RUNNING publish blocks that are enabled (0..16): the MQTT Commit & Status register
 * ACTIVE_PUB_COUNT. A running block is always valid. */
unsigned plc_mqtt_active_count(void);

/* Serialise the RUNNING Last Will (never the draft) into `out` (PLC_MQTT_WILL_FLASH_SIZE bytes). */
void plc_mqtt_will_export(uint8_t *out);

/* true when the running Will is all-zero (= nothing configured): plc_rule_flash then leaves the
 * Will section out of the record, so the record stays what it was before the Will existed. */
bool plc_mqtt_will_is_default(void);

/* Load an image written by plc_mqtt_will_export(), same rules as COMMIT (a Will with Enabled=1 and
 * a bad topic/QoS is refused: nothing is applied, false is returned). On success the running Will is
 * replaced, `generation` moves if its content changed, and any Will draft is dropped. */
bool plc_mqtt_will_import(const uint8_t *in);

/* CLEAR_RULES / FACTORY_RESET: every slot (0..15), template included, cleared and DISABLED, broker "not configured"
 * (generation moves if app_configured was true), draft dropped. */
void plc_mqtt_clear_all(void);

/* ------------------------------------------------------------------ publish scan (step E.4) */

/*
 * Called once per engine scan cycle, right after output_scan() and NOT while
 * a diag session suspends the rule engine (decision Q4: the values are then
 * forced by the Host, not real data). now_ms = the scan's tick (unsigned
 * arithmetic, safe across the 32-bit rollover).
 *
 * Does nothing until a publish callback is registered AND the broker is
 * READY: status.flags has CONNECTED and status.generation == generation (the
 * connection was built from the config the library holds now). While not
 * ready nothing is queued: data from that time is dropped and the first
 * publish after the broker becomes ready carries the then-current values.
 *
 * At most ONE publish per call, blocks served round-robin. A block is active
 * when ENABLED and (en_tag_index == 0xFFFF or that tag != 0). It fires when
 *   - it has not published since it became active (boot, reconnect, a COMMIT
 *     that rewrote the block, enable tag going 0 -> non-zero): once, so the
 *     cloud gets a baseline value; or
 *   - ON_CHANGE: any bound tag differs from the value last published;
 *     COV: any bound tag moved by >= its threshold (ceil(deadband * 10^dec),
 *     fixed at COMMIT); PERIODIC: interval_ms elapsed since the last publish.
 * When the callback returns < 0 nothing is recorded as published and the
 * block is tried again after SPLC_MQTT_RETRY_MS.
 */
void plc_mqtt_scan(uint32_t now_ms);

/* Publish callback registered by the Host (netif_add style, decision 16).
 * Runs in the engine context and must NOT block. `payload` is NUL-terminated,
 * len = strlen(payload); the buffer is reused right after the call, so copy it
 * if it must outlive the call. Return 0 = accepted, < 0 = busy / failed (the
 * library retries later and loses nothing). */
typedef int (*splc_mqtt_publish_fn)(const char *topic, const char *payload, size_t len,
                                    uint8_t qos, bool retain, void *ctx);

/* Register (or replace) the callback. Call before plc_engine_init(); it
 * survives plc_mqtt_init(). Returns false for fn == NULL. */
bool splc_mqtt_register(splc_mqtt_publish_fn fn, void *ctx);

/* Payloads that could not be rendered (should stay 0: COMMIT checks the worst
 * case). Mainly for tests and diagnostics. */
uint32_t splc_mqtt_format_errors(void);

/* ------------------------------------------------------------------ host-facing API (docs/plc_mqtt_design.md section 4) */

typedef struct {                 /* the Host fills this; the library reflects it at 0x3854.. */
    uint16_t flags;              /* bit0 CONNECTED, bit1 TLS_ACTIVE, bit2 AUTH_OK */
    uint16_t latency_ms;
    uint16_t last_error;         /* SPLC_MqttBrokerErrorCode_t */
    uint32_t generation;         /* generation of the config the connection was built with */
} splc_mqtt_status_t;

#define SPLC_MQTT_STATUS_CONNECTED   0x0001U
#define SPLC_MQTT_STATUS_TLS_ACTIVE  0x0002U
#define SPLC_MQTT_STATUS_AUTH_OK     0x0004U

void splc_mqtt_set_status(const splc_mqtt_status_t *st);

typedef struct {                 /* copy of the running broker config, NUL-terminated strings */
    char     host[SPLC_MQTT_BROKER_HOST_MAX_CHARS + 1U];
    char     client_id[SPLC_MQTT_BROKER_CRED_MAX_CHARS + 1U];
    char     username[SPLC_MQTT_BROKER_CRED_MAX_CHARS + 1U];
    char     password[SPLC_MQTT_BROKER_CRED_MAX_CHARS + 1U];
    uint16_t port;
    uint16_t keepalive_sec;
    bool     use_tls;
    bool     use_mtls;           /* mutual TLS asked for (always with use_tls): the host must present the
                                  * client certificate + key, and refuse to connect when they are missing */
    bool     ignore_hostname;    /* App asked to skip the host name check; the host honours it only if it can */
    bool     allow_self_signed;  /* App asked to accept a self-signed server certificate; same */
    bool     clean_session;
    uint8_t  version;            /* 0 = MQTT 3.1.1, 1 = MQTT 5.0 */
    /* Last Will (0x3860..0x387F). Filled whether or not the App configured a broker: the host
     * applies it to whichever broker it connects to. will_enabled is true only for Enabled=1 AND a
     * non-empty topic (COMMIT guarantees both together); while false the other will_* fields still
     * carry what the App stored. */
    bool     will_enabled;
    bool     will_retain;
    uint8_t  will_qos;           /* 0..2 */
    char     will_topic[PLC_MQTT_WILL_TOPIC_MAX_CHARS + 1U];
    char     will_payload[PLC_MQTT_WILL_PAYLOAD_MAX_CHARS + 1U];
} splc_mqtt_broker_t;

/*
 * Copies the running broker config out. *app_configured is true when the App
 * sent a broker AND its Enabled bit is 1 AND the host name is not empty: the
 * port then uses this config instead of the gateway's own default.
 * *generation moves when app_configured flips (either way) or, while it is
 * true, when the broker content really changes (status registers excluded).
 * It also moves whenever the Last Will content changes, whether or not a broker
 * is app_configured: the connection must be rebuilt to carry the new Will.
 * Any pointer may be NULL.
 */
void splc_mqtt_get_broker(splc_mqtt_broker_t *out, bool *app_configured, uint32_t *generation);

/* Fallback for the {device} token while client_id is empty. Truncated to 32
 * characters. NULL clears it. */
void splc_mqtt_set_default_device_name(const char *name);

#ifdef __cplusplus
}
#endif

#endif /* SPLC_MQTT_ENABLE */

#endif /* PLC_MQTT_H */