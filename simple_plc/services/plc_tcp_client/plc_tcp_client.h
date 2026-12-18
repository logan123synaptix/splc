#ifndef PLC_TCP_CLIENT_H
#define PLC_TCP_CLIENT_H

/*
 * plc_tcp_client.h - Layer 3 (PLC Application Services)
 *
 * TCP Client blocks: N persistent connections the host keeps open (N = SPLC_CFG_TCP_BLOCKS, default 2) (Registration, Heartbeat, Cyclic or
 * Event payload from a template). Layout: splc_tcp_wire.h and docs/firmware/SPLC_LAYOUT_TCP_CLIENT.md.
 * Like plc_mqtt_sub it only holds the LOGIC and the data: there is no network client in this library.
 *
 * Wire (FC03 / FC06 / FC16): N blocks x stride registers from the TCP base, block k at base + stride * k.
 * Default (N = 2, stride 208): 0x3C00..0x3D9F, block k at 0x3C00 + 0xD0 * k
 * (splc_tcp_wire.h). Like plc_mqtt_sub, host writes do NOT touch the running blocks: they go to a DRAFT
 * block (copied from the running block on the first write to it, so a partial write keeps the rest) and are
 * checked at the MQTT COMMIT (0x38E0, together with the publish, subscribe, broker and Will drafts):
 *     plc_tcp_client_validate_draft() : false = reject the COMMIT, nothing changed
 *     plc_tcp_client_commit_draft()   : the drafted blocks become the running blocks
 *     plc_tcp_client_discard_draft()  : drop the draft
 * The Active Count (RO) is register 0x38E6 of the commit window.
 *
 * Validation, in this order, first failure wins (SPLC_MQTT_COMMIT_ERR_*):
 *   5  a reserved register or ControlFlags bit 6..15 is not 0 (a block, enabled or not)
 *   6  a field rule of an ENABLED block (PayloadMode, Registration, port, tag indices, strings; Cyclic with
 *      interval_sec 0; Registration OnConnect with an empty registration_payload; heartbeat_interval_sec > 0
 *      with an empty heartbeat_payload)
 *   1  remote_host empty
 *   8  remote_host not a host name / IPv4 address
 *   3  template refused (unknown token such as {unit}, K > tag_count, unbalanced)
 *   4  template worst-case expansion > 255 bytes
 * A block with the Enable bit clear is checked only for reserved registers.
 *
 * Scan and host API (this library has NO network client, like plc_http / plc_mqtt_sub):
 *   - plc_tcp_client_scan() runs once per PLC cycle, after the rules, and does the DATA side: the trigger
 *     (Event = rising edge of trig_tag, Cyclic = every interval_sec while trig_tag is set), the payload
 *     from the template, and the tags (conn level, busy level, done / error pulses of one scan).
 *   - the host does the NETWORK side of every active slot: resolve, connect, Registration OnConnect,
 *     Heartbeat, reconnect after reconnect_delay_sec, and the data sends the scan asks for.
 *     It reads the slot with splc_tcp_get(), re-reads it when splc_tcp_generation() moves, reports the link
 *     with splc_tcp_set_connected() and the result of a send with splc_tcp_complete().
 *   - Threading: single-threaded, the context that runs plc_engine_poll() (a cooperative loop without an
 *     RTOS: the host's step function is called from the same loop, one network command per call).
 * A slot is active when its Enable bit is set [CHỐT, App 16/12/2026]. The Active Count (0x38E6, read-only) only
 * reports how many running blocks are enabled and gates nothing.
 * Capability: bit 17 of 0x0A08 (PLC_TCP_CAP_TCP_CLIENT), declared once the host has called splc_tcp_register().
 *
 * Config image (Config section bit SPLC_CONFIG_FLASH_BIT_TCP = 0x0400): every block, all stride
 * registers of each, big-endian, block 0 first = PLC_TCP_FLASH_SIZE bytes (default 832).
 *
 * Compiled only with SPLC_TCP_ENABLE = 1 (needs SPLC_MQTT_ENABLE = 1: the commit window lives in
 * plc_mqtt), so a build with it 0 keeps its exact baseline size.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "splc_opt.h"

#if SPLC_TCP_ENABLE

#include "splc_tcp_wire.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Bit 17 of HARDWARE_CAPABILITIES (0x0A08) [CHỐT: firmware proposal, App offered it 16/12/2026]. */
#define PLC_TCP_CAP_TCP_CLIENT 0x00020000UL

#define PLC_TCP_BASE         ((unsigned)SPLC_MODBUS_REG_TCP_BASE)   /* 0x3C00 */
#define PLC_TCP_BLOCKS       ((unsigned)SPLC_TCP_BLOCKS)            /* default 2 */
#define PLC_TCP_BLOCK_REGS   ((unsigned)SPLC_TCP_BLOCK_REGS)        /* mặc định 208 */
#define PLC_TCP_REGS         ((unsigned)SPLC_TCP_REGS)              /* mặc định 416 */
#define PLC_TCP_FLASH_SIZE   (PLC_TCP_BLOCKS * PLC_TCP_BLOCK_REGS * 2U) /* mặc định 832 */

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
/* Ảnh Flash đổi theo tham số; SPLC_CONFIG_FLASH_TCP_SIZE tính từ công thức (splc_flash_sizes.h), lệch với PLC_TCP_FLASH_SIZE thì build báo. */
_Static_assert(SPLC_TCP_BLOCKS != 2 || SPLC_TCP_BLOCK_REGS != 208 || PLC_TCP_FLASH_SIZE == 832U,
               "TCP Flash image mac dinh = 832 byte");
#endif

typedef enum {
    PLC_TCP_WRITE_OK = 0,
    PLC_TCP_WRITE_BAD_ADDRESS      /* -> Modbus 0x02 */
} plc_tcp_write_result_t;

/* Boot: every block disabled (all registers 0). Call once, before plc_rule_flash_load(). */
void plc_tcp_client_init(void);

/* FC16 (FC06 arrives as quantity 1) into the DRAFT. A request that runs past the last register of the window (default 415 = 0x3D9F) is
 * BAD_ADDRESS and changes nothing. Content is checked at COMMIT, not here. */
plc_tcp_write_result_t plc_tcp_client_write(uint16_t offset, uint16_t quantity, const uint16_t *registers);

bool plc_tcp_client_validate_draft(void);   /* true also when nothing was written (every block) */
void plc_tcp_client_commit_draft(void);     /* call only after validate returned true */
void plc_tcp_client_discard_draft(void);

/* Number of RUNNING blocks that are enabled (0..N): register 0x38E6 (a report only, it gates no slot). */
unsigned plc_tcp_client_active_count(void);

/* PLC_TCP_CAP_TCP_CLIENT once a host has registered its send function, else 0 (like plc_http_capabilities()). */
uint32_t plc_tcp_client_capabilities(void);

/* CLEAR_RULES / FACTORY_RESET: every block disabled (all registers 0), draft dropped. */
void plc_tcp_client_clear_all(void);

/* FC03 of `quantity` registers at `offset` (0..window-1, default 415): the RUNNING blocks. Returns false (and writes
 * nothing) when the request runs past the window end. */
bool plc_tcp_client_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out);

/* Flash image: PLC_TCP_FLASH_SIZE bytes, all registers of the RUNNING blocks, big-endian. */
void plc_tcp_client_export(uint8_t *out);

/* Load an image written by plc_tcp_client_export(). Both blocks are checked with the COMMIT rules; if
 * either fails NOTHING is applied and false is returned. Drops any draft on success. */
bool plc_tcp_client_import(const uint8_t *in);

/* Why the last validation refused (SPLC_MQTT_COMMIT_ERR_*, 0 = it did not). */
uint8_t plc_tcp_client_last_error(void);

/* ------------------------------------------------------------------ library side */

/* Once per PLC cycle, after the rules (plc_engine.c, next to plc_http_scan). */
void plc_tcp_client_scan(uint32_t now_ms);

/* ------------------------------------------------------------------ host-facing API */

/* No result this many seconds after a send was accepted: the library ends it as a failure (Busy = 0, Error
 * pulse), so a faulty host cannot keep a slot busy for ever. The host's own per-step time limits must be
 * shorter than this. [ĐỀ XUẤT] */
#define PLC_TCP_BACKSTOP_SEC 20U

typedef struct {
    uint8_t     slot;       /* 0..N-1: pass it back to splc_tcp_complete() */
    uint16_t    req_id;     /* never 0: pass it back to splc_tcp_complete() */
    const char *data;       /* the rendered template, NUL-terminated, at most 255 bytes */
    size_t      len;
} splc_tcp_send_t;

/* Must not block. 0 = accepted, < 0 = busy or failed (dropped, an Error pulse is raised). Copy what you
 * need: the buffer is reused after the call returns. The host sends only while it holds the connection of
 * that slot open (it reported connected). */
typedef int (*splc_tcp_send_fn)(const splc_tcp_send_t *req, void *ctx);

bool splc_tcp_register(splc_tcp_send_fn fn, void *ctx);   /* without a registered host nothing is sent */

/* What the host needs to run one slot. Strings are NUL-terminated copies. */
typedef struct {
    uint8_t  slot;
    bool     registration;                                      /* send registration_payload right after every connect */
    uint16_t remote_port;
    uint16_t reconnect_delay_sec;                               /* 0 = no reconnect timer [CHỐT, App 16/12/2026]: connect only on a wake (splc_tcp_take_wake) */
    uint16_t heartbeat_interval_sec;                            /* 0 = no heartbeat */
    char     remote_host[SPLC_TCP_HOST_CHARS + 1];
    char     heartbeat_payload[SPLC_TCP_HEARTBEAT_CHARS + 1];   /* "" = no heartbeat */
    char     registration_payload[SPLC_TCP_REGISTRATION_CHARS + 1];
} splc_tcp_config_t;

/* false when the slot is not active: the host closes it. */
bool splc_tcp_get(uint8_t slot, splc_tcp_config_t *out);

/* Moves whenever any slot may have changed (COMMIT, Flash import, CLEAR_RULES). The host re-reads every
 * slot when it differs from the value it saw last. */
uint32_t splc_tcp_generation(void);

/* The link of the slot is open (true) or not (false). Written to conn_tag by the next scan. */
void splc_tcp_set_connected(uint8_t slot, bool connected);

/* true once after a wake request while the slot is not connected: an Event trigger or a Cyclic tick that
 * found the link down, or (reconnect_delay_sec 0 only) once after a COMMIT / start when the block has
 * Registration OnConnect or a heartbeat. The host may skip the rest of its reconnect_delay_sec; with
 * reconnect_delay_sec = 0 it connects ONLY on a wake and does one attempt per wake (no automatic retry). */
bool splc_tcp_take_wake(uint8_t slot);

/* Result of a send the host accepted. A req_id that is not the one in flight is ignored. */
void splc_tcp_complete(uint8_t slot, uint16_t req_id, bool ok);

#ifdef __cplusplus
}
#endif

#endif /* SPLC_TCP_ENABLE */

#endif /* PLC_TCP_CLIENT_H */