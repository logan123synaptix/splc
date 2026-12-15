/*
 * plc_tcp_client.c - Layer 3. See plc_tcp_client.h.
 */
#include "plc_tcp_client.h"

#if SPLC_TCP_ENABLE

#include <string.h>

#include "plc_tag.h"
#include "splc_log.h"
#include "splc_mqtt_wire.h"      /* SPLC_MQTT_COMMIT_ERR_*: the error codes are shared */

static const char *TAG = "PLC_TCP";

#define BLOCKS PLC_TCP_BLOCKS
#define REGS   PLC_TCP_BLOCK_REGS

_Static_assert(PLC_TCP_FLASH_SIZE == PLC_TCP_BLOCKS * PLC_TCP_BLOCK_REGS * 2U, "Flash image = every register of every block");

static uint16_t s_run[BLOCKS][REGS];     /* RUNNING blocks, all-zero = disabled */
static uint8_t  s_last_err;

/* ------------------------------------------------------------------ validation */

static bool fail(uint8_t code)
{
    if (s_last_err == 0U) { s_last_err = code; }
    return false;
}

uint8_t plc_tcp_client_last_error(void) { return s_last_err; }

static bool tag_ok(uint16_t v) { return v == SPLC_TCP_TAG_NONE || v < MAX_TAGS; }

/* A string field: a NUL must appear inside the field (63 + NUL, 15 + NUL, ...) and every byte before it
 * is ASCII (< 0x80). Control characters are allowed (a heartbeat or a template may hold CR LF). */
static bool str_ok(const uint16_t *r, unsigned regs)
{
    for (unsigned i = 0U; i < regs * 2U; i++) {
        const uint8_t c = (uint8_t)(((i & 1U) != 0U) ? (r[i / 2U] & 0xFFU) : (r[i / 2U] >> 8));
        if (c == 0U)   { return true; }
        if (c >= 0x80U) { return false; }
    }
    return false;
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
    /* [CHƯA XÁC MINH] no range for reconnect_delay_sec / heartbeat_interval_sec / interval_sec: the App's
     * table gives none. Step 3 decides (a cyclic block with interval 0 would send every pass). */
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
    if (!str_ok(&b[SPLC_TCP_OFF_REMOTE_HOST], SPLC_TCP_HOST_REGS) ||
        !str_ok(&b[SPLC_TCP_OFF_HEARTBEAT], SPLC_TCP_HEARTBEAT_REGS) ||
        !str_ok(&b[SPLC_TCP_OFF_REGISTRATION], SPLC_TCP_REGISTRATION_REGS) ||
        !str_ok(&b[SPLC_TCP_OFF_TEMPLATE], SPLC_TCP_TEMPLATE_REGS)) {
        log_warn(TAG, "block %u: a string has no NUL in its field or holds a non-ASCII byte", idx);
        return fail(SPLC_MQTT_COMMIT_ERR_INVALID_FIELD);
    }
    /* Step 3 adds here: remote_host empty (code 1) / not accepted (code 8) [ĐỀ XUẤT, waiting for the App],
     * template with {unit} and worst-case expansion > 255 bytes (code 4), using the shared template checker. */
    return true;
}

/* --------------------------------------------------------------------- API */

void plc_tcp_client_init(void)
{
    memset(s_run, 0, sizeof(s_run));
    s_last_err = 0U;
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
    return true;
}

#endif /* SPLC_TCP_ENABLE */