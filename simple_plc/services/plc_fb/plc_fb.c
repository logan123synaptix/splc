#include "plc_fb.h"

#include <stdbool.h>
#include <string.h>

#include "plc_rule.h"   /* g_rule_table / g_rule_runtime / g_rule_count, MAX_RULES: read-only, Timer telemetry */
#include "plc_tag.h"

/*
 * plc_fb.c - Layer 3. See plc_fb.h for the register contract and what this
 * module does (and does not) do yet.
 *
 * Register offsets inside one 8-register record. Both record kinds share
 * the first four; the rest differ (Structs doc sections 3.6 / 3.7):
 *   +0        status_bits            (firmware-owned)
 *   +1        mode                   (Host-written)
 *   +2..+3    pt_ms   / preset_value (Host-written, High Word first)
 *   +4..+5    et_ms   / current_value(firmware-owned, High Word first)
 *   +6        Timer: rule_ref (Host-written): rule index + 1, 0 = none (8d)
 *             Counter: cv_tag_index (Host-written): the tag that holds this
 *             counter's CV (wire name: retain_tag_index)
 *   +7        reserved
 */
#define FB_F_STATUS   0U
#define FB_F_MODE     1U
#define FB_F_PRESET_HI 2U
#define FB_F_PRESET_LO 3U
#define FB_F_VALUE_HI 4U
#define FB_F_VALUE_LO 5U
#define FB_F_CV_TAG   6U   /* Counter only */
#define FB_F_RULE_REF 6U   /* Timer only */

typedef struct {
    uint16_t mode;
    uint32_t pt_ms;
    uint16_t rule_ref;   /* rule index + 1; PLC_FB_RULE_REF_NONE = unbound */
} timer_cfg_t;

typedef struct {
    uint16_t mode;
    int32_t  preset;
    uint16_t cv_tag;
} counter_cfg_t;

/* Running config: what FC03 reads return and what is saved to Flash. */
static timer_cfg_t   s_timer[PLC_FB_TIMERS];
static counter_cfg_t s_counter[PLC_FB_COUNTERS];

/* Timer telemetry, refreshed once per scan by plc_fb_scan() and returned by
 * FC03 reads. Not part of the config: never saved, never drafted. */
static uint16_t s_timer_status[PLC_FB_TIMERS];
static uint32_t s_timer_et[PLC_FB_TIMERS];

/* Draft: what the Host has written since the last COMMIT / discard. A
 * block's draft content is meaningful only while its bit is set in
 * s_draft_mask (bit i = Timer i, bit TIMERS + i = Counter i; default 8 + 8). */
static timer_cfg_t   s_timer_draft[PLC_FB_TIMERS];
static counter_cfg_t s_counter_draft[PLC_FB_COUNTERS];
static uint16_t      s_draft_mask;

#define MASK_TIMER(i)    ((uint16_t)(1U << (i)))
#define MASK_COUNTER(i)  ((uint16_t)(1U << (PLC_FB_TIMERS + (i))))
#define MASK_ALL         ((uint16_t)0xFFFFU)

_Static_assert(PLC_FB_TIMERS + PLC_FB_COUNTERS <= 16U, "s_draft_mask is 16 bits: one bit per Timer and Counter");
_Static_assert(PLC_FB_TIMERS >= 1U && PLC_FB_COUNTERS >= 1U, "at least one Timer and one Counter");

/*
 * The tag that holds a Counter's CV is chosen by the Host (the App's
 * "Storage Register (CV)"): the Rule Engine's INC_COUNTER rules count in
 * that tag, which can be a VFLAG, VREG, VREG_RETAIN or COUNTER tag. It is
 * NOT tied to the Counter's own index. Only kinds a rule may write and that
 * hold a number are accepted; DI/DO/AI/Modbus tags make no sense as a CV.
 */
static bool cv_tag_allowed(uint16_t idx)
{
    if (idx >= MAX_TAGS) {
        return false;
    }
    switch (tag_get_kind(idx)) {
        case TAG_VFLAG:
        case TAG_VREG:
        case TAG_VREG_RETAIN:
        case TAG_COUNTER:
            return true;
        default:
            return false;
    }
}

static bool counter_q(const counter_cfg_t *c, int32_t cv)
{
    switch (c->mode) {
        case PLC_FB_COUNTER_CTU: return cv >= c->preset;
        case PLC_FB_COUNTER_CTD: return cv <= 0;
        default:                 return false;
    }
}

static void counters_set_disabled(counter_cfg_t *c)
{
    for (uint16_t i = 0U; i < PLC_FB_COUNTERS; i++) {
        c[i].mode       = PLC_FB_MODE_NONE;
        c[i].preset     = 0;
        c[i].cv_tag = PLC_FB_CV_TAG_NONE;
    }
}

static void timer_telemetry_clear(void)
{
    memset(s_timer_status, 0, sizeof(s_timer_status));
    memset(s_timer_et, 0, sizeof(s_timer_et));
}

static void running_set_disabled(void)
{
    memset(s_timer, 0, sizeof(s_timer));
    counters_set_disabled(s_counter);
    timer_telemetry_clear();
}

void plc_fb_init(void)
{
    running_set_disabled();
    memset(s_timer_draft, 0, sizeof(s_timer_draft));
    counters_set_disabled(s_counter_draft);
    s_draft_mask = 0U;
}

/* Where register `r` of the window (0..PLC_FB_REG_COUNT-1) lives. */
typedef enum { FB_LOC_TIMER, FB_LOC_COUNTER, FB_LOC_GAP } fb_loc_t;

static fb_loc_t fb_locate(uint16_t r, uint16_t *blk, uint16_t *f)
{
    if (r < PLC_FB_TIMER_SPAN) {
        *blk = (uint16_t)(r / PLC_FB_BLOCK_REGS);
        *f   = (uint16_t)(r % PLC_FB_BLOCK_REGS);
        return FB_LOC_TIMER;
    }
    if (r >= PLC_FB_COUNTER_OFF) {
        uint16_t o = (uint16_t)(r - PLC_FB_COUNTER_OFF);
        *blk = (uint16_t)(o / PLC_FB_BLOCK_REGS);
        *f   = (uint16_t)(o % PLC_FB_BLOCK_REGS);
        return FB_LOC_COUNTER;
    }
    return FB_LOC_GAP;   /* between the Timer span and the aligned Counter start */
}

/* Value of one register of the block, `r` = 0..PLC_FB_REG_COUNT-1. */
static uint16_t read_reg(uint16_t r)
{
    uint16_t blk;
    uint16_t f;
    fb_loc_t loc = fb_locate(r, &blk, &f);

    if (loc == FB_LOC_GAP) {
        return 0U;
    }
    if (loc == FB_LOC_TIMER) {
        const timer_cfg_t *t = &s_timer[blk];
        switch (f) {
            case FB_F_STATUS:    return s_timer_status[blk];
            case FB_F_MODE:      return t->mode;
            case FB_F_PRESET_HI: return (uint16_t)(t->pt_ms >> 16);
            case FB_F_PRESET_LO: return (uint16_t)(t->pt_ms & 0xFFFFU);
            case FB_F_VALUE_HI:  return (uint16_t)(s_timer_et[blk] >> 16);
            case FB_F_VALUE_LO:  return (uint16_t)(s_timer_et[blk] & 0xFFFFU);
            case FB_F_RULE_REF:  return t->rule_ref;
            default:             return 0U;   /* reserved */
        }
    }

    uint16_t i = blk;
    const counter_cfg_t *c = &s_counter[i];
    int32_t cv = 0;
    bool    cv_known = false;
    /* CV and Q come from the Host-chosen CV tag. Without one the firmware
     * cannot know where the count lives, so CV reads 0 and Q reads 0 (a CTD
     * with an unknown CV must not report "done"). */
    if (c->mode != PLC_FB_MODE_NONE && c->cv_tag != PLC_FB_CV_TAG_NONE &&
        cv_tag_allowed(c->cv_tag)) {
        cv = tag_read(c->cv_tag);
        cv_known = true;
    }

    switch (f) {
        case FB_F_STATUS:    return (cv_known && counter_q(c, cv)) ? PLC_FB_CNT_STATUS_Q : 0U;
        case FB_F_MODE:      return c->mode;
        case FB_F_PRESET_HI: return (uint16_t)((uint32_t)c->preset >> 16);
        case FB_F_PRESET_LO: return (uint16_t)((uint32_t)c->preset & 0xFFFFU);
        case FB_F_VALUE_HI:  return (uint16_t)((uint32_t)cv >> 16);
        case FB_F_VALUE_LO:  return (uint16_t)((uint32_t)cv & 0xFFFFU);
        case FB_F_CV_TAG:    return c->cv_tag;
        default:             return 0U;
    }
}

void plc_fb_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out)
{
    for (uint16_t k = 0U; k < quantity; k++) {
        uint16_t r = (uint16_t)(offset + k);
        registers_out[k] = (r < PLC_FB_REG_COUNT) ? read_reg(r) : 0U;
    }
}

/*
 * Validate the blocks selected by `mask` (see MASK_*). Blocks outside the
 * mask are not looked at -- in particular they take no part in the
 * duplicate-CV-tag check.
 */
static bool config_valid(const timer_cfg_t *t, const counter_cfg_t *c, uint16_t mask)
{
    for (uint16_t i = 0U; i < PLC_FB_TIMERS; i++) {
        if ((mask & MASK_TIMER(i)) == 0U) {
            continue;
        }
        if (t[i].mode > PLC_FB_TIMER_TP) {
            return false;
        }
        /* Not checked against g_rule_count: the rules are committed after
         * the FB config is written (see plc_fb.h). */
        if (t[i].rule_ref > MAX_RULES) {
            return false;
        }
    }

    for (uint16_t i = 0U; i < PLC_FB_COUNTERS; i++) {
        if ((mask & MASK_COUNTER(i)) == 0U) {
            continue;
        }
        if (c[i].mode > PLC_FB_COUNTER_CTD) {
            return false;
        }
        if (c[i].cv_tag != PLC_FB_CV_TAG_NONE) {
            if (!cv_tag_allowed(c[i].cv_tag)) {
                return false;
            }
            for (uint16_t j = 0U; j < i; j++) {
                if ((mask & MASK_COUNTER(j)) != 0U && c[j].cv_tag == c[i].cv_tag) {
                    return false;   /* one tag cannot hold the count of two counters */
                }
            }
        }
    }
    return true;
}

plc_fb_write_result_t plc_fb_write(uint16_t offset, uint16_t quantity,
                                   const uint16_t *registers)
{
    if (offset >= PLC_FB_REG_COUNT || quantity > (uint16_t)(PLC_FB_REG_COUNT - offset)) {
        return PLC_FB_WRITE_BAD_ADDRESS;
    }

    /* Work on copies of the draft so a bad value anywhere leaves it untouched. */
    timer_cfg_t   t[PLC_FB_TIMERS];
    counter_cfg_t c[PLC_FB_COUNTERS];
    uint16_t      mask = s_draft_mask;
    memcpy(t, s_timer_draft, sizeof(t));
    memcpy(c, s_counter_draft, sizeof(c));

    for (uint16_t k = 0U; k < quantity; k++) {
        uint16_t r   = (uint16_t)(offset + k);
        uint16_t v   = registers[k];
        uint16_t blk;
        uint16_t f;
        fb_loc_t loc = fb_locate(r, &blk, &f);

        if (loc == FB_LOC_GAP) {
            return PLC_FB_WRITE_BAD_ADDRESS;   /* nothing lives here: the draft stays untouched */
        }
        if (loc == FB_LOC_TIMER) {
            if ((mask & MASK_TIMER(blk)) == 0U) {
                t[blk] = s_timer[blk];          /* first touch: start from running config */
                mask  |= MASK_TIMER(blk);
            }
            timer_cfg_t *tc = &t[blk];
            switch (f) {
                case FB_F_MODE:      tc->mode = v; break;
                case FB_F_PRESET_HI: tc->pt_ms = (tc->pt_ms & 0x0000FFFFUL) | ((uint32_t)v << 16); break;
                case FB_F_PRESET_LO: tc->pt_ms = (tc->pt_ms & 0xFFFF0000UL) | v; break;
                case FB_F_RULE_REF:  tc->rule_ref = v; break;
                default:             break;   /* firmware-owned: ignore (block still counts as written) */
            }
        } else {
            uint16_t i = blk;
            if ((mask & MASK_COUNTER(i)) == 0U) {
                c[i]  = s_counter[i];
                mask |= MASK_COUNTER(i);
            }
            counter_cfg_t *cc = &c[i];
            switch (f) {
                case FB_F_MODE:      cc->mode = v; break;
                case FB_F_PRESET_HI: cc->preset = (int32_t)(((uint32_t)cc->preset & 0x0000FFFFUL) | ((uint32_t)v << 16)); break;
                case FB_F_PRESET_LO: cc->preset = (int32_t)(((uint32_t)cc->preset & 0xFFFF0000UL) | v); break;
                case FB_F_CV_TAG:    cc->cv_tag = v; break;
                default:             break;   /* firmware-owned: ignore (block still counts as written) */
            }
        }
    }

    if (!config_valid(t, c, mask)) {
        return PLC_FB_WRITE_BAD_VALUE;
    }

    memcpy(s_timer_draft, t, sizeof(t));
    memcpy(s_counter_draft, c, sizeof(c));
    s_draft_mask = mask;
    return PLC_FB_WRITE_OK;
}

void plc_fb_discard_draft(void)
{
    memset(s_timer_draft, 0, sizeof(s_timer_draft));
    counters_set_disabled(s_counter_draft);
    s_draft_mask = 0U;
}

void plc_fb_commit_draft(void)
{
    for (uint16_t i = 0U; i < PLC_FB_TIMERS; i++) {
        if ((s_draft_mask & MASK_TIMER(i)) != 0U) {
            s_timer[i] = s_timer_draft[i];
        } else {
            memset(&s_timer[i], 0, sizeof(s_timer[i]));
        }
    }
    for (uint16_t i = 0U; i < PLC_FB_COUNTERS; i++) {
        if ((s_draft_mask & MASK_COUNTER(i)) != 0U) {
            s_counter[i] = s_counter_draft[i];
        } else {
            s_counter[i].mode       = PLC_FB_MODE_NONE;
            s_counter[i].preset     = 0;
            s_counter[i].cv_tag = PLC_FB_CV_TAG_NONE;
        }
    }
    timer_telemetry_clear();   /* config changed: the next plc_fb_scan() recomputes */
    plc_fb_discard_draft();
}

void plc_fb_clear_all(void)
{
    running_set_disabled();
    plc_fb_discard_draft();
}

/* ---- Flash image (big-endian) ------------------------------------------ */

static void put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}
static uint16_t get_u16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t get_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

#define IMG_TIMER_SIZE     8U   /* mode u16, pt_ms u32, rule_ref u16 */
#define IMG_TIMER_SIZE_V1  6U   /* mode u16, pt_ms u32 (before Step 8d) */
#define IMG_COUNTER_SIZE   8U

_Static_assert(PLC_FB_TIMERS * IMG_TIMER_SIZE + PLC_FB_COUNTERS * IMG_COUNTER_SIZE == PLC_FB_FLASH_SIZE,
               "PLC_FB_FLASH_SIZE out of sync with the image layout");
_Static_assert(PLC_FB_TIMERS * IMG_TIMER_SIZE_V1 + PLC_FB_COUNTERS * IMG_COUNTER_SIZE == PLC_FB_FLASH_SIZE_V1,
               "PLC_FB_FLASH_SIZE_V1 out of sync with the legacy image layout");

void plc_fb_export(uint8_t out[PLC_FB_FLASH_SIZE])
{
    uint8_t *p = out;
    for (uint16_t i = 0U; i < PLC_FB_TIMERS; i++) {
        put_u16(p, s_timer[i].mode);
        put_u32(p + 2U, s_timer[i].pt_ms);
        put_u16(p + 6U, s_timer[i].rule_ref);
        p += IMG_TIMER_SIZE;
    }
    for (uint16_t i = 0U; i < PLC_FB_COUNTERS; i++) {
        put_u16(p, s_counter[i].mode);
        put_u32(p + 2U, (uint32_t)s_counter[i].preset);
        put_u16(p + 6U, s_counter[i].cv_tag);
        p += IMG_COUNTER_SIZE;
    }
}

/* Shared by plc_fb_import() (128-byte image) and plc_fb_import_v1() (legacy
 * 112-byte image, no Timer rule_ref). */
static bool import_image(const uint8_t *in, uint32_t timer_entry_size)
{
    timer_cfg_t   t[PLC_FB_TIMERS];
    counter_cfg_t c[PLC_FB_COUNTERS];
    const uint8_t *p = in;

    for (uint16_t i = 0U; i < PLC_FB_TIMERS; i++) {
        t[i].mode     = get_u16(p);
        t[i].pt_ms    = get_u32(p + 2U);
        t[i].rule_ref = (timer_entry_size >= IMG_TIMER_SIZE) ? get_u16(p + 6U)
                                                             : (uint16_t)PLC_FB_RULE_REF_NONE;
        p += timer_entry_size;
    }
    for (uint16_t i = 0U; i < PLC_FB_COUNTERS; i++) {
        c[i].mode   = get_u16(p);
        c[i].preset = (int32_t)get_u32(p + 2U);
        c[i].cv_tag = get_u16(p + 6U);
        p += IMG_COUNTER_SIZE;
    }

    plc_fb_discard_draft();
    if (!config_valid(t, c, MASK_ALL)) {
        return false;
    }
    memcpy(s_timer, t, sizeof(t));
    memcpy(s_counter, c, sizeof(c));
    timer_telemetry_clear();
    return true;
}

bool plc_fb_import(const uint8_t in[PLC_FB_FLASH_SIZE])       { return import_image(in, IMG_TIMER_SIZE); }
bool plc_fb_import_v1(const uint8_t in[PLC_FB_FLASH_SIZE_V1]) { return import_image(in, IMG_TIMER_SIZE_V1); }

/* ---- Timer telemetry (Step 8d) ------------------------------------------ */

void plc_fb_scan(uint32_t now_ms)
{
    uint16_t rule_count = g_rule_count.rule_count;
    if (rule_count > MAX_RULES) {
        rule_count = MAX_RULES;
    }

    for (uint16_t i = 0U; i < PLC_FB_TIMERS; i++) {
        const timer_cfg_t *t = &s_timer[i];
        uint16_t status = 0U;
        uint32_t et     = 0U;

        /* Unused, unbound, or bound to a rule that is not in the running
         * table: nothing to report. */
        if (t->mode != PLC_FB_MODE_NONE && t->rule_ref != PLC_FB_RULE_REF_NONE &&
            t->rule_ref <= rule_count) {
            uint16_t                idx  = (uint16_t)(t->rule_ref - 1U);
            const SPLC_RuleRecord  *rule = &g_rule_table[idx];
            const SPLC_RuleRuntime *rt   = &g_rule_runtime[idx];

            /* All three timing rules SET the Q tag: it is their action_tag. */
            bool q        = tag_read(rule->action_tag) != 0;
            bool dwelling = (rt->state == RULE_STATE_DWELLING) &&
                            (rt->dwell_start_tick != DWELL_NOT_STARTED);
            bool running;
            bool in_active;

            switch (t->mode) {
                case PLC_FB_TIMER_TON:
                    running   = dwelling;
                    in_active = dwelling || q;
                    break;
                case PLC_FB_TIMER_TOF:
                    /* The rule dwells from IN's falling edge even when Q is
                     * already 0 (the guard is checked after the dwell); only
                     * Q = 1 means a real off-delay is running. */
                    running   = dwelling && q;
                    in_active = q && !running;
                    break;
                default: /* PLC_FB_TIMER_TP */
                    running   = dwelling;
                    in_active = false;   /* not derivable once the pulse started */
                    break;
            }

            if (running) {
                et = (uint32_t)(now_ms - rt->dwell_start_tick);
                if (et > t->pt_ms) { et = t->pt_ms; }
            } else if (t->mode == PLC_FB_TIMER_TON && q) {
                et = t->pt_ms;   /* on-delay done */
            }

            if (in_active) { status |= PLC_FB_TMR_STATUS_IN; }
            if (q)         { status |= PLC_FB_TMR_STATUS_Q; }
            if (running)   { status |= PLC_FB_TMR_STATUS_RUNNING; }
        }

        s_timer_status[i] = status;
        s_timer_et[i]     = et;
    }
}