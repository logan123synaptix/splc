/*
 * plc_config_flash.c - Layer 3 (PLC Application Services)
 *
 * The Config record. Read plc_config_flash.h (what and why) and the "Config record" comment in
 * splc_flash_define.h (byte layout) first.
 */

#include "plc_config_flash.h"

#include <string.h>

#include "splc_flash_define.h"
#include "sx_flash.h"
#include "plc_modbus_cfg.h"   /* crc16_modbus_update(): the CRC-16/MODBUS every record of this project uses */
#if SPLC_MQTT_ENABLE
#include "plc_mqtt.h"         /* Will, broker and Outbound export / import */
#endif
#if SPLC_MQTT_SUB_ENABLE
#include "plc_mqtt_sub.h"
#endif
#if SPLC_TCP_ENABLE
#include "plc_tcp_client.h"
#endif
#if SPLC_MBM_ENABLE
#include "plc_mbm.h"
#endif
#if SPLC_REAL_ENABLE
#include "plc_tagtype.h"
#endif
#if SPLC_MBW_ENABLE
#include "plc_mbw.h"
#endif
#if SPLC_ZIGBEE_ENABLE
#include "plc_zigbee.h"
#endif
#if SPLC_WIFI_ENABLE
#include "plc_wifi.h"        /* plc_wifi_export()/_import(), PLC_WIFI_FLASH_SIZE */
#endif
#include "plc_retain.h"       /* retain_flash_op_begin()/end(): keeps the PVD write off the Flash during this one */
#include "splc_log.h"
#include "plc_wdt.h"          /* plc_wdt_grace(): the erase + write of a sector is slow */

static const char *TAG = "PLC_CONFIG_FLASH";

#define CFG_DEPLOY_OFFSET   0U
#define CFG_MAGIC_OFFSET    4U
#define CFG_CRC_OFFSET      6U
#define CFG_VER_OFFSET      8U
#define CFG_FLAGS_OFFSET    10U
#define CFG_LEN_OFFSET      12U
#define CFG_QUAD            16U
#define CFG_CHUNK           256U

/* Sizes in splc_flash_define.h against the modules' own (the same literal-duplication check the Rule
 * record had for these sections). */
#if SPLC_MBM_ENABLE
_Static_assert(SPLC_CONFIG_FLASH_MB_SIZE == PLC_MBM_FLASH_SIZE, "SPLC_CONFIG_FLASH_MB_SIZE out of sync with PLC_MBM_FLASH_SIZE");
#endif
#if SPLC_MBW_ENABLE
_Static_assert(SPLC_CONFIG_FLASH_MBW_SIZE == PLC_MBW_FLASH_SIZE, "SPLC_CONFIG_FLASH_MBW_SIZE out of sync with PLC_MBW_FLASH_SIZE");
#endif
#if SPLC_REAL_ENABLE
_Static_assert(SPLC_CONFIG_FLASH_TYPES_SIZE == PLC_TAGTYPE_FLASH_SIZE, "SPLC_CONFIG_FLASH_TYPES_SIZE out of sync with PLC_TAGTYPE_FLASH_SIZE");
#endif
#if SPLC_ZIGBEE_ENABLE
_Static_assert(SPLC_CONFIG_FLASH_ZIGBEE_SIZE == PLC_ZIGBEE_FLASH_SIZE, "SPLC_CONFIG_FLASH_ZIGBEE_SIZE out of sync with PLC_ZIGBEE_FLASH_SIZE");
#endif
#if SPLC_MQTT_ENABLE
_Static_assert(SPLC_CONFIG_FLASH_WILL_SIZE == PLC_MQTT_WILL_FLASH_SIZE, "SPLC_CONFIG_FLASH_WILL_SIZE out of sync with PLC_MQTT_WILL_FLASH_SIZE");
_Static_assert(SPLC_CONFIG_FLASH_BROKER_SIZE == PLC_MQTT_BROKER_FLASH_SIZE, "SPLC_CONFIG_FLASH_BROKER_SIZE out of sync with PLC_MQTT_BROKER_FLASH_SIZE");
_Static_assert(SPLC_CONFIG_FLASH_HEADERS_SIZE == PLC_MQTT_HEADERS_FLASH_SIZE, "SPLC_CONFIG_FLASH_HEADERS_SIZE out of sync with PLC_MQTT_HEADERS_FLASH_SIZE");
_Static_assert(SPLC_CONFIG_FLASH_OUTBOUND_SIZE == SPLC_CONFIG_FLASH_PAYREF_SIZE + PLC_MQTT_FLASH_SIZE, "SPLC_CONFIG_FLASH_OUTBOUND_SIZE out of sync with PLC_MQTT_FLASH_SIZE");
#endif
#if SPLC_MQTT_SUB_ENABLE
_Static_assert(SPLC_CONFIG_FLASH_SUB_SIZE == PLC_MQTT_SUB_FLASH_SIZE, "SPLC_CONFIG_FLASH_SUB_SIZE out of sync with PLC_MQTT_SUB_FLASH_SIZE");
#endif
#if SPLC_TCP_ENABLE
_Static_assert(SPLC_CONFIG_FLASH_TCP_SIZE == PLC_TCP_FLASH_SIZE, "SPLC_CONFIG_FLASH_TCP_SIZE out of sync with PLC_TCP_FLASH_SIZE");
#endif
#if SPLC_WIFI_ENABLE
_Static_assert(SPLC_CONFIG_FLASH_WIFI_SIZE == PLC_WIFI_FLASH_SIZE, "SPLC_CONFIG_FLASH_WIFI_SIZE out of sync with PLC_WIFI_FLASH_SIZE");
#endif
_Static_assert(SPLC_CONFIG_FLASH_HEADER_SIZE == CFG_QUAD, "the header is one Flash quad-word, programmed last");
_Static_assert(CFG_CHUNK % CFG_QUAD == 0U, "the write chunk must be whole 16-byte quad-words");
_Static_assert(SPLC_CONFIG_FLASH_RECORD_MAX_SIZE <= 0xFFFFU + SPLC_CONFIG_FLASH_HEADER_SIZE,
               "body_len is a 16-bit field");

/* Scratch: one section at a time (the largest is the Outbound slot headers, 2048 B by default). Not a whole-record buffer.
 * Size follows the parameters (splc_flash_sizes.h: largest section, rounded up to 16 B, floor 2048). */
#define CFG_SCRATCH_SIZE SPLC_CONFIG_FLASH_SCRATCH_SIZE
_Static_assert(SPLC_CONFIG_FLASH_MB_SIZE <= CFG_SCRATCH_SIZE && SPLC_CONFIG_FLASH_MBW_SIZE <= CFG_SCRATCH_SIZE &&
               SPLC_CONFIG_FLASH_TYPES_SIZE <= CFG_SCRATCH_SIZE && SPLC_CONFIG_FLASH_ZIGBEE_SIZE <= CFG_SCRATCH_SIZE &&
               SPLC_CONFIG_FLASH_WILL_SIZE <= CFG_SCRATCH_SIZE && SPLC_CONFIG_FLASH_WIFI_SIZE <= CFG_SCRATCH_SIZE &&
               SPLC_CONFIG_FLASH_BROKER_SIZE <= CFG_SCRATCH_SIZE && SPLC_CONFIG_FLASH_SUB_SIZE <= CFG_SCRATCH_SIZE &&
               SPLC_CONFIG_FLASH_HEADERS_SIZE <= CFG_SCRATCH_SIZE && SPLC_CONFIG_FLASH_TCP_SIZE <= CFG_SCRATCH_SIZE &&
               SPLC_CONFIG_FLASH_OUTBOUND_SIZE - SPLC_CONFIG_FLASH_PAYREF_SIZE <= CFG_SCRATCH_SIZE, "every config section must fit the scratch buffer");
static uint8_t s_scratch[CFG_SCRATCH_SIZE];

static uint16_t be16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

/* Size of the sections announced by `flags` (every section known to the FORMAT, whether or not this
 * build has the feature: a reader must be able to step over a section it cannot use). */
static uint32_t cfg_body_size(uint16_t flags)
{
    uint32_t n = 0U;
    if ((flags & SPLC_CONFIG_FLASH_BIT_MB) != 0U)     { n += SPLC_CONFIG_FLASH_MB_SIZE; }
    if ((flags & SPLC_CONFIG_FLASH_BIT_MBW) != 0U)    { n += SPLC_CONFIG_FLASH_MBW_SIZE; }
    if ((flags & SPLC_CONFIG_FLASH_BIT_TYPES) != 0U)  { n += SPLC_CONFIG_FLASH_TYPES_SIZE; }
    if ((flags & SPLC_CONFIG_FLASH_BIT_ZIGBEE) != 0U) { n += SPLC_CONFIG_FLASH_ZIGBEE_SIZE; }
    if ((flags & SPLC_CONFIG_FLASH_BIT_WILL) != 0U)   { n += SPLC_CONFIG_FLASH_WILL_SIZE; }
    if ((flags & SPLC_CONFIG_FLASH_BIT_WIFI) != 0U)   { n += SPLC_CONFIG_FLASH_WIFI_SIZE; }
    if ((flags & SPLC_CONFIG_FLASH_BIT_BROKER) != 0U)   { n += SPLC_CONFIG_FLASH_BROKER_SIZE; }
    if ((flags & SPLC_CONFIG_FLASH_BIT_OUTBOUND) != 0U) { n += SPLC_CONFIG_FLASH_OUTBOUND_SIZE; }
    if ((flags & SPLC_CONFIG_FLASH_BIT_SUB) != 0U)      { n += SPLC_CONFIG_FLASH_SUB_SIZE; }
    if ((flags & SPLC_CONFIG_FLASH_BIT_HEADERS) != 0U)  { n += SPLC_CONFIG_FLASH_HEADERS_SIZE; }
    if ((flags & SPLC_CONFIG_FLASH_BIT_TCP) != 0U)      { n += SPLC_CONFIG_FLASH_TCP_SIZE; }
    return n;
}

/* ------------------------------------------------------------------------------------------ read */

typedef struct {
    bool     valid;       /* magic, ver, flags, body_len and CRC all fine, deploy_id != 0 */
    uint32_t deploy_id;
    uint16_t flags;
    uint32_t body_len;
} cfg_info_t;

static cfg_info_t cfg_inspect(void)
{
    cfg_info_t r = { false, 0U, 0U, 0U };
    uint8_t head[CFG_QUAD];
    sx_flash_read(SPLC_FLASH_CONFIG_ADDR, head, CFG_QUAD);

    const uint16_t flags = be16(&head[CFG_FLAGS_OFFSET]);
    const uint32_t len   = be16(&head[CFG_LEN_OFFSET]);
    if (be16(&head[CFG_MAGIC_OFFSET]) != SPLC_CONFIG_FLASH_MAGIC ||
        be16(&head[CFG_VER_OFFSET]) != SPLC_CONFIG_FLASH_VER ||
        (flags & (uint16_t)~SPLC_CONFIG_FLASH_KNOWN_BITS) != 0U ||
        len != cfg_body_size(flags) ||
        SPLC_CONFIG_FLASH_HEADER_SIZE + len > SPLC_FLASH_CONFIG_SIZE ||
        be32(&head[CFG_DEPLOY_OFFSET]) == 0U) {
        return r;
    }

    const uint16_t stored = be16(&head[CFG_CRC_OFFSET]);
    uint16_t crc = 0xFFFFU;
    for (uint32_t i = 0U; i < CFG_QUAD; i++) {
        const uint8_t b = (i == CFG_CRC_OFFSET || i == CFG_CRC_OFFSET + 1U) ? 0U : head[i];
        crc = crc16_modbus_update(crc, b);
    }
    for (uint32_t pos = 0U; pos < len; ) {
        uint32_t n = len - pos;
        if (n > CFG_SCRATCH_SIZE) {
            n = CFG_SCRATCH_SIZE;
        }
        sx_flash_read(SPLC_FLASH_CONFIG_ADDR + CFG_QUAD + pos, s_scratch, n);
        for (uint32_t i = 0U; i < n; i++) {
            crc = crc16_modbus_update(crc, s_scratch[i]);
        }
        pos += n;
    }
    if (crc != stored) {
        return r;
    }
    r.valid     = true;
    r.deploy_id = be32(&head[CFG_DEPLOY_OFFSET]);
    r.flags     = flags;
    r.body_len  = len;
    return r;
}

plc_config_status_t plc_config_flash_check(uint32_t want_deploy_id, uint32_t *deploy_id_out)
{
    const cfg_info_t c = cfg_inspect();
    if (deploy_id_out != NULL) {
        *deploy_id_out = c.valid ? c.deploy_id : 0U;
    }
    if (!c.valid) {
        return PLC_CONFIG_ABSENT;
    }
    if (want_deploy_id != 0U && c.deploy_id != want_deploy_id) {
        return PLC_CONFIG_MISMATCH;
    }
    return PLC_CONFIG_OK;
}

/* Reads the next `size` bytes of the body into the scratch buffer and moves `off` on. (Unused in a build
 * with no config feature compiled in.) */
__attribute__((unused)) static const uint8_t *cfg_section(uint32_t *off, uint32_t size)
{
    sx_flash_read(SPLC_FLASH_CONFIG_ADDR + *off, s_scratch, size);
    *off += size;
    return s_scratch;
}

/* payload_seq and payload_crc32 of a valid record. */
static bool cfg_payload_ref(const cfg_info_t *c, uint32_t *seq, uint32_t *crc)
{
    *seq = 0U;
    *crc = 0U;
    if (!c->valid || (c->flags & SPLC_CONFIG_FLASH_BIT_OUTBOUND) == 0U) {
        return false;
    }
    uint8_t ref[SPLC_CONFIG_FLASH_PAYREF_SIZE];
    const uint32_t off = SPLC_CONFIG_FLASH_HEADER_SIZE +
                         cfg_body_size((uint16_t)(c->flags & (SPLC_CONFIG_FLASH_BIT_OUTBOUND - 1U)));
    sx_flash_read(SPLC_FLASH_CONFIG_ADDR + off, ref, (uint32_t)sizeof(ref));
    *seq = be32(&ref[0]);
    *crc = be32(&ref[4]);
    return true;
}

bool plc_config_flash_payload_ref(uint32_t *seq_out, uint32_t *crc_out)
{
    const cfg_info_t c = cfg_inspect();
    return cfg_payload_ref(&c, seq_out, crc_out);
}

void plc_config_flash_apply(const uint8_t *payload)
{
    const cfg_info_t c = cfg_inspect();   /* flags and length again: cheap, and keeps apply self-contained */
    if (!c.valid) {
        log_warn(TAG, "apply called without a valid Config record -- nothing applied");
        return;
    }
    uint32_t off = SPLC_CONFIG_FLASH_HEADER_SIZE;

    if ((c.flags & SPLC_CONFIG_FLASH_BIT_MB) != 0U) {
#if SPLC_MBM_ENABLE
        if (plc_mbm_import(cfg_section(&off, SPLC_CONFIG_FLASH_MB_SIZE))) {
            log_info(TAG, "MB_READ blocks restored from Config (deploy_id=%lu)", (unsigned long)c.deploy_id);
        } else {
            log_warn(TAG, "MB_READ section failed validation -- every block left DISABLED");
        }
#else
        off += SPLC_CONFIG_FLASH_MB_SIZE;
#endif
    }
#if SPLC_MBM_ENABLE
    else {
        log_info(TAG, "Config has no MB_READ section -- every block left DISABLED");
    }
#endif

    if ((c.flags & SPLC_CONFIG_FLASH_BIT_MBW) != 0U) {
#if SPLC_MBW_ENABLE
        if (plc_mbw_import(cfg_section(&off, SPLC_CONFIG_FLASH_MBW_SIZE))) {
            log_info(TAG, "MB_WRITE blocks restored from Config");
        } else {
            log_warn(TAG, "MB_WRITE section failed validation -- every block left DISABLED");
        }
#else
        off += SPLC_CONFIG_FLASH_MBW_SIZE;
#endif
    }
#if SPLC_MBW_ENABLE
    else {
        log_info(TAG, "Config has no MB_WRITE section -- every block left DISABLED");
    }
#endif

    if ((c.flags & SPLC_CONFIG_FLASH_BIT_TYPES) != 0U) {
#if SPLC_REAL_ENABLE
        if (plc_tagtype_import(cfg_section(&off, SPLC_CONFIG_FLASH_TYPES_SIZE))) {
            log_info(TAG, "tag types restored from Config");
        } else {
            log_warn(TAG, "tag-type section failed validation -- every tag left undeclared (INT32)");
        }
#else
        off += SPLC_CONFIG_FLASH_TYPES_SIZE;
#endif
    }
#if SPLC_REAL_ENABLE
    else {
        log_info(TAG, "Config has no tag-type section -- every tag left undeclared (INT32)");
    }
#endif

    if ((c.flags & SPLC_CONFIG_FLASH_BIT_ZIGBEE) != 0U) {
#if SPLC_ZIGBEE_ENABLE
        if (plc_zigbee_import(cfg_section(&off, SPLC_CONFIG_FLASH_ZIGBEE_SIZE))) {
            log_info(TAG, "Zigbee config restored from Config");
        } else {
            log_warn(TAG, "Zigbee section failed validation -- Zigbee left DISABLED");
        }
#else
        off += SPLC_CONFIG_FLASH_ZIGBEE_SIZE;
#endif
    }
#if SPLC_ZIGBEE_ENABLE
    else {
        log_info(TAG, "Config has no Zigbee section -- Zigbee left DISABLED");
    }
#endif

    if ((c.flags & SPLC_CONFIG_FLASH_BIT_WILL) != 0U) {
#if SPLC_MQTT_ENABLE
        if (plc_mqtt_will_import(cfg_section(&off, SPLC_CONFIG_FLASH_WILL_SIZE))) {
            log_info(TAG, "Last Will restored from Config");
        } else {
            log_warn(TAG, "Last Will section failed validation -- Last Will left DISABLED");
        }
#else
        off += SPLC_CONFIG_FLASH_WILL_SIZE;
#endif
    }
#if SPLC_MQTT_ENABLE
    else {
        log_debug(TAG, "Config has no Last Will section -- Last Will left DISABLED");
    }
#endif

    if ((c.flags & SPLC_CONFIG_FLASH_BIT_WIFI) != 0U) {
#if SPLC_WIFI_ENABLE
        if (plc_wifi_import(cfg_section(&off, SPLC_CONFIG_FLASH_WIFI_SIZE))) {
            log_info(TAG, "Wi-Fi config restored from Config");
        } else {
            log_warn(TAG, "Wi-Fi section failed validation -- Wi-Fi left at the empty default");
        }
#else
        off += SPLC_CONFIG_FLASH_WIFI_SIZE;
#endif
    }
#if SPLC_WIFI_ENABLE
    else {
        log_info(TAG, "Config has no Wi-Fi section -- Wi-Fi left at the empty default");
    }
#endif

    if ((c.flags & SPLC_CONFIG_FLASH_BIT_BROKER) != 0U) {
#if SPLC_MQTT_ENABLE
        if (plc_mqtt_broker_import(cfg_section(&off, SPLC_CONFIG_FLASH_BROKER_SIZE))) {
            log_info(TAG, "MQTT broker restored from Config");
        } else {
            log_warn(TAG, "broker section failed validation -- no broker configured");
        }
#else
        off += SPLC_CONFIG_FLASH_BROKER_SIZE;
#endif
    }

    if ((c.flags & SPLC_CONFIG_FLASH_BIT_OUTBOUND) != 0U) {
#if SPLC_MQTT_ENABLE
        uint32_t seq, crc;
        (void)cfg_payload_ref(&c, &seq, &crc);
        off += SPLC_CONFIG_FLASH_PAYREF_SIZE;
        const uint8_t *hdr = cfg_section(&off, SPLC_CONFIG_FLASH_OUTBOUND_SIZE - SPLC_CONFIG_FLASH_PAYREF_SIZE);
        if (seq != 0U && payload == NULL) {
            log_warn(TAG, "Payload missing or CRC differs -- every Outbound slot left DISABLED");
        } else if (plc_mqtt_outbound_import(hdr, (seq != 0U) ? payload : NULL)) {
            log_info(TAG, "Outbound slots restored from Config");
        } else {
            log_warn(TAG, "Outbound section failed validation -- every slot left DISABLED");
        }
#else
        off += SPLC_CONFIG_FLASH_OUTBOUND_SIZE;
#endif
    }

    if ((c.flags & SPLC_CONFIG_FLASH_BIT_SUB) != 0U) {
#if SPLC_MQTT_SUB_ENABLE
        if (plc_mqtt_sub_import(cfg_section(&off, SPLC_CONFIG_FLASH_SUB_SIZE))) {
            log_info(TAG, "MQTT Subscribe blocks restored from Config");
        } else {
            log_warn(TAG, "Subscribe section failed validation -- every block left DISABLED");
        }
#else
        off += SPLC_CONFIG_FLASH_SUB_SIZE;
#endif
    }
    if ((c.flags & SPLC_CONFIG_FLASH_BIT_HEADERS) != 0U) {
#if SPLC_MQTT_ENABLE
        /* after Outbound: the Headers are checked against the restored slots */
        if (plc_mqtt_headers_import(cfg_section(&off, SPLC_CONFIG_FLASH_HEADERS_SIZE))) {
            log_info(TAG, "HTTP Headers restored from Config");
        } else {
            log_warn(TAG, "Headers section failed validation -- every Headers left empty");
        }
#else
        off += SPLC_CONFIG_FLASH_HEADERS_SIZE;
#endif
    }
    if ((c.flags & SPLC_CONFIG_FLASH_BIT_TCP) != 0U) {
#if SPLC_TCP_ENABLE
        if (plc_tcp_client_import(cfg_section(&off, SPLC_CONFIG_FLASH_TCP_SIZE))) {
            log_info(TAG, "TCP Client blocks restored from Config");
        } else {
            log_warn(TAG, "TCP section failed validation -- every TCP block left DISABLED");
        }
#else
        off += SPLC_CONFIG_FLASH_TCP_SIZE;
#endif
    }
    (void)off;
    (void)payload;
}

/* ----------------------------------------------------------------------------------------- write */

/*
 * Write stream, the same idea as the Rule record's: bytes are put in record order, the CRC (header's
 * crc field counted as zero) runs over them, the first 16 bytes stay in head[] and are programmed LAST.
 * The H5 programs 16-byte quad-words once each, hence the whole-quad-word head and chunk.
 */
typedef struct {
    uint32_t base;
    uint32_t total;     /* bytes put so far (header included) */
    uint32_t flashed;   /* body bytes already programmed */
    uint32_t fill;      /* bytes waiting in chunk[] */
    uint16_t crc;
    uint8_t  head[CFG_QUAD];
    uint8_t  chunk[CFG_CHUNK];
} cfg_wr_t;

static cfg_wr_t s_wr;

static void wr_flush(cfg_wr_t *w)
{
    if (w->fill != 0U) {
        sx_flash_write(w->base + CFG_QUAD + w->flashed, w->chunk, w->fill);
        w->flashed += w->fill;
        w->fill = 0U;
    }
}

static void wr_put(cfg_wr_t *w, const uint8_t *d, uint32_t n)
{
    for (uint32_t i = 0U; i < n; i++) {
        const uint8_t b = d[i];
        w->crc = crc16_modbus_update(w->crc, b);
        if (w->total < CFG_QUAD) {
            w->head[w->total] = b;
        } else {
            w->chunk[w->fill++] = b;
            if (w->fill == CFG_CHUNK) {
                wr_flush(w);
            }
        }
        w->total++;
    }
}

/* Which sections THIS save carries. The Last Will only when one is configured; Wi-Fi ALWAYS (there is no
 * default Wi-Fi: the App's configuration, even with Enable = 0, is what must come back after a reboot). */
static uint16_t cfg_save_flags(void)
{
    uint16_t f = 0U;
#if SPLC_MBM_ENABLE
    f |= SPLC_CONFIG_FLASH_BIT_MB;
#endif
#if SPLC_MBW_ENABLE
    f |= SPLC_CONFIG_FLASH_BIT_MBW;
#endif
#if SPLC_REAL_ENABLE
    f |= SPLC_CONFIG_FLASH_BIT_TYPES;
#endif
#if SPLC_ZIGBEE_ENABLE
    f |= SPLC_CONFIG_FLASH_BIT_ZIGBEE;
#endif
#if SPLC_MQTT_ENABLE
    if (!plc_mqtt_will_is_default()) {
        f |= SPLC_CONFIG_FLASH_BIT_WILL;
    }
#endif
#if SPLC_WIFI_ENABLE
    f |= SPLC_CONFIG_FLASH_BIT_WIFI;
#endif
#if SPLC_MQTT_ENABLE
    f |= SPLC_CONFIG_FLASH_BIT_BROKER | SPLC_CONFIG_FLASH_BIT_OUTBOUND | SPLC_CONFIG_FLASH_BIT_HEADERS;
#endif
#if SPLC_MQTT_SUB_ENABLE
    f |= SPLC_CONFIG_FLASH_BIT_SUB;
#endif
#if SPLC_TCP_ENABLE
    f |= SPLC_CONFIG_FLASH_BIT_TCP;
#endif
    return f;
}

static void cfg_stream(uint32_t deploy_id, uint16_t flags, uint32_t payload_seq, uint32_t payload_crc32)
{
    cfg_wr_t *w = &s_wr;
    w->base = SPLC_FLASH_CONFIG_ADDR;
    w->total = 0U;
    w->flashed = 0U;
    w->fill = 0U;
    w->crc = 0xFFFFU;
    memset(w->head, 0xFF, sizeof(w->head));

    uint8_t hdr[CFG_QUAD];
    memset(hdr, 0, sizeof(hdr));
    put32(&hdr[CFG_DEPLOY_OFFSET], deploy_id);
    put16(&hdr[CFG_MAGIC_OFFSET], SPLC_CONFIG_FLASH_MAGIC);
    /* crc field stays 0 here: it counts as zero in the CRC */
    put16(&hdr[CFG_VER_OFFSET], SPLC_CONFIG_FLASH_VER);
    put16(&hdr[CFG_FLAGS_OFFSET], flags);
    put16(&hdr[CFG_LEN_OFFSET], (uint16_t)cfg_body_size(flags));
    wr_put(w, hdr, sizeof(hdr));

#if SPLC_MBM_ENABLE
    plc_mbm_export(s_scratch);
    wr_put(w, s_scratch, SPLC_CONFIG_FLASH_MB_SIZE);
#endif
#if SPLC_MBW_ENABLE
    plc_mbw_export(s_scratch);
    wr_put(w, s_scratch, SPLC_CONFIG_FLASH_MBW_SIZE);
#endif
#if SPLC_REAL_ENABLE
    plc_tagtype_export(s_scratch);
    wr_put(w, s_scratch, SPLC_CONFIG_FLASH_TYPES_SIZE);
#endif
#if SPLC_ZIGBEE_ENABLE
    plc_zigbee_export(s_scratch);
    wr_put(w, s_scratch, SPLC_CONFIG_FLASH_ZIGBEE_SIZE);
#endif
#if SPLC_MQTT_ENABLE
    if ((flags & SPLC_CONFIG_FLASH_BIT_WILL) != 0U) {
        plc_mqtt_will_export(s_scratch);
        wr_put(w, s_scratch, SPLC_CONFIG_FLASH_WILL_SIZE);
    }
#endif
#if SPLC_WIFI_ENABLE
    plc_wifi_export(s_scratch);
    wr_put(w, s_scratch, SPLC_CONFIG_FLASH_WIFI_SIZE);
#endif
#if SPLC_MQTT_ENABLE
    plc_mqtt_broker_export(s_scratch);
    wr_put(w, s_scratch, SPLC_CONFIG_FLASH_BROKER_SIZE);

    uint8_t ref[SPLC_CONFIG_FLASH_PAYREF_SIZE];
    put32(&ref[0], payload_seq);
    put32(&ref[4], payload_crc32);
    wr_put(w, ref, sizeof(ref));
    plc_mqtt_outbound_export(s_scratch);
    wr_put(w, s_scratch, SPLC_CONFIG_FLASH_OUTBOUND_SIZE - SPLC_CONFIG_FLASH_PAYREF_SIZE);
#else
    (void)payload_seq;
    (void)payload_crc32;
#endif
#if SPLC_MQTT_SUB_ENABLE
    plc_mqtt_sub_export(s_scratch);
    wr_put(w, s_scratch, SPLC_CONFIG_FLASH_SUB_SIZE);
#endif
#if SPLC_MQTT_ENABLE
    plc_mqtt_headers_export(s_scratch);
    wr_put(w, s_scratch, SPLC_CONFIG_FLASH_HEADERS_SIZE);
#endif
#if SPLC_TCP_ENABLE
    plc_tcp_client_export(s_scratch);
    wr_put(w, s_scratch, SPLC_CONFIG_FLASH_TCP_SIZE);
#endif

    /* Tail, then the header LAST with the CRC patched in. */
    wr_flush(w);
    put16(&w->head[CFG_CRC_OFFSET], w->crc);
    sx_flash_write(w->base, w->head, CFG_QUAD);
}

bool plc_config_flash_save(uint32_t deploy_id, uint32_t payload_seq, uint32_t payload_crc32)
{
    if (deploy_id == 0U) {
        log_warn(TAG, "deploy_id 0 is reserved -- Config NOT saved");
        return false;
    }
    const uint16_t flags = cfg_save_flags();

    plc_wdt_grace(PLC_WDT_CH_PLC, SPLC_WDG_FLASH_GRACE_MS);
    retain_flash_op_begin();
    sx_flash_unlock();
    sx_flash_erase(SPLC_FLASH_CONFIG_ADDR, SPLC_FLASH_CONFIG_SIZE);
    cfg_stream(deploy_id, flags, payload_seq, payload_crc32);
    sx_flash_lock();
    retain_flash_op_end();

    /* Read it back: a write the Flash refused must not pass for a save. After the erase an old record
     * cannot survive, but a refused erase would leave it -- its deploy_id is an older one. */
    uint32_t got = 0U;
    if (plc_config_flash_check(deploy_id, &got) == PLC_CONFIG_OK) {
        log_info(TAG, "Config saved to Flash (deploy_id=%lu, %lu body bytes)", (unsigned long)deploy_id,
                 (unsigned long)cfg_body_size(flags));
        return true;
    }
    log_warn(TAG, "Config write did not verify (deploy_id=%lu, found %lu) -- Config NOT saved; the RAM "
                  "configuration is unaffected", (unsigned long)deploy_id, (unsigned long)got);
    return false;
}

/* FACTORY_RESET: erases the whole Config region and checks that it reads blank. Main loop only. */
bool plc_config_flash_erase(void)
{
    plc_wdt_grace(PLC_WDT_CH_PLC, SPLC_WDG_FLASH_GRACE_MS);
    retain_flash_op_begin();
    sx_flash_unlock();
    sx_flash_erase(SPLC_FLASH_CONFIG_ADDR, SPLC_FLASH_CONFIG_SIZE);
    sx_flash_lock();
    retain_flash_op_end();

    uint8_t blk[16];
    for (uint32_t off = 0U; off < SPLC_FLASH_CONFIG_SIZE; off += (uint32_t)sizeof(blk)) {
        sx_flash_read(SPLC_FLASH_CONFIG_ADDR + off, blk, (uint32_t)sizeof(blk));
        for (uint32_t i = 0U; i < (uint32_t)sizeof(blk); i++) {
            if (blk[i] != 0xFFU) {
                log_warn(TAG, "Config region not blank after the erase (0x%08lX)", (unsigned long)(SPLC_FLASH_CONFIG_ADDR + off + i));
                return false;
            }
        }
    }
    return true;
}

bool plc_cert_flash_erase(void)
{
    plc_wdt_grace(PLC_WDT_CH_PLC, SPLC_WDG_FLASH_GRACE_MS);
    retain_flash_op_begin();
    sx_flash_unlock();
    sx_flash_erase(SPLC_FLASH_CERT_ADDR, SPLC_FLASH_CERT_SECTORS * SPLC_FLASH_SECTOR_SIZE);
    sx_flash_lock();
    retain_flash_op_end();

    uint8_t blk[16];
    for (uint32_t off = 0U; off < SPLC_FLASH_CERT_SECTORS * SPLC_FLASH_SECTOR_SIZE; off += (uint32_t)sizeof(blk)) {
        sx_flash_read(SPLC_FLASH_CERT_ADDR + off, blk, (uint32_t)sizeof(blk));
        for (uint32_t i = 0U; i < (uint32_t)sizeof(blk); i++) {
            if (blk[i] != 0xFFU) {
                log_warn(TAG, "Cert sector not blank after the erase (0x%08lX)", (unsigned long)(SPLC_FLASH_CERT_ADDR + off + i));
                return false;
            }
        }
    }
    return true;
}