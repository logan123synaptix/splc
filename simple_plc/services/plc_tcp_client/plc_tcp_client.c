/*
 * plc_tcp_client.c - Layer 3. See plc_tcp_client.h.
 */
#include "plc_tcp_client.h"

#if SPLC_TCP_ENABLE

#include <string.h>

#include "plc_tag.h"
#include "splc_log.h"
#include "plc_mqtt.h"            /* plc_mqtt_device_name(): the {device} token */
#include "plc_rtc.h"
#if SPLC_REAL_ENABLE
#include "plc_tagtype.h"
#endif
#include "splc_mqtt_fmt.h"       /* the same template checker and renderer as the publish blocks */
#include "splc_mqtt_wire.h"      /* SPLC_MQTT_COMMIT_ERR_*: the error codes are shared */

static const char *TAG = "PLC_TCP";

#define BLOCKS PLC_TCP_BLOCKS
#define REGS   PLC_TCP_BLOCK_REGS

_Static_assert(PLC_TCP_FLASH_SIZE == PLC_TCP_BLOCKS * PLC_TCP_BLOCK_REGS * 2U, "Flash image = every register of every block");

static uint16_t s_run[BLOCKS][REGS];     /* RUNNING blocks, all-zero = disabled */
static uint16_t s_draft[BLOCKS][REGS];   /* valid only where the mask bit is set: every register, so COMMIT sees a write into a reserved one */
static uint8_t  s_draft_mask;            /* one bit per block */
_Static_assert(PLC_TCP_BLOCKS <= 8U, "s_draft_mask is 8 bits: one bit per block");
static uint8_t  s_last_err;

/* ------------------------------------------------------------------ validation */

static bool fail(uint8_t code)
{
    if (s_last_err == 0U) { s_last_err = code; }
    return false;
}

uint8_t plc_tcp_client_last_error(void) { return s_last_err; }

static bool tag_ok(uint16_t v) { return v == SPLC_TCP_TAG_NONE || v < MAX_TAGS; }

/* A string field: a NUL must appear inside the field (at most `chars` characters + NUL) and every byte before it
 * is ASCII (< 0x80). Control characters are allowed (a heartbeat or a template may hold CR LF). */
static bool str_ok(const uint16_t *r, unsigned chars)
{
    for (unsigned i = 0U; i <= chars; i++) {          /* NUL at position `chars` at the latest */
        const uint8_t c = (uint8_t)(((i & 1U) != 0U) ? (r[i / 2U] & 0xFFU) : (r[i / 2U] >> 8));
        if (c == 0U)   { return true; }
        if (c >= 0x80U) { return false; }
    }
    return false;
}

static char reg_char(const uint16_t *r, unsigned i)
{
    return (char)(((i & 1U) == 0U) ? (r[i / 2U] >> 8) : (r[i / 2U] & 0xFFU));
}

static bool str_empty(const uint16_t *r) { return reg_char(r, 0U) == '\0'; }

static bool is_alnum(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

/* 0 = accepted, 1 = empty, 8 = not accepted. Accepted: letters, digits, '.', '-', '_'; starts and ends with a
 * letter or digit; no "..". This covers a host name and a dotted IPv4 address. IPv6 and a "host:port" form are
 * not accepted (the port has its own register). [ĐỀ XUẤT: the App has not said what "wrong" means.] */
static uint8_t host_check(const uint16_t *r)
{
    unsigned n = 0U;
    char prev = '\0';
    for (unsigned i = 0U; i < SPLC_TCP_HOST_CHARS; i++) {
        const char c = reg_char(r, i);
        if (c == '\0') { break; }
        if (!is_alnum(c) && c != '.' && c != '-' && c != '_') { return SPLC_MQTT_COMMIT_ERR_URL_INVALID; }
        if (n == 0U && !is_alnum(c))                           { return SPLC_MQTT_COMMIT_ERR_URL_INVALID; }
        if (c == '.' && prev == '.')                           { return SPLC_MQTT_COMMIT_ERR_URL_INVALID; }
        prev = c;
        n++;
    }
    if (n == 0U)          { return SPLC_MQTT_COMMIT_ERR_TOPIC_EMPTY; }
    if (!is_alnum(prev))  { return SPLC_MQTT_COMMIT_ERR_URL_INVALID; }
    return 0U;
}

static bool block_valid(const uint16_t *b, unsigned idx)
{
    (void)idx;                             /* only the log lines use it, and a build may compile them out */
    const uint16_t ctl = b[SPLC_TCP_OFF_CONTROL];
    bool res_zero = (ctl & SPLC_TCP_CTRL_RESERVED_MASK) == 0U && b[SPLC_TCP_OFF_RESERVED0] == 0U;
    for (unsigned i = 0U; i < SPLC_TCP_RESERVED1_REGS; i++) {
        if (b[SPLC_TCP_OFF_RESERVED1 + i] != 0U) { res_zero = false; }
    }
    if (!res_zero) {                       /* rejected whether the block is enabled or not (same rule as Subscribe) */
        log_warn(TAG, "block %u: a reserved register or bit is not 0", idx);
        return fail(SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO);
    }
    if ((ctl & SPLC_TCP_CTRL_ENABLE_BIT) == 0U) {
        return true;                       /* a block the App no longer uses is not checked further */
    }

    /* Every rule below is a field rule: code 6. Rules not in the App's table are marked [ĐỀ XUẤT]. */
    if (((ctl & SPLC_TCP_CTRL_PAYLOAD_MASK) >> SPLC_TCP_CTRL_PAYLOAD_SHIFT) != SPLC_TCP_PAYLOAD_CUSTOM) {
        log_warn(TAG, "block %u: PayloadMode must be 2", idx);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    if (((ctl & SPLC_TCP_CTRL_REG_MASK) >> SPLC_TCP_CTRL_REG_SHIFT) > SPLC_TCP_REG_ON_CONNECT) {
        log_warn(TAG, "block %u: Registration code", idx);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    if (b[SPLC_TCP_OFF_REMOTE_PORT] == 0U) {          /* [ĐỀ XUẤT] port 1..65535 */
        log_warn(TAG, "block %u: remote_port 0", idx);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    /* Ranges [CHỐT, App 16/12/2026]: reconnect_delay_sec and heartbeat_interval_sec take any 16-bit value; interval_sec
     * must be 1..65535 when the block is Cyclic (checked below, code 6). */
    for (unsigned t = SPLC_TCP_OFF_TRIG_TAG; t <= SPLC_TCP_OFF_ERROR_TAG; t++) {
        if (!tag_ok(b[t])) {
            log_warn(TAG, "block %u: tag index at +%u", idx, t);
            return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
        }
    }
    const uint16_t n = b[SPLC_TCP_OFF_TAG_COUNT];
    if (n > SPLC_TCP_MAX_TAGS) {
        log_warn(TAG, "block %u: tag_count %u", idx, n);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    for (unsigned i = 0U; i < SPLC_TCP_MAX_TAGS; i++) {
        const uint16_t v = b[SPLC_TCP_OFF_TAG_INDICES + i];
        const bool used = (i < n);
        /* listed tags must exist (0xFFFF is not a tag [ĐỀ XUẤT]); with tag_count = 0 all 8 are 0xFFFF */
        if ((used && v >= MAX_TAGS) || (n == 0U && v != SPLC_TCP_TAG_NONE)) {
            log_warn(TAG, "block %u: tag_indices[%u] = %u", idx, i, v);
            return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
        }
    }
    if (!str_ok(&b[SPLC_TCP_OFF_REMOTE_HOST], SPLC_TCP_HOST_CHARS) ||
        !str_ok(&b[SPLC_TCP_OFF_HEARTBEAT], SPLC_TCP_HEARTBEAT_CHARS) ||
        !str_ok(&b[SPLC_TCP_OFF_REGISTRATION], SPLC_TCP_REGISTRATION_CHARS) ||
        !str_ok(&b[SPLC_TCP_OFF_TEMPLATE], SPLC_TCP_TEMPLATE_CHARS)) {
        log_warn(TAG, "block %u: a string has no NUL in its field or holds a non-ASCII byte", idx);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    /* [CHỐT, App 16/12/2026] cross-field rules, all code 6 */
    if ((ctl & SPLC_TCP_CTRL_TRIGGER_BIT) != 0U && b[SPLC_TCP_OFF_INTERVAL] == 0U) {
        log_warn(TAG, "block %u: Cyclic with interval_sec 0", idx);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    if (((ctl & SPLC_TCP_CTRL_REG_MASK) >> SPLC_TCP_CTRL_REG_SHIFT) == SPLC_TCP_REG_ON_CONNECT &&
        str_empty(&b[SPLC_TCP_OFF_REGISTRATION])) {
        log_warn(TAG, "block %u: Registration OnConnect with an empty registration_payload", idx);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    if (b[SPLC_TCP_OFF_HEARTBEAT_INTERVAL] != 0U && str_empty(&b[SPLC_TCP_OFF_HEARTBEAT])) {
        log_warn(TAG, "block %u: heartbeat_interval_sec > 0 with an empty heartbeat_payload", idx);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }

    /* remote_host: 1 = empty, 8 = not a host name or IPv4 address [ĐỀ XUẤT: the codes wait for the App]. */
    const uint8_t h = host_check(&b[SPLC_TCP_OFF_REMOTE_HOST]);
    if (h != 0U) {
        log_warn(TAG, "block %u: remote_host refused (code %u)", idx, (unsigned)h);
        return fail(h);
    }

    /* template: tokens and worst-case size with the publish checker. An unknown token ({unit} too) or a
     * K above tag_count is code 3, a worst case above 255 bytes + NUL is code 4. */
    char tmpl[SPLC_TCP_TEMPLATE_CHARS + 1U];
    unsigned tn = 0U;
    for (unsigned i = 0U; i < SPLC_TCP_TEMPLATE_CHARS; i++) {
        const char c = reg_char(&b[SPLC_TCP_OFF_TEMPLATE], i);
        if (c == '\0') { break; }
        tmpl[tn++] = c;
    }
    tmpl[tn] = '\0';
    const splc_mqtt_fmt_err_t e =
        splc_mqtt_fmt_check_template(tmpl, SPLC_TCP_TEMPLATE_CHARS, (uint8_t)n, SPLC_TCP_TEMPLATE_CHARS + 1U);
    if (e != SPLC_MQTT_FMT_OK) {
        log_warn(TAG, "block %u: template refused (%d)", idx, (int)e);
        return fail((e == SPLC_MQTT_FMT_ERR_TOO_LONG) ? SPLC_MQTT_COMMIT_ERR_TOO_LONG : SPLC_MQTT_COMMIT_ERR_JSON_SYNTAX);
    }
    return true;
}

/* --------------------------------------------------------------------- API */

/* ------------------------------------------------------------------ runtime state (scan + host API) */

typedef struct {
    bool     connected;     /* what the host reported */
    bool     conn_valid;    /* conn_tag already holds conn_last */
    bool     conn_last;
    bool     prev_trig;
    bool     armed;         /* Cyclic: the first send of this run was made */
    bool     pending;
    bool     wake;
    bool     boot_done;     /* the one wake after a COMMIT / start (reconnect_delay_sec 0) was decided */
    bool     in_flight;
    bool     stale;         /* the config changed while in flight: no tags at the end */
    bool     have_result;
    bool     result_ok;
    uint16_t req_id;
    uint32_t last_ms;
    uint32_t sent_ms;
    uint16_t busy_tag, done_tag, error_tag;   /* copied at send time: the config may change under a flight */
} slot_rt_t;

static slot_rt_t        s_rt[BLOCKS];
static uint16_t         s_pulse[BLOCKS][2];   /* tag + 1 of a pulse to drop at the next scan, 0 = none; [0] done, [1] error */
static uint32_t         s_gen;
static uint16_t         s_req_id;
static splc_tcp_send_fn s_send;
static void            *s_send_ctx;

static bool tag_idx_ok(uint16_t t) { return t < MAX_TAGS; }
static void put_tag(uint16_t t, int32_t v) { if (tag_idx_ok(t)) { tag_write(t, v); } }

static void pulse(unsigned slot, unsigned which, uint16_t tag)
{
    if (tag_idx_ok(tag)) {
        tag_write(tag, 1);
        s_pulse[slot][which] = (uint16_t)(tag + 1U);
    }
}

/* One place for "is the slot running": the Enable bit only [CHỐT, App 16/12/2026]. The Active Count (0x38E6) is a
 * read-only report of how many running blocks are enabled; it does not gate a slot, so block 1 runs on its own. */
static bool slot_active(unsigned k)
{
    return (s_run[k][SPLC_TCP_OFF_CONTROL] & SPLC_TCP_CTRL_ENABLE_BIT) != 0U;
}

/* The running config of a slot was replaced (or cleared): forget the trigger state, keep what the host told
 * us (connected) and an in-flight send, which ends silently. */
static void slot_changed(unsigned k)
{
    slot_rt_t *rt = &s_rt[k];
    if (rt->in_flight && !rt->stale) {
        put_tag(rt->busy_tag, 0);
        rt->stale = true;
    }
    rt->conn_valid = false;
    rt->prev_trig  = false;
    rt->armed      = false;
    rt->pending    = false;
    rt->wake       = false;
    rt->boot_done  = false;
}

void plc_tcp_client_clear_all(void)
{
    memset(s_run, 0, sizeof(s_run));
    memset(s_draft, 0, sizeof(s_draft));
    s_draft_mask = 0U;
    for (unsigned i = 0U; i < BLOCKS; i++) { slot_changed(i); }
    s_gen++;
}

void plc_tcp_client_init(void)
{
    memset(s_rt, 0, sizeof(s_rt));
    memset(s_pulse, 0, sizeof(s_pulse));
    plc_tcp_client_clear_all();
    s_last_err = 0U;
}

plc_tcp_write_result_t plc_tcp_client_write(uint16_t offset, uint16_t quantity, const uint16_t *registers)
{
    if ((uint32_t)offset + (uint32_t)quantity > PLC_TCP_REGS) {
        return PLC_TCP_WRITE_BAD_ADDRESS;
    }
    for (uint16_t i = 0U; i < quantity; i++) {
        const uint32_t o = (uint32_t)offset + i;
        const unsigned blk = (unsigned)(o / REGS);
        if ((s_draft_mask & (1U << blk)) == 0U) {
            memcpy(s_draft[blk], s_run[blk], sizeof(s_run[blk]));       /* a partial write keeps the rest */
            s_draft_mask |= (uint8_t)(1U << blk);
        }
        s_draft[blk][o % REGS] = registers[i];
    }
    return PLC_TCP_WRITE_OK;
}

bool plc_tcp_client_validate_draft(void)
{
    s_last_err = 0U;
    for (unsigned i = 0U; i < BLOCKS; i++) {
        if ((s_draft_mask & (1U << i)) != 0U && !block_valid(s_draft[i], i)) {
            return false;
        }
    }
    return true;
}

void plc_tcp_client_commit_draft(void)
{
    unsigned enabled = 0U;
    for (unsigned i = 0U; i < BLOCKS; i++) {
        if ((s_draft_mask & (1U << i)) != 0U) {
            memcpy(s_run[i], s_draft[i], sizeof(s_run[i]));
            slot_changed(i);
        }
        if ((s_run[i][SPLC_TCP_OFF_CONTROL] & SPLC_TCP_CTRL_ENABLE_BIT) != 0U) { enabled++; }
    }
    if (s_draft_mask != 0U) {
        s_gen++;                                   /* the host re-reads the slots */
        log_info(TAG, "COMMIT: draft_mask=0x%02X, %u block(s) enabled", (unsigned)s_draft_mask, enabled);
    }
    s_draft_mask = 0U;
}

void plc_tcp_client_discard_draft(void) { s_draft_mask = 0U; }

uint32_t plc_tcp_client_capabilities(void)
{
    return (s_send != NULL) ? PLC_TCP_CAP_TCP_CLIENT : 0U;
}

unsigned plc_tcp_client_active_count(void)
{
    unsigned n = 0U;
    for (unsigned i = 0U; i < BLOCKS; i++) {
        if ((s_run[i][SPLC_TCP_OFF_CONTROL] & SPLC_TCP_CTRL_ENABLE_BIT) != 0U) { n++; }   /* a RUNNING block is always valid */
    }
    return n;
}

bool plc_tcp_client_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out)
{
    if (registers_out == NULL || (uint32_t)offset + (uint32_t)quantity > PLC_TCP_REGS) {
        return false;
    }
    for (uint16_t i = 0U; i < quantity; i++) {
        const uint32_t r = (uint32_t)offset + i;
        registers_out[i] = s_run[r / REGS][r % REGS];
    }
    return true;
}

void plc_tcp_client_export(uint8_t *out)
{
    for (unsigned b = 0U; b < BLOCKS; b++) {
        for (unsigned r = 0U; r < REGS; r++) {
            const uint16_t v = s_run[b][r];
            *out++ = (uint8_t)(v >> 8);
            *out++ = (uint8_t)v;
        }
    }
}

static void decode_block(const uint8_t *in, uint16_t *b)
{
    for (unsigned r = 0U; r < REGS; r++) {
        b[r] = (uint16_t)(((uint16_t)in[2U * r] << 8) | in[2U * r + 1U]);
    }
}

bool plc_tcp_client_import(const uint8_t *in)
{
    uint16_t tmp[REGS];                    /* one block at a time: nothing is applied until both pass */
    s_last_err = 0U;
    for (unsigned b = 0U; b < BLOCKS; b++) {
        decode_block(in + b * REGS * 2U, tmp);
        if (!block_valid(tmp, b)) {
            return false;
        }
    }
    for (unsigned b = 0U; b < BLOCKS; b++) {
        decode_block(in + b * REGS * 2U, s_run[b]);
    }
    s_draft_mask = 0U;
    for (unsigned b = 0U; b < BLOCKS; b++) { slot_changed(b); }
    s_gen++;
    return true;
}

/* ------------------------------------------------------------------ host side */

bool splc_tcp_register(splc_tcp_send_fn fn, void *ctx)
{
    if (fn == NULL) {
        return false;
    }
    s_send     = fn;
    s_send_ctx = ctx;
    return true;
}

uint32_t splc_tcp_generation(void) { return s_gen; }

static void get_str(const uint16_t *r, unsigned max_chars, char *out)
{
    unsigned n = 0U;
    for (; n < max_chars; n++) {
        const char c = reg_char(r, n);
        if (c == '\0') { break; }
        out[n] = c;
    }
    out[n] = '\0';
}

bool splc_tcp_get(uint8_t slot, splc_tcp_config_t *out)
{
    if (out == NULL || slot >= BLOCKS || !slot_active(slot)) {
        return false;
    }
    const uint16_t *b = s_run[slot];
    out->slot                   = slot;
    out->registration           = ((b[SPLC_TCP_OFF_CONTROL] & SPLC_TCP_CTRL_REG_MASK) >> SPLC_TCP_CTRL_REG_SHIFT) == SPLC_TCP_REG_ON_CONNECT;
    out->remote_port            = b[SPLC_TCP_OFF_REMOTE_PORT];
    out->reconnect_delay_sec    = b[SPLC_TCP_OFF_RECONNECT_DELAY];
    out->heartbeat_interval_sec = b[SPLC_TCP_OFF_HEARTBEAT_INTERVAL];
    get_str(&b[SPLC_TCP_OFF_REMOTE_HOST], SPLC_TCP_HOST_CHARS, out->remote_host);
    get_str(&b[SPLC_TCP_OFF_HEARTBEAT], SPLC_TCP_HEARTBEAT_CHARS, out->heartbeat_payload);
    get_str(&b[SPLC_TCP_OFF_REGISTRATION], SPLC_TCP_REGISTRATION_CHARS, out->registration_payload);
    return true;
}

void splc_tcp_set_connected(uint8_t slot, bool connected)
{
    if (slot < BLOCKS) { s_rt[slot].connected = connected; }      /* the tag is written by the next scan */
}

bool splc_tcp_take_wake(uint8_t slot)
{
    if (slot >= BLOCKS || !s_rt[slot].wake) { return false; }
    s_rt[slot].wake = false;
    return true;
}

void splc_tcp_complete(uint8_t slot, uint16_t req_id, bool ok)
{
    if (slot < BLOCKS) {
        slot_rt_t *rt = &s_rt[slot];
        if (rt->in_flight && req_id == rt->req_id && !rt->have_result) {
            rt->result_ok   = ok;
            rt->have_result = true;                           /* the tags are written by the next scan */
        }
    }
}

/* ------------------------------------------------------------------ library side: the scan */

/* The payload: the Custom template with the block's tag_count tags bound. -1 when it does not render (a REAL
 * tag that is NaN / Inf). Same fill of splc_mqtt_fmt_in_t as plc_http.c. */
static char s_payload[SPLC_TCP_TEMPLATE_CHARS + 1U];

static int render(const uint16_t *b)
{
    splc_mqtt_fmt_in_t in;
    char               device[PLC_MQTT_DEVICE_NAME_MAX + 1U];
    uint32_t           epoch = 0U;

    memset(&in, 0, sizeof(in));
    plc_mqtt_device_name(device);
    in.device = device;
    in.count  = (uint8_t)b[SPLC_TCP_OFF_TAG_COUNT];
    for (unsigned k = 0U; k < SPLC_TCP_MAX_TAGS; k++) {
        in.tag[k] = b[SPLC_TCP_OFF_TAG_INDICES + k];
#if SPLC_REAL_ENABLE
        in.kind[k] = SPLC_MQTT_FMT_KIND_INT;
#endif
        if (k < in.count) {
            in.val[k] = tag_read(in.tag[k]);
#if SPLC_REAL_ENABLE
            const plc_tagtype_t type = plc_tagtype_get(in.tag[k]);
            if (type == PLC_TAGTYPE_REAL) {
                if (!splc_mqtt_fmt_real_is_finite((uint32_t)in.val[k])) { return -1; }
                in.kind[k] = SPLC_MQTT_FMT_KIND_REAL;
            } else if (type == PLC_TAGTYPE_BOOL) {
                in.kind[k] = SPLC_MQTT_FMT_KIND_BOOL;
            }
#endif
        }
    }
    in.ts = plc_rtc_get_epoch(&epoch) ? epoch : 0U;

    char tmpl[SPLC_TCP_TEMPLATE_CHARS + 1U];
    get_str(&b[SPLC_TCP_OFF_TEMPLATE], SPLC_TCP_TEMPLATE_CHARS, tmpl);
    return splc_mqtt_fmt_custom(s_payload, sizeof(s_payload), tmpl, SPLC_TCP_TEMPLATE_CHARS, &in);
}

/* Event: a rising edge of trig_tag. Cyclic: every interval_sec (at least 1 s [ĐỀ XUẤT]) while trig_tag is set
 * or has no tag; the first send comes at once.
 * Link down, Cyclic [CHỐT, App 16/12/2026]:
 *   reconnect_delay_sec > 0  the slot stays disarmed (the host reconnects by its timer); the first send follows
 *                            the connect at once and nothing piles up.
 *   reconnect_delay_sec = 0  there is no timer, so every interval_sec tick goes to send_data(), which wakes the
 *                            host once and pulses the error tag (the data of that tick is not sent). */
static void update_trigger(const uint16_t *b, slot_rt_t *rt, uint32_t now_ms)
{
    const uint16_t trig = b[SPLC_TCP_OFF_TRIG_TAG];
    const bool has = tag_idx_ok(trig);
    const bool on  = has && tag_read(trig) != 0;

    if ((b[SPLC_TCP_OFF_CONTROL] & SPLC_TCP_CTRL_TRIGGER_BIT) == 0U) {            /* Event */
        if (on && !rt->prev_trig) { rt->pending = true; }
        rt->prev_trig = on;
        return;
    }
    uint32_t interval = (uint32_t)b[SPLC_TCP_OFF_INTERVAL];                         /* Cyclic */
    if (interval == 0U) { interval = 1U; }
    const bool no_timer = b[SPLC_TCP_OFF_RECONNECT_DELAY] == 0U;
    if ((has && !on) || (!rt->connected && !no_timer)) {
        rt->armed   = false;
        rt->pending = false;
    } else if (!rt->armed || (uint32_t)(now_ms - rt->last_ms) >= interval * 1000U) {
        rt->armed   = true;
        rt->last_ms = now_ms;
        rt->pending = true;
    }
}

static void send_data(unsigned i, const uint16_t *b, uint32_t now_ms)
{
    slot_rt_t *rt = &s_rt[i];
    const uint16_t error_tag = b[SPLC_TCP_OFF_ERROR_TAG];

    if (!rt->connected) {                         /* a trigger or tick with the link down: not sent, the host may reconnect now */
        rt->wake = true;
        pulse(i, 1U, error_tag);
        return;
    }
    const int len = render(b);
    if (len <= 0) {                               /* does not render, or an empty template: nothing to send */
        pulse(i, 1U, error_tag);
        return;
    }
    splc_tcp_send_t req;
    req.slot = (uint8_t)i;
    if (++s_req_id == 0U) { s_req_id = 1U; }
    req.req_id = s_req_id;
    req.data   = s_payload;
    req.len    = (size_t)len;

    /* set before the call: the host may complete from inside it */
    rt->in_flight   = true;
    rt->stale       = false;
    rt->have_result = false;
    rt->req_id      = req.req_id;
    rt->sent_ms     = now_ms;
    rt->busy_tag    = b[SPLC_TCP_OFF_BUSY_TAG];
    rt->done_tag    = b[SPLC_TCP_OFF_DONE_TAG];
    rt->error_tag   = error_tag;
    if (s_send(&req, s_send_ctx) == 0) {
        put_tag(rt->busy_tag, 1);
    } else {
        rt->in_flight = false;
        pulse(i, 1U, error_tag);
    }
}

void plc_tcp_client_scan(uint32_t now_ms)
{
    for (unsigned i = 0U; i < BLOCKS; i++) {      /* the rules of this cycle have seen last cycle's pulses */
        for (unsigned p = 0U; p < 2U; p++) {
            if (s_pulse[i][p] != 0U) {
                tag_write((uint16_t)(s_pulse[i][p] - 1U), 0);
                s_pulse[i][p] = 0U;
            }
        }
    }
    if (s_send == NULL) {
        return;
    }
    for (unsigned i = 0U; i < BLOCKS; i++) {
        slot_rt_t *rt = &s_rt[i];

        if (rt->in_flight && !rt->have_result && (uint32_t)(now_ms - rt->sent_ms) >= PLC_TCP_BACKSTOP_SEC * 1000U) {
            rt->result_ok   = false;              /* the host never answered: end it like a failed send */
            rt->have_result = true;
        }
        if (rt->in_flight && rt->have_result) {
            if (!rt->stale) {
                put_tag(rt->busy_tag, 0);
                pulse(i, rt->result_ok ? 0U : 1U, rt->result_ok ? rt->done_tag : rt->error_tag);
            }
            rt->in_flight   = false;
            rt->stale       = false;
            rt->have_result = false;
        }

        if (!slot_active(i)) {
            continue;
        }
        const uint16_t *b = s_run[i];
        const uint16_t conn = b[SPLC_TCP_OFF_CONN_TAG];
        if (!rt->conn_valid || rt->conn_last != rt->connected) {
            put_tag(conn, rt->connected ? 1 : 0);
            rt->conn_last  = rt->connected;
            rt->conn_valid = true;
        }
        if (!rt->boot_done) {                     /* once per COMMIT / start, reconnect_delay_sec 0 [CHỐT, App 16/12/2026] */
            rt->boot_done = true;                 /* a failed first connect is not retried: the next Trig / tick wakes it */
            const bool reg = ((b[SPLC_TCP_OFF_CONTROL] & SPLC_TCP_CTRL_REG_MASK) >> SPLC_TCP_CTRL_REG_SHIFT) == SPLC_TCP_REG_ON_CONNECT;
            if (b[SPLC_TCP_OFF_RECONNECT_DELAY] == 0U && !rt->connected && (reg || b[SPLC_TCP_OFF_HEARTBEAT_INTERVAL] != 0U)) {
                rt->wake = true;                  /* registration / heartbeat need a live link: connect now, no pulse */
            }
        }
        update_trigger(b, rt, now_ms);
        if (rt->in_flight) {
            rt->pending = false;                  /* a trigger while Busy is dropped */
        }
        if (rt->pending) {
            rt->pending = false;
            send_data(i, b, now_ms);              /* one attempt per slot per scan */
        }
    }
}

#endif /* SPLC_TCP_ENABLE */