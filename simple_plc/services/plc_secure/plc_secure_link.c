#include "plc_secure_link.h"
#include <stdatomic.h>
#include <string.h>
#include "plc_secure_frame.h"
#include "plc_secure_util.h"

#define BUF  PLC_SECURE_LINK_BUF_SIZE

/* classify() results */
enum { ST_NEED = 0, ST_COMPLETE, ST_UNKNOWN, ST_BAD };

/* Handshake queue states */
enum { JOB_IDLE = 0, JOB_REQ, JOB_BUSY, JOB_DONE };

typedef struct {
    _Atomic uint8_t        state;   /* the only field shared between the two tasks (with the data it guards) */
    plc_secure_link_t     *owner;   /* link that gets the answer */
    uint8_t                unit;
    uint16_t               tid;
    plc_secure_hs_result_t result;
    size_t                 req_len;
    uint8_t                req[PLC_SECURE_HS_REQ_SIZE + 1U];   /* one extra byte: a too long request stays too long */
    uint8_t                resp[PLC_SECURE_HS_RESP_SIZE];
    plc_secure_keys_t      keys;
} hs_job_t;

static plc_secure_link_config_t s_cfg;
static bool                     s_ready;
static plc_secure_session_t     s_sess;    /* engine task only */
static plc_secure_guard_t       s_guard;   /* handshake task only */
static plc_secure_link_stats_t  s_stats;
static hs_job_t                 s_job;
static uint8_t                  s_tx[BUF]; /* engine task only: one frame being built */

/* ---- small helpers ---------------------------------------------------- */

static uint16_t crc16(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xFFFFU;
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++) {
            crc = (crc & 1U) ? (uint16_t)((crc >> 1) ^ 0xA001U) : (uint16_t)(crc >> 1);
        }
    }
    return crc;
}

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }

static size_t hdr_len(const plc_secure_link_t *l)   /* bytes before the SecurePayload */
{
    return (l->framing == PLC_SECURE_FRAMING_RTU) ? 3U : 9U;
}

static void drop(void) { s_stats.dropped++; }

/* The payload is already at s_tx + hdr_len(l). Adds the Modbus wrapper and writes the frame. */
static void send_frame(plc_secure_link_t *l, uint8_t unit, uint16_t tid, uint8_t sub, size_t plen)
{
    size_t total;

    if (l->framing == PLC_SECURE_FRAMING_RTU) {
        s_tx[0] = unit;
        s_tx[1] = SPLC_MODBUS_FC_SECURE;
        s_tx[2] = sub;
        const uint16_t c = crc16(s_tx, 3U + plen);
        s_tx[3U + plen] = (uint8_t)(c & 0xFFU);
        s_tx[4U + plen] = (uint8_t)(c >> 8);
        total = plen + 5U;
    } else {
        s_tx[0] = (uint8_t)(tid >> 8);
        s_tx[1] = (uint8_t)tid;
        s_tx[2] = 0U;
        s_tx[3] = 0U;
        s_tx[4] = (uint8_t)((3U + plen) >> 8);
        s_tx[5] = (uint8_t)(3U + plen);
        s_tx[6] = unit;
        s_tx[7] = SPLC_MODBUS_FC_SECURE;
        s_tx[8] = sub;
        total = plen + 9U;
    }
    if (l->io.write(s_tx, (uint16_t)total, PLC_SECURE_LINK_WRITE_TIMEOUT_MS, l->io.ctx) != (int32_t)total) {
        s_stats.reply_lost++;
    }
}

/* ---- frames for the library -------------------------------------------- */

static void lib_ready(plc_secure_link_t *l, size_t len, uint8_t secure)
{
    l->lib_len       = (uint16_t)len;
    l->lib_pos       = 0U;
    l->reply_secure  = secure;
    l->rep_len       = 0U;
    l->rep_over      = 0U;
}

/* ---- handshake queue (engine side) ------------------------------------- */

static void pump_hs(plc_secure_link_t *l)
{
    if (atomic_load_explicit(&s_job.state, memory_order_acquire) != JOB_DONE || s_job.owner != l) {
        return;
    }
    if (s_job.result == PLC_SECURE_HS_OK) {
        plc_secure_session_start(&s_sess, &s_job.keys);   /* the old session ends here */
        memcpy(s_tx + hdr_len(l), s_job.resp, PLC_SECURE_HS_RESP_SIZE);
        send_frame(l, s_job.unit, s_job.tid, SPLC_SUBFC_HANDSHAKE_RSP, PLC_SECURE_HS_RESP_SIZE);
        s_stats.handshakes_ok++;
    } else {
        drop();   /* bad request, lockout or crypto failure: send nothing */
    }
    plc_secure_wipe(&s_job.keys, sizeof s_job.keys);
    plc_secure_wipe(s_job.resp, sizeof s_job.resp);
    s_job.owner = NULL;
    atomic_store_explicit(&s_job.state, JOB_IDLE, memory_order_release);
}

/* ---- reply of the library, to the App ---------------------------------- */

static void finish_reply(plc_secure_link_t *l)
{
    if (!l->reply_secure || l->rep_len == 0U) {
        return;   /* nothing written yet: the library may still be working on this request */
    }
    const size_t   hdr = hdr_len(l);
    uint8_t       *pt  = s_tx + hdr + PLC_SECURE_HEADER_SIZE;
    size_t         n   = 0U;
    bool           ok  = (l->rep_over == 0U);
    bool           too_big = !ok;

    if (ok && l->framing == PLC_SECURE_FRAMING_RTU) {
        n = l->rep_len;
        ok = (n <= SPLC_MAX_PAYLOAD_SIZE);
        too_big = !ok;
        if (ok) memcpy(pt, l->rep, n);
    } else if (ok) {   /* TCP: MBAP -> RTU with CRC */
        ok = (l->rep_len >= 8U) && (l->rep_len == 6U + be16(l->rep + 4));
        if (ok) {
            n = (size_t)l->rep_len - 6U + 2U;
            ok = (n <= SPLC_MAX_PAYLOAD_SIZE);
            too_big = !ok;
        }
        if (ok) {
            memcpy(pt, l->rep + 6, n - 2U);
            const uint16_t c = crc16(pt, n - 2U);
            pt[n - 2U] = (uint8_t)(c & 0xFFU);
            pt[n - 1U] = (uint8_t)(c >> 8);
        }
    }
    /* A reply that does not fit the secure frame becomes exception 0x03: silence looks like a lost link. */
    const size_t at = (l->framing == PLC_SECURE_FRAMING_RTU) ? 0U : 6U;   /* unit, then function code */
    if (too_big && l->rep_len >= at + 2U) {
        pt[0] = l->rep[at];
        pt[1] = (uint8_t)(l->rep[at + 1U] | 0x80U);
        pt[2] = 0x03U;
        const uint16_t c = crc16(pt, 3U);
        pt[3] = (uint8_t)(c & 0xFFU);
        pt[4] = (uint8_t)(c >> 8);
        n  = 5U;
        ok = true;
    }
    const uint8_t  unit = (l->framing == PLC_SECURE_FRAMING_RTU) ? l->unit_id : l->req_unit;
    l->reply_secure = 0U;
    l->rep_len      = 0U;
    l->rep_over     = 0U;

    const size_t fl = ok ? plc_secure_frame_seal(&s_sess, s_tx + hdr, BUF - hdr, n) : 0U;
    if (fl == 0U) {
        s_stats.reply_lost++;
        return;
    }
    send_frame(l, unit, l->req_tid, SPLC_SUBFC_SECURE_DATA, fl);
}

/* ---- one whole frame in l->rx ------------------------------------------ */

static void dispatch(plc_secure_link_t *l)
{
    uint8_t *f = l->rx;
    const size_t n = l->rx_len;
    const bool   rtu = (l->framing == PLC_SECURE_FRAMING_RTU);
    const uint8_t fc = rtu ? f[1] : f[7];

    if (fc != SPLC_MODBUS_FC_SECURE) {
        if (s_cfg.policy != PLC_SECURE_POLICY_OPEN) {
            drop();                                  /* STRICT or REFUSE: silent */
            return;
        }
        memcpy(l->lib, f, n);
        lib_ready(l, n, 0U);
        s_stats.plain_frames++;
        return;
    }

    if (s_cfg.policy == PLC_SECURE_POLICY_REFUSE || s_cfg.hs == NULL) {
        drop();
        return;
    }

    uint8_t  unit;
    uint16_t tid = 0U;
    uint8_t *payload;
    size_t   plen;
    uint8_t  sub;

    if (rtu) {
        if (crc16(f, n - 2U) != le16(f + n - 2U)) {
            drop();
            l->skip = 1U;                            /* wrong CRC: the frame boundary is not to be trusted */
            l->rx_last_ms = s_cfg.now_ms();
            return;
        }
        if (f[0] != l->unit_id) {
            drop();                                  /* a good frame for another device on the bus */
            return;
        }
        unit = f[0]; sub = f[2]; payload = f + 3; plen = n - 5U;
    } else {
        if (n < 9U) {
            drop();
            return;
        }
        unit = f[6]; tid = be16(f); sub = f[8]; payload = f + 9; plen = n - 9U;
    }

    switch (sub) {
    case SPLC_SUBFC_GET_CERT:
        /* ICD 4.1: the App sends {version, 0x00} (2 B); section 6 shows 0 B. Both are answered, the content is ignored. */
        if ((plen != 0U && plen != 2U) || s_cfg.device_cert == NULL) {
            drop();
            return;
        }
        memcpy(s_tx + hdr_len(l), s_cfg.device_cert, sizeof(SPLC_DeviceCert_t));
        send_frame(l, unit, tid, SPLC_SUBFC_GET_CERT, sizeof(SPLC_DeviceCert_t));
        return;

    case SPLC_SUBFC_HANDSHAKE_REQ:
        if (atomic_load_explicit(&s_job.state, memory_order_acquire) != JOB_IDLE) {
            drop();                                  /* one handshake is already queued */
            return;
        }
        /* A wrong length goes to plc_secure_handshake() too: it counts as a failed attempt there. */
        s_job.req_len = (plen > PLC_SECURE_HS_REQ_SIZE) ? PLC_SECURE_HS_REQ_SIZE + 1U : plen;
        memcpy(s_job.req, payload, s_job.req_len);
        s_job.owner = l;
        s_job.unit  = unit;
        s_job.tid   = tid;
        atomic_store_explicit(&s_job.state, JOB_REQ, memory_order_release);
        return;

    case SPLC_SUBFC_SECURE_DATA: {
        const size_t pl = plc_secure_frame_open(&s_sess, payload, plen);
        if (pl == 0U) {
            drop();                                  /* no session, replay, bad tag, bad length */
            return;
        }
        const uint8_t *inner = payload + PLC_SECURE_HEADER_SIZE;   /* RTU frame with CRC */
        if (rtu) {
            memcpy(l->lib, inner, pl);
            lib_ready(l, pl, 1U);
        } else {
            if (pl < 4U || crc16(inner, pl - 2U) != le16(inner + pl - 2U)) {
                drop();
                return;
            }
            const size_t body = pl - 2U;             /* unit + PDU */
            l->inner_tid++;
            l->lib[0] = (uint8_t)(l->inner_tid >> 8);
            l->lib[1] = (uint8_t)l->inner_tid;
            l->lib[2] = 0U;
            l->lib[3] = 0U;
            l->lib[4] = (uint8_t)(body >> 8);
            l->lib[5] = (uint8_t)body;
            memcpy(l->lib + 6, inner, body);
            lib_ready(l, 6U + body, 1U);
        }
        l->req_tid  = tid;
        l->req_unit = unit;
        s_stats.secure_frames++;
        return;
    }

    default:
        drop();                                      /* 0x02 (MCU to App only) and unknown SubFC */
        return;
    }
}

/* ---- frame rebuilding ---------------------------------------------------- */

/* ST_NEED: *target is the number of bytes to hold before the next decision.
 * ST_COMPLETE: l->rx is one whole frame. ST_UNKNOWN: length not known, a silent gap ends it. */
static int classify(const plc_secure_link_t *l, uint16_t *target)
{
    const uint8_t *r = l->rx;
    const uint16_t have = l->rx_len;
    size_t total;

    if (l->framing == PLC_SECURE_FRAMING_TCP) {
        if (have < 6U) { *target = 6U; return ST_NEED; }
        if ((r[2] | r[3]) != 0U) return ST_BAD;
        const uint16_t len = be16(r + 4);
        if (len < 2U || len > BUF - 6U) return ST_BAD;
        total = 6U + len;
    } else {
        if (have < 2U) { *target = 2U; return ST_NEED; }
        const uint8_t fc = r[1];
        if (fc == SPLC_MODBUS_FC_SECURE) {
            if (have < 3U) { *target = 3U; return ST_NEED; }
            switch (r[2]) {
            case SPLC_SUBFC_GET_CERT:
                /* 5 B (no payload) or 7 B (2 B payload): a valid CRC after 5 bytes means the frame ends there. */
                if (have < 5U) { *target = 5U; return ST_NEED; }
                total = (le16(r + 3) == crc16(r, 3U)) ? 5U : 7U;
                break;
            case SPLC_SUBFC_HANDSHAKE_REQ: total = 3U + PLC_SECURE_HS_REQ_SIZE + 2U; break;
            case SPLC_SUBFC_SECURE_DATA: {
                if (have < 7U) { *target = 7U; return ST_NEED; }
                const uint16_t len = le16(r + 5);   /* payload_len of the SecureFrame header */
                if (len < 1U || len > SPLC_MAX_PAYLOAD_SIZE) return ST_BAD;
                total = 3U + PLC_SECURE_OVERHEAD + len + 2U;
                break;
            }
            default: return ST_BAD;
            }
        } else if (fc >= 1U && fc <= 6U) {
            total = 8U;
        } else if (fc == 15U || fc == 16U) {
            if (have < 7U) { *target = 7U; return ST_NEED; }
            total = 9U + r[6];
            if (total > BUF) return ST_BAD;
        } else {
            return ST_UNKNOWN;
        }
    }
    if (have >= total) return ST_COMPLETE;
    *target = (uint16_t)total;
    return ST_NEED;
}

static void rx_step(plc_secure_link_t *l)
{
    const uint32_t now = s_cfg.now_ms();

    for (unsigned it = 0U; it < 8U && l->lib_len == 0U; it++) {
        if (l->skip) {                                /* eat garbage until the line has been silent */
            if ((uint32_t)(now - l->rx_last_ms) >= PLC_SECURE_LINK_GAP_MS) {
                l->skip = 0U;                         /* silent since the last garbage byte: new frame */
            } else {
                if (l->io.read(l->rx, BUF, 0, l->io.ctx) > 0) {
                    l->rx_last_ms = now;
                    continue;
                }
                return;
            }
        }

        uint16_t target = 0U;
        const int st = classify(l, &target);

        if (st == ST_BAD) {
            drop();
            l->rx_len = 0U;
            l->skip = 1U;
            l->rx_last_ms = now;
            continue;
        }
        if (st == ST_COMPLETE || (st == ST_UNKNOWN && l->rx_len >= BUF)) {
            dispatch(l);
            l->rx_len = 0U;
            continue;
        }

        if (l->rx_len > 0U) {                         /* silent since the last byte: has the frame ended or died? */
            const uint32_t idle = (uint32_t)(now - l->rx_last_ms);
            if (st == ST_UNKNOWN && idle >= PLC_SECURE_LINK_GAP_MS) {
                dispatch(l);                          /* bytes waiting now belong to the NEXT frame */
                l->rx_len = 0U;
                continue;
            }
            if (st == ST_NEED && idle >= PLC_SECURE_LINK_STALL_MS) {
                drop();
                l->rx_len = 0U;                       /* the silence itself is the gap: no skip */
                continue;
            }
        }

        const uint16_t want = (st == ST_NEED) ? (uint16_t)(target - l->rx_len)
                                               : (uint16_t)(BUF - l->rx_len);
        const int32_t n = l->io.read(l->rx + l->rx_len, want, 0, l->io.ctx);
        if (n > 0) {
            l->rx_len = (uint16_t)(l->rx_len + (uint16_t)n);
            l->rx_last_ms = now;
            continue;
        }
        return;
    }
}

/* ---- public API ---------------------------------------------------------- */

bool plc_secure_link_init(const plc_secure_link_config_t *cfg)
{
    s_ready = false;
    if (cfg == NULL || cfg->now_ms == NULL) {
        return false;
    }
    s_cfg = *cfg;
    plc_secure_session_end(&s_sess);
    memset(&s_guard, 0, sizeof s_guard);
    memset(&s_stats, 0, sizeof s_stats);
    plc_secure_wipe(&s_job.keys, sizeof s_job.keys);
    s_job.owner = NULL;
    atomic_store_explicit(&s_job.state, JOB_IDLE, memory_order_release);
    s_ready = true;
    return true;
}

bool plc_secure_link_attach(plc_secure_link_t *link, const plc_secure_io_t *inner,
                            plc_secure_framing_t framing, uint8_t unit_id, plc_secure_io_t *outer)
{
    if (link == NULL || inner == NULL || inner->read == NULL || inner->write == NULL ||
        outer == NULL || (framing != PLC_SECURE_FRAMING_RTU && framing != PLC_SECURE_FRAMING_TCP)) {
        return false;
    }
    memset(link, 0, sizeof *link);
    link->io      = *inner;
    link->framing = framing;
    link->unit_id = unit_id;
    outer->ctx     = link;
    outer->read    = plc_secure_link_read;
    outer->write   = plc_secure_link_write;
    outer->process = plc_secure_link_process;
    return true;
}

int32_t plc_secure_link_read(uint8_t *buf, uint16_t count, int32_t timeout_ms, void *ctx)
{
    plc_secure_link_t *l = (plc_secure_link_t *)ctx;
    (void)timeout_ms;   /* whole frames are handed over at once: the library never has to wait for a part */

    if (l == NULL || buf == NULL || !s_ready) {
        return -1;
    }
    finish_reply(l);   /* the reply of the previous request is complete once the library asks again */
    pump_hs(l);
    if (l->lib_pos >= l->lib_len) {
        rx_step(l);
    }
    uint16_t n = (uint16_t)(l->lib_len - l->lib_pos);
    if (n > count) n = count;
    memcpy(buf, l->lib + l->lib_pos, n);
    l->lib_pos = (uint16_t)(l->lib_pos + n);
    if (l->lib_pos >= l->lib_len) {
        l->lib_pos = 0U;
        l->lib_len = 0U;
    }
    return (int32_t)n;
}

int32_t plc_secure_link_write(const uint8_t *buf, uint16_t count, int32_t timeout_ms, void *ctx)
{
    plc_secure_link_t *l = (plc_secure_link_t *)ctx;

    if (l == NULL || buf == NULL || !s_ready) {
        return -1;
    }
    if (!l->reply_secure) {
        return l->io.write(buf, count, timeout_ms, l->io.ctx);   /* answer to a plain request */
    }
    if ((uint32_t)l->rep_len + count > BUF) {
        l->rep_over = 1U;                             /* too long to encrypt: finish_reply() sends an exception */
        memcpy(l->rep + l->rep_len, buf, BUF - l->rep_len);   /* keeps unit and function code */
        l->rep_len = BUF;
        return (int32_t)count;
    }
    memcpy(l->rep + l->rep_len, buf, count);
    l->rep_len = (uint16_t)(l->rep_len + count);
    return (int32_t)count;
}

void plc_secure_link_process(void *ctx)
{
    plc_secure_link_t *l = (plc_secure_link_t *)ctx;

    if (l == NULL || !s_ready) {
        return;
    }
    finish_reply(l);
    pump_hs(l);
    if (l->io.process != NULL) {
        l->io.process(l->io.ctx);
    }
}

bool plc_secure_link_hs_service(uint32_t now_ms)
{
    uint8_t expected = JOB_REQ;

    if (!s_ready || !atomic_compare_exchange_strong(&s_job.state, &expected, JOB_BUSY)) {
        return false;
    }
    s_job.result = plc_secure_handshake(s_cfg.hs, &s_guard, now_ms, s_job.req, s_job.req_len,
                                        s_job.resp, &s_job.keys);
    atomic_store_explicit(&s_job.state, JOB_DONE, memory_order_release);
    return true;
}

bool plc_secure_link_session_active(void)
{
    return s_sess.active != 0U;
}

void plc_secure_link_session_end(void)
{
    plc_secure_session_end(&s_sess);
}

void plc_secure_link_get_stats(plc_secure_link_stats_t *out)
{
    if (out != NULL) {
        *out = s_stats;
    }
}