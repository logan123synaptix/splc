#include "plc_mqtt.h"
#include "plc_http.h"
#include "splc_http_wire.h"

#if SPLC_MQTT_ENABLE

#include <string.h>

#include "plc_tag.h"          /* MAX_TAGS, tag_read() */
#include "plc_rtc.h"          /* plc_rtc_get_epoch(): {ts} */
#include "splc_mqtt_fmt.h"    /* template check, deadband check */
#include "splc_opt.h"         /* SPLC_REAL_ENABLE */
#include "plc_mqtt_tls.h"      /* plc_mqtt_tls_ready(): use_tls=1 is accepted once the host registered TLS */
#if SPLC_REAL_ENABLE
#include "plc_tagtype.h"      /* plc_tagtype_get(): REAL / BOOL / INT32 per tag */
#endif
#include "splc_log.h"

/*
 * plc_mqtt.c - Layer 3. See plc_mqtt.h for the contract and
 * docs/plc_mqtt_design.md sections 5 (registers, draft, COMMIT) and 7..8.
 *
 * Storage is the register image itself (16-bit words exactly as the Host
 * sent them), so FC03 is a plain copy and nothing depends on the MCU
 * endianness or struct padding. The wire struct in splc_mqtt_wire.h is the
 * documentation of the layout; the offsets below must match it.
 */

static const char *TAG = "PLC_MQTT";

/* ---- Publish block layout (registers inside one 320-register block, splc_mqtt_wire.h) ---- */
#define TB_CONTROL      0U
#define TB_EN_TAG       1U
#define TB_INTERVAL_HI  2U
#define TB_INTERVAL_LO  3U
#define TB_DEADBAND_HI  4U
#define TB_DEADBAND_LO  5U
#define TB_TAG_COUNT    6U
#define TB_TAGS         SPLC_OFF_PUB_TAGS
#define TB_DONE_TAG     SPLC_OFF_PUB_DONE
#define TB_ERR_TAG      SPLC_OFF_PUB_ERROR
#define TB_DECIMALS     SPLC_OFF_PUB_DECIMALS
#define TB_TOPIC        SPLC_OFF_PUB_TOPIC
#define TB_TEMPLATE     SPLC_MQTT_PUB_HEADER_REGS     /* default 64; template = TMPL_BYTES / 2 registers (default 256 = 512 chars) */

#define TB_TOPIC_CHARS  SPLC_MQTT_MAX_TOPIC_CHARS
#define TB_TMPL_CHARS   SPLC_MQTT_MAX_TEMPLATE_CHARS

/* ---- Broker layout (registers inside the broker area) ---- */
#define BK_CONTROL      0U
#define BK_PORT         1U
#define BK_KEEPALIVE    2U
#define BK_RESERVED     3U
#define BK_HOST         ((unsigned)SPLC_OFF_BK_HOST)       /* offsets from the formulas (section 4.8); defaults 4/36/52/68/84 */
#define BK_CLIENT_ID    ((unsigned)SPLC_OFF_BK_CLIENT_ID)
#define BK_USERNAME     ((unsigned)SPLC_OFF_BK_USERNAME)
#define BK_PASSWORD     ((unsigned)SPLC_OFF_BK_PASSWORD)
#define BK_STATUS       ((unsigned)SPLC_OFF_BK_STATUS)     /* first read-only register */
#define BK_ST_FLAGS     (BK_STATUS + 0U)
#define BK_ST_LATENCY   (BK_STATUS + 1U)
#define BK_ST_TXMSG_HI  (BK_STATUS + 2U)
#define BK_ST_TXMSG_LO  (BK_STATUS + 3U)
#define BK_ST_TXBYTE_HI (BK_STATUS + 4U)
#define BK_ST_TXBYTE_LO (BK_STATUS + 5U)
#define BK_ST_LAST_ERR  (BK_STATUS + 6U)

/* ---- Last Will layout (registers inside the 32-register area at 0x3860; SPLC-SPEC-MQTT-004) ---- */
#define WL_CONTROL      0U
#define WL_TOPIC        ((unsigned)SPLC_OFF_WL_TOPIC)      /* defaults 1 (16 registers = 32 chars) */
#define WL_PAYLOAD      ((unsigned)SPLC_OFF_WL_PAYLOAD)    /* default 17 (15 registers = 30 chars) */

#define WL_TOPIC_CHARS    PLC_MQTT_WILL_TOPIC_MAX_CHARS
#define WL_PAYLOAD_CHARS  PLC_MQTT_WILL_PAYLOAD_MAX_CHARS

_Static_assert(WL_TOPIC + SPLC_REGS(WL_TOPIC_CHARS) == WL_PAYLOAD, "Will payload must follow the Will topic");
_Static_assert(WL_PAYLOAD + SPLC_REGS(WL_PAYLOAD_CHARS) == PLC_MQTT_WILL_REGS,
               "Will layout must end exactly at the last Will register");
_Static_assert(PLC_MQTT_WILL_REGS * 2U == PLC_MQTT_WILL_FLASH_SIZE, "Will Flash image is 2 bytes per register");

_Static_assert(!SPLC_MQTT_PUB_GEOM_DEFAULT || SPLC_MQTT_REGS_PER_BLOCK == 320U, "publish block mac dinh = 320 registers");
_Static_assert(TB_TOPIC + SPLC_REGS(TB_TOPIC_CHARS) == TB_TEMPLATE, "the topic ends where the template starts (end of the header)");
_Static_assert(BK_STATUS + 12U == SPLC_MQTT_BROKER_CONFIG_REGS, "broker: 12 status registers after the writable ones");
_Static_assert(TB_TEMPLATE + (TB_TMPL_CHARS / 2U) == SPLC_MQTT_REGS_PER_BLOCK,
               "publish block layout must end exactly at register 320");
_Static_assert(BK_PASSWORD + SPLC_REGS(SPLC_MQTT_BROKER_CRED_MAX_CHARS) == BK_STATUS,
               "password must be the last writable broker field");
_Static_assert(PLC_MQTT_BROKER_CFG_REGS == BK_STATUS, "writable broker registers end at the status block");

#define BLOCKS          SPLC_MQTT_MAX_TELEMETRY_BLOCKS
#define BLOCK_REGS      SPLC_MQTT_REGS_PER_BLOCK

/* Running config: what FC03 returns. */
static uint16_t s_tel[BLOCKS][BLOCK_REGS];
static uint16_t s_brk[PLC_MQTT_BROKER_CFG_REGS];

/* Draft: meaningful only while the block's bit is set in s_draft_mask
 * (bit i = telemetry block i, bit BLOCKS = broker, bit BLOCKS + 1 = Will). */
static uint16_t s_tel_draft[BLOCKS][BLOCK_REGS];
static uint16_t s_brk_draft[PLC_MQTT_BROKER_CFG_REGS];
static uint32_t s_draft_mask;
#define DRAFT_BROKER_BIT   (1UL << BLOCKS)            /* bit 16 with 16 slots */
#define DRAFT_WILL_BIT     (1UL << (BLOCKS + 1U))     /* bit 17 with 16 slots */
_Static_assert(BLOCKS + 2U < 32U, "the draft mask is 32 bits: blocks + broker + Will + Headers must fit");

/* Last Will: running image (what FC03 at 0x3860 returns) and its draft. */
static uint16_t s_will[PLC_MQTT_WILL_REGS];
static uint16_t s_will_draft[PLC_MQTT_WILL_REGS];

/* HTTP Custom Headers window 0x3900 + 0x30 x slot: running and draft. One draft bit for the whole window. */
#define HDR_REGS         SPLC_HTTP_HEADERS_REGS
#define DRAFT_HDR_BIT    (1UL << (BLOCKS + 2U))       /* bit 18 with 16 slots */
static uint16_t s_hdr[BLOCKS][HDR_REGS];
static uint16_t s_hdr_draft[BLOCKS][HDR_REGS];
_Static_assert(BLOCKS * HDR_REGS == PLC_MQTT_HEADERS_REGS, "Headers window size");
_Static_assert(PLC_MQTT_HEADERS_REGS * 2U == PLC_MQTT_HEADERS_FLASH_SIZE, "Headers Flash image is 2 bytes per register");

/* Broker bookkeeping (docs/plc_mqtt_design.md decision 31). */
static bool     s_app_configured;
static uint32_t s_generation;

/* Host-reported status, reflected at 0x3854.. */
static splc_mqtt_status_t s_status;

/* Message / byte counters (+86..89). Updated by the publish scan (step E.4). */
static uint32_t s_tx_msgs;
static uint32_t s_tx_bytes;

/* Fallback for {device} while client_id is empty. */
static char s_default_device[SPLC_MQTT_BROKER_CRED_MAX_CHARS + 1U];

/* ---- publish scan state (step E.4). RAM only, rebuilt from the running
 * config whenever a block changes (rt_prepare). ---- */
typedef struct {
    int32_t  last_val[SPLC_MQTT_MAX_TAGS_PER_BLOCK]; /* values at the last accepted publish */
    uint32_t cov_thr[SPLC_MQTT_MAX_TAGS_PER_BLOCK];  /* COV threshold in raw tag units, per tag */
#if SPLC_REAL_ENABLE
    float    cov_real;        /* COV threshold for REAL tags: the deadband itself (engineering units) */
#endif
    uint32_t last_pub_ms;
    uint32_t retry_at_ms;
    bool     need_first;      /* publish once, regardless of mode (baseline value) */
    bool     was_active;      /* active at the previous scan (enable tag edge) */
    bool     en_pending;      /* enable edge latched, first publish not done yet: it survives an EN pulse that lasts one scan */
    bool     retry_wait;      /* publish was refused: wait until retry_at_ms */
} block_rt_t;

static block_rt_t s_rt[BLOCKS];
static unsigned   s_rr;                 /* block the next scan looks at first */
static bool       s_was_ready;          /* broker was ready at the previous scan */
static uint32_t   s_format_errors;
static bool       s_format_warned;

/* Done / Err pulses. plc_mqtt_scan() runs AFTER rule_scan() in plc_engine_scan_once(), so a tag it
 * sets to 1 is read by the rules of the NEXT cycle, exactly once; the next plc_mqtt_scan() call
 * (after those rules) writes it back to 0. One slot per block and event: 2*i = Done, 2*i+1 = Err.
 * A slot holds tag index + 1; 0 = nothing held. */
static uint16_t   s_pulse_tag[2U * BLOCKS];

static void pulse_clear(void)
{
    for (unsigned s = 0; s < 2U * BLOCKS; s++) {
        if (s_pulse_tag[s] != 0U) { tag_write((uint16_t)(s_pulse_tag[s] - 1U), 0); s_pulse_tag[s] = 0U; }
    }
}

static void pulse_set(unsigned slot, uint16_t tag_index)
{
    if (tag_index < MAX_TAGS) {                 /* 0xFFFF = not used */
        tag_write(tag_index, 1);
        s_pulse_tag[slot] = (uint16_t)(tag_index + 1U);
    }
}
#if SPLC_REAL_ENABLE
static bool       s_nonfinite_warned;
#endif
static splc_mqtt_publish_fn s_publish;  /* NOT cleared by plc_mqtt_init(): the Host registers before the engine starts */
static void      *s_publish_ctx;

static char s_payload[SPLC_MQTT_PAYLOAD_MAX];   /* one render buffer shared by all blocks; SPLC_MQTT_PAYLOAD_MAX bytes including the NUL */

/* ------------------------------------------------------------------ helpers */

static uint32_t reg32(const uint16_t *r, uint16_t hi_idx)
{
    return ((uint32_t)r[hi_idx] << 16) | (uint32_t)r[hi_idx + 1U];
}

/* Copy `nchars` characters (two per register, first one in the high byte)
 * into out[0..nchars-1] and terminate with NUL at out[nchars]. The string
 * ends at the first NUL; bytes after it are ignored. */
static void regs_to_str(const uint16_t *r, size_t nchars, char *out)
{
    size_t i;
    for (i = 0; i < nchars; i++) {
        uint16_t w = r[i / 2U];
        char     c = (char)((i % 2U) == 0U ? (w >> 8) : (w & 0xFFU));
        out[i] = c;
        if (c == '\0') {
            return;
        }
    }
    out[nchars] = '\0';
}

static bool broker_enabled(const uint16_t *brk)
{
    return (brk[BK_CONTROL] & SPLC_BROKER_CTRL_ENABLED_BIT) != 0U;
}

static bool broker_host_empty(const uint16_t *brk)
{
    return (brk[BK_HOST] >> 8) == 0U;     /* first character is NUL */
}

/* app_configured = sent by the App AND Enabled=1 AND host not empty. "Sent by
 * the App" needs no extra flag: an image that was never written is all zero,
 * so Enabled is 0. */
static bool broker_app_configured(const uint16_t *brk)
{
    return broker_enabled(brk) && !broker_host_empty(brk);
}

/* Decimal digits of bound tag k: 2 bits each, 8 tags per register from TB_DECIMALS, LSB
 * first (docs/plc_mqtt_design.md section 13, Q8). The App writes 0 today. */
static uint8_t tag_dec(const uint16_t *blk, unsigned k)
{
    return (uint8_t)((blk[TB_DECIMALS + k / 8U] >> (2U * (k % 8U))) & 0x3U);
}

/* Reset the publish state of block i after its running config changed (boot,
 * COMMIT, Flash import, clear): the COV thresholds are derived here ONCE so
 * the scan only compares integers, and the block publishes a baseline value
 * the next time it is active. */
static void rt_prepare(unsigned i)
{
    const uint16_t *blk = s_tel[i];
    block_rt_t     *rt  = &s_rt[i];
    uint32_t        bits = reg32(blk, TB_DEADBAND_HI);
    float           deadband;
    memcpy(&deadband, &bits, sizeof(deadband));

    memset(rt, 0, sizeof(*rt));
#if SPLC_REAL_ENABLE
    /* NaN, Inf and negative are rejected at COMMIT; FLT_MAX = "never" if one slipped through. */
    rt->cov_real = ((deadband >= 0.0f) && (deadband <= 3.4028234e38f)) ? deadband : 3.4028234e38f;
#endif
    for (unsigned k = 0; k < SPLC_MQTT_MAX_TAGS_PER_BLOCK; k++) {
        uint32_t thr;
        if (!splc_mqtt_fmt_deadband_threshold(deadband, tag_dec(blk, k), &thr)) {
            thr = UINT32_MAX;               /* unreachable for an enabled block: COMMIT rejects it */
        }
        rt->cov_thr[k] = thr;
    }
    rt->need_first = true;
    rt->en_pending = false;                 /* a latched edge belongs to the old config */
    plc_http_slot_changed(i);
}

static void rt_prepare_all(void)
{
    for (unsigned i = 0; i < BLOCKS; i++) {
        rt_prepare(i);
    }
}

/* ------------------------------------------------------------------ lifecycle */

void plc_mqtt_init(void)
{
    plc_http_init();
    memset(s_pulse_tag, 0, sizeof(s_pulse_tag));
    memset(s_tel, 0, sizeof(s_tel));
    memset(s_brk, 0, sizeof(s_brk));
    memset(s_tel_draft, 0, sizeof(s_tel_draft));
    memset(s_brk_draft, 0, sizeof(s_brk_draft));
    memset(s_will, 0, sizeof(s_will));
    memset(s_will_draft, 0, sizeof(s_will_draft));
    memset(s_hdr, 0, sizeof(s_hdr));
    memset(s_hdr_draft, 0, sizeof(s_hdr_draft));
    memset(&s_status, 0, sizeof(s_status));
    s_draft_mask     = 0U;
    s_app_configured = false;
    s_generation     = 0U;
    s_tx_msgs        = 0U;
    s_tx_bytes       = 0U;
    s_default_device[0] = '\0';
    s_rr             = 0U;
    s_was_ready      = false;
    s_format_errors  = 0U;
    s_format_warned  = false;
    rt_prepare_all();                       /* s_publish / s_publish_ctx are kept on purpose */
}

/* ------------------------------------------------------------------ Modbus read */

void plc_mqtt_telemetry_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out)
{
    for (uint16_t i = 0; i < quantity; i++) {
        uint16_t idx = (uint16_t)(offset + i);
        registers_out[i] = (idx < PLC_MQTT_TELEMETRY_REGS)
                               ? s_tel[idx / BLOCK_REGS][idx % BLOCK_REGS]
                               : 0U;
    }
}

static uint16_t broker_reg_now(uint16_t idx)
{
    if (idx < BK_PASSWORD) {
        return s_brk[idx];
    }
    if (idx < BK_STATUS) {
        return 0U;                          /* the password never leaves the device */
    }
    switch (idx) {
        case BK_ST_FLAGS:     return s_status.flags;
        case BK_ST_LATENCY:   return s_status.latency_ms;
        case BK_ST_TXMSG_HI:  return (uint16_t)(s_tx_msgs >> 16);
        case BK_ST_TXMSG_LO:  return (uint16_t)(s_tx_msgs & 0xFFFFU);
        case BK_ST_TXBYTE_HI: return (uint16_t)(s_tx_bytes >> 16);
        case BK_ST_TXBYTE_LO: return (uint16_t)(s_tx_bytes & 0xFFFFU);
        case BK_ST_LAST_ERR:  return s_status.last_error;
        default:              return 0U;    /* +91..95 reserved */
    }
}

void plc_mqtt_broker_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out)
{
    for (uint16_t i = 0; i < quantity; i++) {
        uint16_t idx = (uint16_t)(offset + i);
        registers_out[i] = (idx < PLC_MQTT_BROKER_REGS) ? broker_reg_now(idx) : 0U;
    }
}

/* ------------------------------------------------------------------ Modbus write (to the draft) */

/* One register into the DRAFT of telemetry block `blk` (0..BLOCKS-1). */
static void tel_draft_set(unsigned blk, unsigned reg, uint16_t value)
{
    if ((s_draft_mask & (1UL << blk)) == 0U) {
        /* First write into this block: start from the running config so a
         * single-register write keeps the block's other fields. */
        memcpy(s_tel_draft[blk], s_tel[blk], sizeof(s_tel_draft[blk]));
        s_draft_mask |= 1UL << blk;
    }
    s_tel_draft[blk][reg] = value;
}

plc_mqtt_write_result_t plc_mqtt_telemetry_write(uint16_t offset, uint16_t quantity,
                                                 const uint16_t *registers)
{
    log_debug(TAG, "telemetry write: offset=%u quantity=%u", offset, quantity);
    if ((uint32_t)offset + quantity > PLC_MQTT_TELEMETRY_REGS) {
        log_warn(TAG, "telemetry write rejected: offset=%u quantity=%u runs past 0x33FF",
                 offset, quantity);
        return PLC_MQTT_WRITE_BAD_ADDRESS;
    }
    for (uint16_t i = 0; i < quantity; i++) {
        uint16_t idx = (uint16_t)(offset + i);
        tel_draft_set(idx / BLOCK_REGS, idx % BLOCK_REGS, registers[i]);
    }
    return PLC_MQTT_WRITE_OK;
}

plc_mqtt_write_result_t plc_mqtt_broker_write(uint16_t offset, uint16_t quantity,
                                              const uint16_t *registers)
{
    log_debug(TAG, "broker write: offset=%u quantity=%u", offset, quantity);
    if ((uint32_t)offset + quantity > PLC_MQTT_BROKER_REGS) {
        log_warn(TAG, "broker write rejected: offset=%u quantity=%u runs past 0x385F",
                 offset, quantity);
        return PLC_MQTT_WRITE_BAD_ADDRESS;
    }
    for (uint16_t i = 0; i < quantity; i++) {
        uint16_t idx = (uint16_t)(offset + i);
        if (idx >= BK_STATUS) {
            continue;                       /* read-only status: accepted, ignored */
        }
        if ((s_draft_mask & DRAFT_BROKER_BIT) == 0U) {
            memcpy(s_brk_draft, s_brk, sizeof(s_brk_draft));
            s_draft_mask |= DRAFT_BROKER_BIT;
        }
        s_brk_draft[idx] = registers[i];
    }
    return PLC_MQTT_WRITE_OK;
}

void plc_mqtt_will_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out)
{
    for (uint16_t i = 0; i < quantity; i++) {
        uint16_t idx = (uint16_t)(offset + i);
        registers_out[i] = (idx < PLC_MQTT_WILL_REGS) ? s_will[idx] : 0U;
    }
}

plc_mqtt_write_result_t plc_mqtt_will_write(uint16_t offset, uint16_t quantity,
                                            const uint16_t *registers)
{
    log_debug(TAG, "will write: offset=%u quantity=%u", offset, quantity);
    if ((uint32_t)offset + quantity > PLC_MQTT_WILL_REGS) {
        log_warn(TAG, "will write rejected: offset=%u quantity=%u runs past 0x387F", offset, quantity);
        return PLC_MQTT_WRITE_BAD_ADDRESS;
    }
    for (uint16_t i = 0; i < quantity; i++) {
        if ((s_draft_mask & DRAFT_WILL_BIT) == 0U) {
            /* First write: start from the running Will so a single-register write keeps the rest. */
            memcpy(s_will_draft, s_will, sizeof(s_will_draft));
            s_draft_mask |= DRAFT_WILL_BIT;
        }
        s_will_draft[offset + i] = registers[i];
    }
    return PLC_MQTT_WRITE_OK;
}

void plc_mqtt_headers_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out)
{
    for (uint16_t i = 0; i < quantity; i++) {
        const unsigned idx = (unsigned)offset + i;
        registers_out[i] = (idx < PLC_MQTT_HEADERS_REGS) ? s_hdr[idx / HDR_REGS][idx % HDR_REGS] : 0U;
    }
}

plc_mqtt_write_result_t plc_mqtt_headers_write(uint16_t offset, uint16_t quantity, const uint16_t *registers)
{
    log_debug(TAG, "headers write: offset=%u quantity=%u", offset, quantity);
    if ((uint32_t)offset + quantity > PLC_MQTT_HEADERS_REGS) {
        log_warn(TAG, "headers write rejected: offset=%u quantity=%u runs past 0x3BFF", offset, quantity);
        return PLC_MQTT_WRITE_BAD_ADDRESS;
    }
    for (uint16_t i = 0; i < quantity; i++) {
        const unsigned idx = (unsigned)offset + i;
        if ((s_draft_mask & DRAFT_HDR_BIT) == 0U) {
            memcpy(s_hdr_draft, s_hdr, sizeof(s_hdr_draft));
            s_draft_mask |= DRAFT_HDR_BIT;
        }
        s_hdr_draft[idx / HDR_REGS][idx % HDR_REGS] = registers[i];
    }
    return PLC_MQTT_WRITE_OK;
}

const uint16_t *plc_mqtt_headers(unsigned i)
{
    return s_hdr[(i < BLOCKS) ? i : 0U];
}

/* ------------------------------------------------------------------ validation (COMMIT time) */

static bool topic_valid(const uint16_t *blk)
{
    char topic[TB_TOPIC_CHARS + 1U];
    regs_to_str(&blk[TB_TOPIC], TB_TOPIC_CHARS, topic);

    if (topic[0] == '\0' || topic[0] == '/') {
        return false;
    }
    for (size_t i = 0; topic[i] != '\0'; i++) {
        unsigned char c = (unsigned char)topic[i];
        if (c < 0x20U || c > 0x7EU || c == '+' || c == '#') {
            return false;
        }
    }
    return true;
}

/* Why the last validation refused: the first failure of a plc_mqtt_validate_draft() run (SPLC_MQTT_COMMIT_ERR_*). */
static uint8_t s_last_err;

static bool fail(uint8_t code)
{
    if (s_last_err == 0U) {
        s_last_err = code;
    }
    return false;
}

uint8_t plc_mqtt_last_error(void) { return s_last_err; }

static unsigned slot_kind(const uint16_t *blk)
{
    return (blk[TB_CONTROL] & SPLC_OUTBOUND_KIND_MASK) >> SPLC_OUTBOUND_KIND_SHIFT;
}

static bool headers_blank(const uint16_t *hdr)
{
    for (unsigned r = 0; r < HDR_REGS; r++) {
        if (hdr[r] != 0U) {
            return false;
        }
    }
    return true;
}

/* `hdr` = the slot's Headers registers, NULL = not checked here (the Flash import of the slot headers;
 * the Headers section is checked by its own import). */
static bool block_valid(const uint16_t *blk, const uint16_t *hdr, unsigned index)
{
    const uint16_t ctrl = blk[TB_CONTROL];

    /* Only an enabled HTTP slot may have Headers. */
    if (hdr != NULL && !headers_blank(hdr) &&
        (slot_kind(blk) != SPLC_OUTBOUND_KIND_HTTP_CLIENT || (ctrl & SPLC_MQTT_CTRL_ENABLED_BIT) == 0U)) {
        log_warn(TAG, "COMMIT: slot %u: Headers must be 0 unless the slot is an enabled HTTP slot", index);
        return fail(SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO);
    }

    /* The other bits of +0 mean something else for each kind, so branch first. Kinds 2..7 are reserved. */
    if (slot_kind(blk) != SPLC_OUTBOUND_KIND_MQTT_PUB) {
        if ((ctrl & SPLC_MQTT_CTRL_ENABLED_BIT) == 0U) {
            return true;
        }
        const uint8_t err = (slot_kind(blk) == SPLC_OUTBOUND_KIND_HTTP_CLIENT)
                                ? plc_http_slot_check(blk, hdr) : SPLC_MQTT_COMMIT_ERR_INVALID_FIELD;
        if (err != SPLC_MQTT_COMMIT_ERR_NONE) {
            log_warn(TAG, "COMMIT: slot %u (BlockKind %u) refused, code %u", index, slot_kind(blk), (unsigned)err);
            return fail(err);
        }
        return true;
    }

    if (((ctrl & SPLC_MQTT_CTRL_MODE_MASK) >> SPLC_MQTT_CTRL_MODE_SHIFT) > SPLC_MQTT_MODE_PERIODIC) {
        log_warn(TAG, "COMMIT: block %u: bad MODE", index);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    if (((ctrl & SPLC_MQTT_CTRL_QOS_MASK) >> SPLC_MQTT_CTRL_QOS_SHIFT) > SPLC_MQTT_QOS_2) {
        log_warn(TAG, "COMMIT: block %u: bad QOS", index);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    const unsigned payload = (ctrl & SPLC_MQTT_CTRL_PAYLOAD_MASK) >> SPLC_MQTT_CTRL_PAYLOAD_SHIFT;
    if (payload > SPLC_MQTT_PAYLOAD_CUSTOM) {
        log_warn(TAG, "COMMIT: block %u: bad PAYLOAD mode", index);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }

    if ((ctrl & SPLC_MQTT_CTRL_ENABLED_BIT) == 0U) {
        return true;                        /* disabled: nothing else is checked */
    }

    const uint16_t tag_count = blk[TB_TAG_COUNT];
    if (tag_count < 1U || tag_count > SPLC_MQTT_MAX_TAGS_PER_BLOCK) {
        log_warn(TAG, "COMMIT: block %u: tag_count=%u (need 1..%u)", index, tag_count, (unsigned)SPLC_MQTT_MAX_TAGS_PER_BLOCK);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    for (unsigned k = 0; k < SPLC_MQTT_MAX_TAGS_PER_BLOCK; k++) {
        const uint16_t t = blk[TB_TAGS + k];
        if (k < tag_count) {
            if (t >= MAX_TAGS) {
                log_warn(TAG, "COMMIT: block %u: bound tag %u = %u >= MAX_TAGS", index, k, t);
                return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
            }
        } else if (t != 0xFFFFU) {
            log_warn(TAG, "COMMIT: block %u: unused tag slot %u must be 0xFFFF", index, k);
            return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
        }
    }
    if ((blk[TB_DONE_TAG] != 0xFFFFU && blk[TB_DONE_TAG] >= MAX_TAGS) ||
        (blk[TB_ERR_TAG]  != 0xFFFFU && blk[TB_ERR_TAG]  >= MAX_TAGS)) {
        log_warn(TAG, "COMMIT: block %u: done_tag_index=%u err_tag_index=%u", index, blk[TB_DONE_TAG], blk[TB_ERR_TAG]);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    if (blk[TB_EN_TAG] != 0xFFFFU && blk[TB_EN_TAG] >= MAX_TAGS) {
        log_warn(TAG, "COMMIT: block %u: en_tag_index=%u", index, blk[TB_EN_TAG]);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    if (((ctrl & SPLC_MQTT_CTRL_MODE_MASK) >> SPLC_MQTT_CTRL_MODE_SHIFT) == SPLC_MQTT_MODE_PERIODIC &&
        reg32(blk, TB_INTERVAL_HI) < SPLC_MQTT_MIN_INTERVAL_MS) {
        log_warn(TAG, "COMMIT: block %u: interval_ms %lu < %u", index,
                 (unsigned long)reg32(blk, TB_INTERVAL_HI), (unsigned)SPLC_MQTT_MIN_INTERVAL_MS);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }

    /* deadband: IEEE 754 float32, High Word first. NaN, Inf and negative are rejected;
     * a huge value is fine (the threshold is clamped to INT32_MAX). */
    {
        const uint32_t bits = reg32(blk, TB_DEADBAND_HI);
        float          deadband;
        uint32_t       threshold;
        memcpy(&deadband, &bits, sizeof(deadband));
        if (!splc_mqtt_fmt_deadband_threshold(deadband, 0U, &threshold)) {
            log_warn(TAG, "COMMIT: block %u: deadband is NaN/Inf/negative", index);
            return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
        }
    }

    if (!topic_valid(blk)) {
        log_warn(TAG, "COMMIT: block %u: bad topic", index);
        return fail(((blk[TB_TOPIC] >> 8) == 0U) ? SPLC_MQTT_COMMIT_ERR_TOPIC_EMPTY : SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }

    if (payload == SPLC_MQTT_PAYLOAD_CUSTOM) {
        char tmpl[TB_TMPL_CHARS + 1U];
        regs_to_str(&blk[TB_TEMPLATE], TB_TMPL_CHARS, tmpl);
        const splc_mqtt_fmt_err_t e =
            splc_mqtt_fmt_check_template(tmpl, TB_TMPL_CHARS, (uint8_t)tag_count, SPLC_MQTT_PAYLOAD_MAX);
        if (e != SPLC_MQTT_FMT_OK) {
            log_warn(TAG, "COMMIT: block %u: bad payload template (error %d)", index, (int)e);
            return fail((e == SPLC_MQTT_FMT_ERR_TOO_LONG) ? SPLC_MQTT_COMMIT_ERR_TOO_LONG : SPLC_MQTT_COMMIT_ERR_JSON_SYNTAX);
        }
    }
    return true;
}

static bool broker_valid(const uint16_t *brk)
{
    if (!broker_app_configured(brk)) {
        return true;                        /* the port keeps the gateway default; nothing to check */
    }
    if (brk[BK_PORT] == 0U) {
        log_warn(TAG, "COMMIT: broker port is 0");
        return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
    }
#if !SPLC_MQTT_TLS_SUPPORTED
    if ((brk[BK_CONTROL] & SPLC_BROKER_CTRL_USE_TLS_BIT) != 0U && !plc_mqtt_tls_ready()) {
        log_warn(TAG, "COMMIT: broker use_tls=1 but this build has no TLS (SPLC_MQTT_TLS_SUPPORTED=0 and no host TLS functions registered)");
        return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
    }
#endif
    if ((brk[BK_CONTROL] & SPLC_BROKER_CTRL_USE_MTLS_BIT) != 0U &&
        (brk[BK_CONTROL] & SPLC_BROKER_CTRL_USE_TLS_BIT) == 0U) {
        log_warn(TAG, "COMMIT: broker use_mtls=1 needs use_tls=1");
        return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
    }
    if (((brk[BK_CONTROL] & SPLC_BROKER_CTRL_VERSION_MASK) >> SPLC_BROKER_CTRL_VERSION_SHIFT) > 1U) {
        log_warn(TAG, "COMMIT: broker protocol version is not 0 (3.1.1) or 1 (5.0)");
        return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
    }
    return true;
}

/* Printable ASCII only (0x20..0x7E): the Will strings travel through a text AT command on the ST67
 * and are shown in logs; an unprintable byte is always a mistake. */
static bool ascii_printable(const char *str)
{
    for (size_t i = 0; str[i] != '\0'; i++) {
        const unsigned char c = (unsigned char)str[i];
        if (c < 0x20U || c > 0x7EU) {
            return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
        }
    }
    return true;
}

static bool will_enabled_img(const uint16_t *w)
{
    return (w[WL_CONTROL] & PLC_MQTT_WILL_CTRL_ENABLED_BIT) != 0U;
}

static bool will_topic_empty(const uint16_t *w)
{
    return (w[WL_TOPIC] >> 8) == 0U;           /* first character is NUL */
}

/* A character the ST67 AT command cannot carry: the host pastes the Will topic / payload UNESCAPED
 * between double quotes into AT+MQTTCONNCFG, so '"' and a backslash break the command. Printable
 * ASCII alone does not exclude them. Same rule as st67_mqtt_will_text_ok() in the host port
 * (components/st67/st67_mqtt.c), which stays as the last line of defence: keep the two in step. */
static bool will_text_has_at_hazard(const char *str)
{
    for (size_t i = 0; str[i] != '\0'; i++) {
        if (str[i] == '"' || str[i] == '\\') {
            return true;
        }
    }
    return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
}

/* Enabled=1: QoS 0..2 (QoS 3 is forced to 1, as SPLC-SPEC-MQTT-004 section 7 says, and the image is
 * changed in place: that is why `w` is not const), topic not empty / printable / no '"' or '\' / no
 * wildcard (a Will topic is a topic NAME), payload printable and without '"' or '\' (empty is legal
 * MQTT). Enabled=0: kept as written, nothing is checked. */
static bool will_valid(uint16_t *w)
{
    if (!will_enabled_img(w)) {
        return true;
    }
    const unsigned qos = (w[WL_CONTROL] & PLC_MQTT_WILL_CTRL_QOS_MASK) >> PLC_MQTT_WILL_CTRL_QOS_SHIFT;
    if (qos > SPLC_MQTT_QOS_2) {
        w[WL_CONTROL] = (uint16_t)((w[WL_CONTROL] & ~PLC_MQTT_WILL_CTRL_QOS_MASK) |
                                   (1U << PLC_MQTT_WILL_CTRL_QOS_SHIFT));
        log_warn(TAG, "COMMIT: Will: QOS %u is not 0..2, forced to 1", qos);
    }
    char topic[WL_TOPIC_CHARS + 1U];
    regs_to_str(&w[WL_TOPIC], WL_TOPIC_CHARS, topic);
    if (topic[0] == '\0') {
        log_warn(TAG, "COMMIT: Will: Enabled but topic is empty");
        return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
    }
    if (!ascii_printable(topic)) {
        log_warn(TAG, "COMMIT: Will: topic has a non-printable character");
        return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
    }
    if (will_text_has_at_hazard(topic)) {
        log_warn(TAG, "COMMIT: Will: topic must not contain '\"' or a backslash");
        return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
    }
    for (size_t i = 0; topic[i] != '\0'; i++) {
        if (topic[i] == '+' || topic[i] == '#') {
            log_warn(TAG, "COMMIT: Will: topic must not contain wildcards (+ #)");
            return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
        }
    }
    char payload[WL_PAYLOAD_CHARS + 1U];
    regs_to_str(&w[WL_PAYLOAD], WL_PAYLOAD_CHARS, payload);
    if (!ascii_printable(payload)) {
        log_warn(TAG, "COMMIT: Will: payload has a non-printable character");
        return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
    }
    if (will_text_has_at_hazard(payload)) {
        log_warn(TAG, "COMMIT: Will: payload must not contain '\"' or a backslash");
        return fail(SPLC_MQTT_COMMIT_ERR_BROKER_INVALID);
    }
    return true;
}

bool plc_mqtt_validate_draft(void)
{
    s_last_err = 0U;
    const bool hdr_draft = (s_draft_mask & DRAFT_HDR_BIT) != 0U;
    for (unsigned i = 0; i < BLOCKS; i++) {
        const bool blk_drafted = (s_draft_mask & (1UL << i)) != 0U;
        const bool hdr_changed = hdr_draft && memcmp(s_hdr_draft[i], s_hdr[i], sizeof(s_hdr[i])) != 0;
        if ((blk_drafted || hdr_changed) &&
            !block_valid(blk_drafted ? s_tel_draft[i] : s_tel[i], hdr_draft ? s_hdr_draft[i] : s_hdr[i], i)) {
            return false;
        }
    }
    if ((s_draft_mask & DRAFT_BROKER_BIT) != 0U && !broker_valid(s_brk_draft)) {
        return false;
    }
    if ((s_draft_mask & DRAFT_WILL_BIT) != 0U && !will_valid(s_will_draft)) {
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------ COMMIT / discard / clear */

/* Replace the running broker image and move `generation` when it matters. */
static void broker_apply(const uint16_t *image)
{
    const bool was = s_app_configured;
    const bool now = broker_app_configured(image);

    if (was != now) {
        s_generation++;
    } else if (now && memcmp(s_brk, image, sizeof(s_brk)) != 0) {
        s_generation++;                     /* same state, different content: reconnect needed */
    }
    memcpy(s_brk, image, sizeof(s_brk));
    s_app_configured = now;
}

/* Replace the running Will. `generation` moves when the content really changes: the connection has
 * to be rebuilt for the broker to learn the new Will (it is part of CONNECT). */
static void will_apply(const uint16_t *image)
{
    if (memcmp(s_will, image, sizeof(s_will)) != 0) {
        s_generation++;
    }
    memcpy(s_will, image, sizeof(s_will));
}

void plc_mqtt_commit_draft(void)
{
    /* Diagnostic: what the COMMIT is about to apply (draft_mask bit 16 = broker, bit 17 = Will, bit 18 = Headers, bits 0..15 = slots). */
    log_info(TAG, "COMMIT: MQTT draft_mask=0x%05lX broker_draft: enabled=%d host_empty=%d",
             (unsigned long)s_draft_mask, (int)broker_enabled(s_brk_draft), (int)broker_host_empty(s_brk_draft));
    for (unsigned i = 0; i < BLOCKS; i++) {
        const bool hdr_changed = (s_draft_mask & DRAFT_HDR_BIT) != 0U &&
                                 memcmp(s_hdr_draft[i], s_hdr[i], sizeof(s_hdr[i])) != 0;
        if (hdr_changed) {
            memcpy(s_hdr[i], s_hdr_draft[i], sizeof(s_hdr[i]));
        }
        if ((s_draft_mask & (1UL << i)) != 0U) {
            memcpy(s_tel[i], s_tel_draft[i], sizeof(s_tel[i]));
            rt_prepare(i);
        } else if (hdr_changed) {
            plc_http_slot_changed(i);
        }
    }
    if ((s_draft_mask & DRAFT_BROKER_BIT) != 0U) {
        broker_apply(s_brk_draft);
    }
    if ((s_draft_mask & DRAFT_WILL_BIT) != 0U) {
        will_apply(s_will_draft);
        log_info(TAG, "COMMIT: Will applied (enabled=%d retain=%d qos=%u)", (int)will_enabled_img(s_will),
                 (int)((s_will[WL_CONTROL] & PLC_MQTT_WILL_CTRL_RETAIN_BIT) != 0U),
                 (unsigned)((s_will[WL_CONTROL] & PLC_MQTT_WILL_CTRL_QOS_MASK) >> PLC_MQTT_WILL_CTRL_QOS_SHIFT));
    }
    s_draft_mask = 0U;
    log_info(TAG, "COMMIT: MQTT config applied (app_configured=%d generation=%lu)",
             (int)s_app_configured, (unsigned long)s_generation);
}

void plc_mqtt_discard_draft(void)
{
    s_draft_mask = 0U;
}

void plc_mqtt_clear_all(void)
{
    pulse_clear();
    static const uint16_t zero_brk[PLC_MQTT_BROKER_CFG_REGS];   /* all zero */
    static const uint16_t zero_will[PLC_MQTT_WILL_REGS];        /* all zero */

    memset(s_tel, 0, sizeof(s_tel));
    memset(s_hdr, 0, sizeof(s_hdr));
    rt_prepare_all();
    broker_apply(zero_brk);
    will_apply(zero_will);
    s_draft_mask = 0U;
}

/* ------------------------------------------------------------------ Flash image (step E.3) */

#define IMG_HDR_REGS     SPLC_MQTT_PUB_HEADER_REGS                 /* default 64 per block */
#define IMG_TMPL_REGS    (BLOCK_REGS - SPLC_MQTT_PUB_HEADER_REGS)  /* TMPL_BYTES / 2 per block (default 256) */
#define IMG_BROKER_REGS  PLC_MQTT_BROKER_REGS     /* 96: 84 config + 12 reserved zero */
_Static_assert(BLOCKS * IMG_HDR_REGS * 2U == PLC_MQTT_FLASH_SIZE,
               "PLC_MQTT_FLASH_SIZE must equal the slot headers");
_Static_assert(BLOCKS * IMG_TMPL_REGS * 2U == PLC_MQTT_TMPL_FLASH_SIZE,
               "PLC_MQTT_TMPL_FLASH_SIZE must equal the template register images");
_Static_assert(IMG_BROKER_REGS * 2U == PLC_MQTT_BROKER_FLASH_SIZE,
               "PLC_MQTT_BROKER_FLASH_SIZE must equal the broker register image");

static void put_regs_be(uint8_t *out, const uint16_t *regs, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        out[2U * i]      = (uint8_t)(regs[i] >> 8);
        out[2U * i + 1U] = (uint8_t)(regs[i] & 0xFFU);
    }
}

static void get_regs_be(const uint8_t *in, uint16_t *regs, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        regs[i] = (uint16_t)(((uint16_t)in[2U * i] << 8) | in[2U * i + 1U]);
    }
}

void plc_mqtt_outbound_export(uint8_t *out)
{
    for (unsigned b = 0; b < BLOCKS; b++) {
        put_regs_be(out + b * IMG_HDR_REGS * 2U, s_tel[b], IMG_HDR_REGS);
    }
}

void plc_mqtt_broker_export(uint8_t *out)
{
    memset(out, 0, PLC_MQTT_BROKER_FLASH_SIZE);
    put_regs_be(out, s_brk, PLC_MQTT_BROKER_CFG_REGS);
}

void plc_mqtt_tmpl_export(uint8_t *out)
{
    for (unsigned b = 0; b < BLOCKS; b++) {
        put_regs_be(out + b * IMG_TMPL_REGS * 2U, &s_tel[b][TB_TEMPLATE], IMG_TMPL_REGS);
    }
}

bool plc_mqtt_outbound_import(const uint8_t *hdr, const uint8_t *tmpl)
{
    s_last_err = 0U;
    /* Decode into the DRAFT arrays (free scratch space), validate everything, and only then touch the
     * running config. Every slot is checked, also the disabled ones (block_valid() returns early). */
    for (unsigned b = 0; b < BLOCKS; b++) {
        get_regs_be(hdr + b * IMG_HDR_REGS * 2U, s_tel_draft[b], IMG_HDR_REGS);
        if (tmpl != NULL) {
            get_regs_be(tmpl + b * IMG_TMPL_REGS * 2U, &s_tel_draft[b][TB_TEMPLATE], IMG_TMPL_REGS);
        } else {
            memset(&s_tel_draft[b][TB_TEMPLATE], 0, IMG_TMPL_REGS * sizeof(uint16_t));
        }
    }

    bool ok = true;
    for (unsigned i = 0; i < BLOCKS && ok; i++) {
        ok = block_valid(s_tel_draft[i], NULL, i);
    }
    if (!ok) {
        s_draft_mask = 0U;
        log_warn(TAG, "Flash Outbound image failed validation -- slots left as they were");
        return false;
    }

    memcpy(s_tel, s_tel_draft, sizeof(s_tel));
    memset(s_hdr, 0, sizeof(s_hdr));        /* plc_mqtt_headers_import() fills them next */
    rt_prepare_all();
    s_draft_mask = 0U;
    return true;
}

void plc_mqtt_headers_export(uint8_t *out)
{
    for (unsigned b = 0; b < BLOCKS; b++) {
        put_regs_be(out + b * HDR_REGS * 2U, s_hdr[b], HDR_REGS);
    }
}

bool plc_mqtt_headers_import(const uint8_t *in)
{
    /* Call after plc_mqtt_outbound_import(): every slot's Headers are checked against the RUNNING slot. */
    s_last_err = 0U;
    s_draft_mask &= ~DRAFT_HDR_BIT;
    bool ok = true;
    for (unsigned b = 0; b < BLOCKS && ok; b++) {
        get_regs_be(in + b * HDR_REGS * 2U, s_hdr_draft[b], HDR_REGS);
        ok = headers_blank(s_hdr_draft[b]) || block_valid(s_tel[b], s_hdr_draft[b], b);
    }
    if (!ok) {
        log_warn(TAG, "Flash Headers image failed validation -- Headers left as they were");
        return false;
    }
    for (unsigned b = 0; b < BLOCKS; b++) {
        if (memcmp(s_hdr[b], s_hdr_draft[b], sizeof(s_hdr[b])) != 0) {
            memcpy(s_hdr[b], s_hdr_draft[b], sizeof(s_hdr[b]));
            plc_http_slot_changed(b);
        }
    }
    return true;
}

bool plc_mqtt_broker_import(const uint8_t *in)
{
    s_last_err = 0U;
    get_regs_be(in, s_brk_draft, PLC_MQTT_BROKER_CFG_REGS);

    bool ok = broker_valid(s_brk_draft);
    /* The 12 registers after the config are reserved and always written as 0. */
    for (size_t i = PLC_MQTT_BROKER_CFG_REGS * 2U; ok && i < PLC_MQTT_BROKER_FLASH_SIZE; i++) {
        ok = (in[i] == 0U);
    }
    s_draft_mask = 0U;
    if (!ok) {
        log_warn(TAG, "Flash broker image failed validation -- broker left as it was");
        return false;
    }
    broker_apply(s_brk_draft);
    return true;
}

static unsigned active_of_kind(unsigned kind)
{
    unsigned n = 0U;
    for (unsigned i = 0; i < BLOCKS; i++) {
        if ((s_tel[i][TB_CONTROL] & SPLC_MQTT_CTRL_ENABLED_BIT) != 0U && slot_kind(s_tel[i]) == kind) {
            n++;
        }
    }
    return n;
}

unsigned plc_mqtt_active_count(void)
{
    return active_of_kind(SPLC_OUTBOUND_KIND_MQTT_PUB);
}

void plc_mqtt_will_export(uint8_t *out)
{
    put_regs_be(out, s_will, PLC_MQTT_WILL_REGS);
}

bool plc_mqtt_will_is_default(void)
{
    for (size_t i = 0; i < PLC_MQTT_WILL_REGS; i++) {
        if (s_will[i] != 0U) {
            return false;
        }
    }
    return true;
}

bool plc_mqtt_will_import(const uint8_t *in)
{
    /* Same order as plc_mqtt_broker_import(): decode into the Will draft (free scratch), validate, and only
     * then touch the running Will. The draft is dropped either way (it was just used as scratch). */
    get_regs_be(in, s_will_draft, PLC_MQTT_WILL_REGS);
    s_draft_mask &= ~DRAFT_WILL_BIT;

    if (!will_valid(s_will_draft)) {
        log_warn(TAG, "Flash Will image failed validation -- Last Will left as it was");
        return false;
    }
    will_apply(s_will_draft);
    log_debug(TAG, "Will restored from Flash: enabled=%d generation=%lu", (int)will_enabled_img(s_will),
              (unsigned long)s_generation);
    return true;
}

/* ------------------------------------------------------------------ publish scan (step E.4) */

bool splc_mqtt_register(splc_mqtt_publish_fn fn, void *ctx)
{
    if (fn == NULL) {
        return false;
    }
    s_publish     = fn;
    s_publish_ctx = ctx;
    return true;
}

uint32_t splc_mqtt_format_errors(void)
{
    return s_format_errors;
}

static bool broker_ready(void)
{
    return (s_status.flags & SPLC_MQTT_STATUS_CONNECTED) != 0U &&
           s_status.generation == s_generation;
}

static bool block_active(const uint16_t *blk)
{
    if ((blk[TB_CONTROL] & SPLC_MQTT_CTRL_ENABLED_BIT) == 0U || slot_kind(blk) != SPLC_OUTBOUND_KIND_MQTT_PUB) {
        return false;                       /* an HTTP slot is never published: its Url is not a topic */
    }
    const uint16_t en = blk[TB_EN_TAG];
    return (en == 0xFFFFU) || (en < MAX_TAGS && tag_read(en) != 0);
}

#if SPLC_REAL_ENABLE
static bool tag_is_real(const uint16_t *blk, unsigned k)
{
    return plc_tagtype_get(blk[TB_TAGS + k]) == PLC_TAGTYPE_REAL;
}

static float bits_to_float(int32_t v)
{
    float f;
    memcpy(&f, &v, sizeof(f));
    return f;
}

/* true when a bound REAL tag holds NaN or +-Inf: such a block is not published
 * (docs/handoff.md F.3 assumption), it waits for the next finite value. */
static bool block_has_nonfinite(const uint16_t *blk, const int32_t *cur, unsigned count)
{
    for (unsigned k = 0; k < count; k++) {
        if (tag_is_real(blk, k) && !splc_mqtt_fmt_real_is_finite((uint32_t)cur[k])) {
            return true;
        }
    }
    return false;
}
#endif

/* Should block i publish now? `cur` holds the current values of its bound tags. */
static bool block_due(unsigned i, uint32_t now_ms, const int32_t *cur)
{
    const uint16_t *blk = s_tel[i];
    const block_rt_t *rt = &s_rt[i];

    if (rt->need_first) {
        return true;
    }
    const unsigned mode  = (blk[TB_CONTROL] & SPLC_MQTT_CTRL_MODE_MASK) >> SPLC_MQTT_CTRL_MODE_SHIFT;
    const unsigned count = blk[TB_TAG_COUNT];

    switch (mode) {
        case SPLC_MQTT_MODE_ON_CHANGE:
            for (unsigned k = 0; k < count; k++) {
                if (cur[k] != rt->last_val[k]) {
                    return true;
                }
            }
            return false;
        case SPLC_MQTT_MODE_COV:
            for (unsigned k = 0; k < count; k++) {
#if SPLC_REAL_ENABLE
                if (tag_is_real(blk, k)) {      /* |cur - last| in engineering units, against the deadband */
                    if (cur[k] != rt->last_val[k]) {
                        float df = bits_to_float(cur[k]) - bits_to_float(rt->last_val[k]);
                        if (df < 0.0f) {
                            df = -df;
                        }
                        if (df >= rt->cov_real) {
                            return true;
                        }
                    }
                    continue;
                }
#endif
                int64_t d = (int64_t)cur[k] - (int64_t)rt->last_val[k];
                if (d < 0) {
                    d = -d;
                }
                if (d >= (int64_t)rt->cov_thr[k]) {
                    return true;
                }
            }
            return false;
        case SPLC_MQTT_MODE_PERIODIC:
            return (uint32_t)(now_ms - rt->last_pub_ms) >= reg32(blk, TB_INTERVAL_HI);
        default:
            return false;
    }
}

/* Render block i's payload into s_payload. Returns its length, or -1. */
static int block_render(unsigned i, const int32_t *cur)
{
    const uint16_t *blk = s_tel[i];
    char            device[SPLC_MQTT_BROKER_CRED_MAX_CHARS + 1U];
    splc_mqtt_fmt_in_t in;
    uint32_t           epoch = 0U;

    regs_to_str(&s_brk[BK_CLIENT_ID], SPLC_MQTT_BROKER_CRED_MAX_CHARS, device);
    memset(&in, 0, sizeof(in));             /* TRƯỚC khi gán: FMT có thể có nhiều ô tag hơn khối publish */
    in.device = (device[0] != '\0') ? device : s_default_device;
    in.count  = (uint8_t)blk[TB_TAG_COUNT];
    for (unsigned k = 0; k < SPLC_MQTT_MAX_TAGS_PER_BLOCK; k++) {
        in.tag[k] = blk[TB_TAGS + k];
        in.val[k] = (k < in.count) ? cur[k] : 0;
        in.dec[k] = tag_dec(blk, k);
#if SPLC_REAL_ENABLE
        in.kind[k] = SPLC_MQTT_FMT_KIND_INT;
        if (k < in.count) {
            const plc_tagtype_t ty = plc_tagtype_get(blk[TB_TAGS + k]);
            if (ty == PLC_TAGTYPE_REAL) {
                in.kind[k] = SPLC_MQTT_FMT_KIND_REAL;
            } else if (ty == PLC_TAGTYPE_BOOL) {
                in.kind[k] = SPLC_MQTT_FMT_KIND_BOOL;
            }
        }
#endif
    }
    if (!plc_rtc_get_epoch(&epoch)) {
        epoch = 0U;                         /* no clock yet: {ts} = 0, never a made-up time */
    }
    in.ts = epoch;

    switch ((blk[TB_CONTROL] & SPLC_MQTT_CTRL_PAYLOAD_MASK) >> SPLC_MQTT_CTRL_PAYLOAD_SHIFT) {
        case SPLC_MQTT_PAYLOAD_COMPACT_JSON:
            return splc_mqtt_fmt_compact(s_payload, sizeof(s_payload), &in);
        case SPLC_MQTT_PAYLOAD_RAW_VALUE:
            return splc_mqtt_fmt_raw(s_payload, sizeof(s_payload), &in);
        case SPLC_MQTT_PAYLOAD_CUSTOM: {
            char tmpl[TB_TMPL_CHARS + 1U];
            regs_to_str(&blk[TB_TEMPLATE], TB_TMPL_CHARS, tmpl);
            return splc_mqtt_fmt_custom(s_payload, sizeof(s_payload), tmpl, TB_TMPL_CHARS, &in);
        }
        default:
            return -1;
    }
}

void plc_mqtt_scan(uint32_t now_ms)
{
    pulse_clear();                          /* this cycle's rules have already seen last cycle's pulses */
    if (s_publish == NULL) {
        return;
    }

    const bool ready = broker_ready();
    if (ready && !s_was_ready) {
        /* Broker (re)connected, or just switched to the new config: every
         * block gives the cloud a fresh baseline value. */
        for (unsigned i = 0; i < BLOCKS; i++) {
            s_rt[i].need_first = true;
        }
    }
    s_was_ready = ready;
    if (!ready) {
        return;                             /* nothing is queued while not ready */
    }

    /* Latch the enable edge of EVERY block first. The publish loop below returns after one attempt,
     * so a block it never reaches in this scan would otherwise miss an EN that is high for just
     * one scan cycle (the App drives EN with such a pulse). The latched edge is served later even
     * if EN is already 0 by then. */
    for (unsigned i = 0; i < BLOCKS; i++) {
        block_rt_t *rt = &s_rt[i];
        if (!block_active(s_tel[i])) {
            rt->was_active = false;
        } else if (!rt->was_active) {       /* enable tag went 0 -> non-zero (or block just enabled) */
            rt->was_active = true;
            rt->need_first = true;
            rt->en_pending = true;
        }
    }

    for (unsigned n = 0; n < BLOCKS; n++) {
        const unsigned   i   = (s_rr + n) % BLOCKS;
        const uint16_t  *blk = s_tel[i];
        block_rt_t      *rt  = &s_rt[i];

        if ((blk[TB_CONTROL] & SPLC_MQTT_CTRL_ENABLED_BIT) == 0U ||
            (!rt->was_active && !rt->en_pending)) {
            continue;                       /* disabled, or EN low and nothing latched */
        }
        if (rt->retry_wait) {
            if ((uint32_t)(now_ms - rt->retry_at_ms) >= 0x80000000U) {
                continue;                   /* retry time still in the future */
            }
            rt->retry_wait = false;
        }

        int32_t cur[SPLC_MQTT_MAX_TAGS_PER_BLOCK];
        const unsigned count = blk[TB_TAG_COUNT];
        for (unsigned k = 0; k < count && k < SPLC_MQTT_MAX_TAGS_PER_BLOCK; k++) {
            cur[k] = tag_read(blk[TB_TAGS + k]);
        }
#if SPLC_REAL_ENABLE
        if (block_has_nonfinite(blk, cur, count)) {
            if (!s_nonfinite_warned) {
                s_nonfinite_warned = true;
                log_warn(TAG, "block %u: a REAL tag is NaN/Inf; not published until it is finite", i);
            }
            continue;
        }
#endif
        if (!block_due(i, now_ms, cur)) {
            continue;
        }

        s_rr = (i + 1U) % BLOCKS;           /* one publish attempt per scan, then the next block goes first */

        const int len = block_render(i, cur);
        if (len < 0) {
            s_format_errors++;
            if (!s_format_warned) {
                s_format_warned = true;
                log_warn(TAG, "block %u: payload could not be rendered; not published", i);
            }
            rt->retry_wait  = true;
            rt->retry_at_ms = (uint32_t)(now_ms + SPLC_MQTT_RETRY_MS);
            pulse_set(2U * i + 1U, blk[TB_ERR_TAG]);
            return;
        }

        char topic[TB_TOPIC_CHARS + 1U];
        regs_to_str(&blk[TB_TOPIC], TB_TOPIC_CHARS, topic);
        const uint8_t qos = (uint8_t)((blk[TB_CONTROL] & SPLC_MQTT_CTRL_QOS_MASK) >> SPLC_MQTT_CTRL_QOS_SHIFT);
        const bool retain = (blk[TB_CONTROL] & SPLC_MQTT_CTRL_RETAIN_BIT) != 0U;

        if (s_publish(topic, s_payload, (size_t)len, qos, retain, s_publish_ctx) == 0) {
            for (unsigned k = 0; k < count && k < SPLC_MQTT_MAX_TAGS_PER_BLOCK; k++) {
                rt->last_val[k] = cur[k];
            }
            rt->last_pub_ms = now_ms;
            rt->need_first  = false;
            rt->en_pending  = false;
            s_tx_msgs++;
            s_tx_bytes += (uint32_t)len;
            pulse_set(2U * i, blk[TB_DONE_TAG]);
        } else {
            rt->retry_wait  = true;         /* nothing recorded as published */
            rt->retry_at_ms = (uint32_t)(now_ms + SPLC_MQTT_RETRY_MS);
            pulse_set(2U * i + 1U, blk[TB_ERR_TAG]);
        }
        return;
    }
}

/* ------------------------------------------------------------------ for plc_http */

const uint16_t *plc_mqtt_slot(unsigned i)
{
    return s_tel[(i < BLOCKS) ? i : 0U];
}

void plc_mqtt_device_name(char out[PLC_MQTT_DEVICE_NAME_MAX + 1U])
{
    regs_to_str(&s_brk[BK_CLIENT_ID], SPLC_MQTT_BROKER_CRED_MAX_CHARS, out);
    if (out[0] == '\0') {
        memcpy(out, s_default_device, sizeof(s_default_device));
    }
}

/* ------------------------------------------------------------------ host-facing API */

void splc_mqtt_set_status(const splc_mqtt_status_t *st)
{
    if (st != NULL) {
        s_status = *st;
    }
}

void splc_mqtt_get_broker(splc_mqtt_broker_t *out, bool *app_configured, uint32_t *generation)
{
    if (out != NULL) {
        regs_to_str(&s_brk[BK_HOST],      SPLC_MQTT_BROKER_HOST_MAX_CHARS, out->host);
        regs_to_str(&s_brk[BK_CLIENT_ID], SPLC_MQTT_BROKER_CRED_MAX_CHARS, out->client_id);
        regs_to_str(&s_brk[BK_USERNAME],  SPLC_MQTT_BROKER_CRED_MAX_CHARS, out->username);
        regs_to_str(&s_brk[BK_PASSWORD],  SPLC_MQTT_BROKER_CRED_MAX_CHARS, out->password);
        out->port          = s_brk[BK_PORT];
        out->keepalive_sec = s_brk[BK_KEEPALIVE];
        out->use_tls           = (s_brk[BK_CONTROL] & SPLC_BROKER_CTRL_USE_TLS_BIT) != 0U;
        out->use_mtls          = out->use_tls && (s_brk[BK_CONTROL] & SPLC_BROKER_CTRL_USE_MTLS_BIT) != 0U;
        out->ignore_hostname   = out->use_tls && (s_brk[BK_CONTROL] & SPLC_BROKER_CTRL_IGNORE_HOSTNAME_BIT) != 0U;
        out->allow_self_signed = out->use_tls && (s_brk[BK_CONTROL] & SPLC_BROKER_CTRL_ALLOW_SELF_SIGNED_BIT) != 0U;
        out->clean_session     = (s_brk[BK_CONTROL] & SPLC_BROKER_CTRL_CLEAN_SESSION_BIT) != 0U;
        out->version           = (uint8_t)((s_brk[BK_CONTROL] & SPLC_BROKER_CTRL_VERSION_MASK) >>
                                       SPLC_BROKER_CTRL_VERSION_SHIFT);
        regs_to_str(&s_will[WL_TOPIC],   WL_TOPIC_CHARS,   out->will_topic);
        regs_to_str(&s_will[WL_PAYLOAD], WL_PAYLOAD_CHARS, out->will_payload);
        out->will_enabled = will_enabled_img(s_will) && !will_topic_empty(s_will);
        out->will_retain  = (s_will[WL_CONTROL] & PLC_MQTT_WILL_CTRL_RETAIN_BIT) != 0U;
        out->will_qos     = (uint8_t)((s_will[WL_CONTROL] & PLC_MQTT_WILL_CTRL_QOS_MASK) >>
                                      PLC_MQTT_WILL_CTRL_QOS_SHIFT);
    }
    if (app_configured != NULL) {
        *app_configured = s_app_configured;
    }
    if (generation != NULL) {
        *generation = s_generation;
    }
}

void splc_mqtt_set_default_device_name(const char *name)
{
    size_t i = 0;
    if (name != NULL) {
        for (; i < SPLC_MQTT_BROKER_CRED_MAX_CHARS && name[i] != '\0'; i++) {
            s_default_device[i] = name[i];
        }
    }
    s_default_device[i] = '\0';
}

#endif /* SPLC_MQTT_ENABLE */
/* ------------------------------------------------------------------ MQTT Commit & Status Control (0x38E0) */

#if SPLC_MQTT_SUB_ENABLE
#include "plc_mqtt_sub.h"
#endif
#if SPLC_TCP_ENABLE
#include "plc_tcp_client.h"
#endif

static uint16_t s_cs_status = SPLC_MQTT_COMMIT_STATUS_IDLE;
static uint16_t s_cs_error  = SPLC_MQTT_COMMIT_ERR_NONE;

void plc_mqtt_commit_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out)
{
    for (uint16_t i = 0U; i < quantity; i++) {
        uint16_t v = 0U;
        switch ((unsigned)offset + i) {
        case SPLC_MQTT_COMMIT_REG_STATUS:     v = s_cs_status; break;
        case SPLC_MQTT_COMMIT_REG_ERROR:      v = s_cs_error; break;
        case SPLC_MQTT_COMMIT_REG_ACTIVE_PUB: v = (uint16_t)plc_mqtt_active_count(); break;
#if SPLC_MQTT_ENABLE
        case SPLC_MQTT_COMMIT_REG_ACTIVE_HTTP: v = (uint16_t)active_of_kind(SPLC_OUTBOUND_KIND_HTTP_CLIENT); break;
#endif
#if SPLC_MQTT_SUB_ENABLE
        case SPLC_MQTT_COMMIT_REG_ACTIVE_SUB: v = (uint16_t)plc_mqtt_sub_active_count(); break;
#endif
#if SPLC_TCP_ENABLE
        case SPLC_MQTT_COMMIT_REG_ACTIVE_TCP: v = (uint16_t)plc_tcp_client_active_count(); break;
#endif
        default: break;                       /* +0 (write-only) reads 0 */
        }
        registers_out[i] = v;
    }
}

static void commit_discard_all(void)
{
    plc_mqtt_discard_draft();
#if SPLC_MQTT_SUB_ENABLE
    plc_mqtt_sub_discard_draft();
#endif
#if SPLC_TCP_ENABLE
    plc_tcp_client_discard_draft();
#endif
}

plc_mqtt_write_result_t plc_mqtt_commit_write(uint16_t offset, uint16_t quantity, const uint16_t *registers,
                                              bool (*save)(void))
{
    if (offset != SPLC_MQTT_COMMIT_REG_MAGIC || quantity != 1U) {
        return PLC_MQTT_WRITE_BAD_ADDRESS;
    }
    if (registers[0] != SPLC_MQTT_COMMIT_MAGIC) {
        log_warn(TAG, "MQTT commit rejected: bad magic 0x%04X", registers[0]);
        return PLC_MQTT_WRITE_VALUE;
    }

    s_cs_status = SPLC_MQTT_COMMIT_STATUS_VERIFYING;
    s_cs_error  = SPLC_MQTT_COMMIT_ERR_NONE;

    bool    ok  = plc_mqtt_validate_draft();
    uint8_t err = ok ? 0U : plc_mqtt_last_error();
#if SPLC_MQTT_SUB_ENABLE
    if (ok && !plc_mqtt_sub_validate_draft()) {
        ok  = false;
        err = plc_mqtt_sub_last_error();
    }
#endif
#if SPLC_TCP_ENABLE
    if (ok && !plc_tcp_client_validate_draft()) {
        ok  = false;
        err = plc_tcp_client_last_error();
    }
#endif
    if (!ok) {
        commit_discard_all();
        s_cs_status = SPLC_MQTT_COMMIT_STATUS_ERROR;
        s_cs_error  = (err != 0U) ? err : SPLC_MQTT_COMMIT_ERR_INVALID_FIELD;
        log_warn(TAG, "MQTT commit rejected: error %u -- nothing applied", (unsigned)s_cs_error);
        return PLC_MQTT_WRITE_OK;
    }

    plc_mqtt_commit_draft();
#if SPLC_MQTT_SUB_ENABLE
    plc_mqtt_sub_commit_draft();
#endif
#if SPLC_TCP_ENABLE
    plc_tcp_client_commit_draft();
#endif
    const bool flash_ok = (save == NULL) || save();
    s_cs_status = SPLC_MQTT_COMMIT_STATUS_SUCCESS;
    s_cs_error  = flash_ok ? SPLC_MQTT_COMMIT_ERR_NONE : SPLC_MQTT_COMMIT_ERR_FLASH;
    log_info(TAG, "MQTT commit done%s", flash_ok ? " (saved to Flash)" : " (RAM only: FLASH SAVE FAILED)");
    return PLC_MQTT_WRITE_OK;
}