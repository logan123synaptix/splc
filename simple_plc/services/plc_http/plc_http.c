/* plc_http.c - HTTP_CLIENT slots, docs/firmware/SPLC_LAYOUT_HTTP.md sections 5..7 (phase 1: http only). */

#include "splc_opt.h"

#if SPLC_MQTT_ENABLE

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "board_tag_define.h"
#include "plc_http.h"
#include "plc_mqtt.h"
#include "plc_rtc.h"
#include "plc_tag.h"
#if SPLC_REAL_ENABLE
#include "plc_tagtype.h"
#endif
#include "splc_http_wire.h"
#include "splc_mqtt_fmt.h"
#include "splc_mqtt_wire.h"

enum { STR_BYTES = SPLC_HTTP_STR_REGS * 2, KEY_BYTES = SPLC_HTTP_FIELD_KEY_REGS * 2 };

static char reg_char(const uint16_t *r, unsigned i)
{
    return (char)((i % 2U) == 0U ? (r[i / 2U] >> 8) : (r[i / 2U] & 0xFFU));
}

/* false when the 128 bytes hold no NUL. */
static bool get_str(const uint16_t *r, char out[STR_BYTES])
{
    for (unsigned i = 0; i < STR_BYTES; i++) {
        out[i] = reg_char(r, i);
        if (out[i] == '\0') {
            return true;
        }
    }
    return false;
}

static bool tag_ok(uint16_t t) { return t < MAX_TAGS; }
static bool opt_tag_ok(uint16_t t) { return t == 0xFFFFU || t < MAX_TAGS; }

/* http://host[:port][/path][?query], host = domain name or IPv4. */
static bool url_ok(const char *u)
{
    if (strncmp(u, "http://", 7) != 0) {
        return false;
    }
    const char *p = u + 7;
    const char *host = p;
    while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') ||
           *p == '.' || *p == '-') {
        p++;
    }
    if (p == host) {
        return false;
    }
    if (*p == ':') {
        uint32_t port = 0U;
        const char *digits = ++p;
        while (*p >= '0' && *p <= '9' && port <= 65535U) {
            port = port * 10U + (uint32_t)(*p++ - '0');
        }
        if (p == digits || port < 1U || port > 65535U) {
            return false;
        }
    }
    if (*p != '\0' && *p != '/' && *p != '?') {
        return false;
    }
    for (; *p != '\0'; p++) {
        if (*p < 0x21 || *p > 0x7E) {
            return false;
        }
    }
    return true;
}

/* Lines split by LF or CRLF; every non-empty line is "Name: Value". */
static bool headers_ok(const char *h)
{
    bool colon = false, name = false, text = false;
    for (;; h++) {
        const char c = *h;
        if (c == '\n' || c == '\0') {
            if (text && !(colon && name)) {
                return false;
            }
            if (c == '\0') {
                return true;
            }
            colon = name = text = false;
        } else if (c == '\r') {
            if (h[1] != '\n') {
                return false;
            }
        } else if ((unsigned char)c < 0x20U || c == 0x7F) {
            return false;
        } else {
            if (c == ':' && !colon) {
                colon = true;
            } else if (c != ' ' && !colon) {
                name = true;
            }
            if (c != ' ') {
                text = true;
            }
        }
    }
}

/* Key: 1..16 printable ASCII characters, no quote or backslash (it goes into the JSON as is). */
static bool key_ok(const uint16_t *r)
{
    unsigned i = 0;
    for (; i < KEY_BYTES; i++) {
        const char c = reg_char(r, i);
        if (c == '\0') {
            break;
        }
        if (c < 0x20 || c > 0x7E || c == '"' || c == '\\') {
            return false;
        }
    }
    return i > 0U;
}

uint8_t plc_http_slot_check(const uint16_t *regs)
{
    const splc_http_slot_t *s = (const splc_http_slot_t *)regs;    /* all uint16_t: same layout */
    const uint16_t ctrl    = s->control;
    const unsigned method  = splc_http_method(ctrl);
    const unsigned payload = splc_http_payload(ctrl);

    if ((ctrl & (SPLC_HTTP_CTRL_RESERVED_MASK | SPLC_HTTP_CTRL_MTLS | SPLC_HTTP_CTRL_CA_SOURCE)) != 0U ||
        (method != SPLC_HTTP_METHOD_POST && method != SPLC_HTTP_METHOD_PUT) || payload > SPLC_HTTP_PAYLOAD_RAW) {
        return SPLC_MQTT_COMMIT_ERR_INVALID_FIELD;
    }
    for (unsigned i = 0; i < sizeof(s->unused) / sizeof(s->unused[0]); i++) {
        if (s->unused[i] != 0U && s->unused[i] != 0xFFFFU) {
            return SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO;
        }
    }
    for (unsigned i = 0; i < sizeof(s->reserved) / sizeof(s->reserved[0]); i++) {
        if (s->reserved[i] != 0U) {
            return SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO;
        }
    }
    if (s->timeout_sec < 1U || s->timeout_sec > 30U ||
        ((ctrl & SPLC_HTTP_CTRL_CYCLIC) != 0U && s->interval_sec == 0U) ||
        !opt_tag_ok(s->trig_tag) || !opt_tag_ok(s->busy_tag) || !opt_tag_ok(s->status_tag) ||
        !opt_tag_ok(s->done_tag) || !opt_tag_ok(s->error_tag)) {
        return SPLC_MQTT_COMMIT_ERR_INVALID_FIELD;
    }

    char str[STR_BYTES];
    if (!get_str(s->url, str) || !url_ok(str)) {
        return SPLC_MQTT_COMMIT_ERR_URL_INVALID;
    }
    if (!get_str(s->headers, str) || !headers_ok(str)) {
        return SPLC_MQTT_COMMIT_ERR_INVALID_FIELD;
    }

    if (payload == SPLC_HTTP_PAYLOAD_JSON) {
        const unsigned n = s->field_count;
        if (n < 1U || n > SPLC_HTTP_MAX_FIELDS) {
            return SPLC_MQTT_COMMIT_ERR_INVALID_FIELD;
        }
        for (unsigned i = 0; i < n; i++) {
            const splc_http_field_t *f = &s->fields[i];
            if (!key_ok(f->key)) {
                return SPLC_MQTT_COMMIT_ERR_JSON_SYNTAX;
            }
            if (!tag_ok(f->tag_index)) {
                return SPLC_MQTT_COMMIT_ERR_INVALID_FIELD;
            }
        }
        return SPLC_MQTT_COMMIT_ERR_NONE;      /* 8 fields at their widest stay below the body limit */
    }

    if (!tag_ok(s->data_tag)) {
        return SPLC_MQTT_COMMIT_ERR_INVALID_FIELD;
    }
    if (payload == SPLC_HTTP_PAYLOAD_CUSTOM) {
        if (!get_str(s->body_template, str)) {
            return SPLC_MQTT_COMMIT_ERR_TOO_LONG;
        }
        const splc_mqtt_fmt_err_t e =
            splc_mqtt_fmt_check_template(str, STR_BYTES, 1U, SPLC_HTTP_BODY_MAX + 1U);
        if (e != SPLC_MQTT_FMT_OK) {
            return (e == SPLC_MQTT_FMT_ERR_TOO_LONG) ? SPLC_MQTT_COMMIT_ERR_TOO_LONG
                                                     : SPLC_MQTT_COMMIT_ERR_JSON_SYNTAX;
        }
    }
    return SPLC_MQTT_COMMIT_ERR_NONE;
}

/* ------------------------------------------------------------------ runtime */

#define SLOTS        SPLC_MQTT_MAX_TELEMETRY_BLOCKS
#define NO_TAG       0xFFFFU
#define NO_SLOT      0xFFU
#define HEADERS_MAX  256U   /* 127 input bytes normalised (at most 5 bytes out of 3) + Content-Type */

typedef struct {
    uint32_t last_ms;       /* Cyclic: when the slot last came due */
    bool     armed;         /* Cyclic: running */
    bool     prev_trig;     /* Event: trigger level at the previous scan */
    bool     pending;       /* due, waiting for the single request to be free */
} slot_rt_t;

static slot_rt_t s_rt[SLOTS];
static unsigned  s_rr;

/* The one request in flight. Its tags are copied at send time. */
static uint8_t  s_flight = NO_SLOT;
static bool     s_stale;                /* the slot was reconfigured: ignore the result */
static bool     s_have_result;
static bool     s_transport_error;
static uint16_t s_req_id;               /* NOT cleared by plc_http_init(): old answers stay old */
static uint32_t s_sent_ms, s_limit_ms;
static uint16_t s_http_status;
static uint16_t s_busy_tag, s_status_tag, s_done_tag, s_error_tag;

static uint16_t s_pulse[2];             /* tag index + 1 of the Done / Error pulse held for one cycle */

static splc_http_request_fn s_request;  /* NOT cleared by plc_http_init() */
static void                *s_request_ctx;

static char s_url[STR_BYTES];
static char s_headers[HEADERS_MAX];
static char s_body[SPLC_HTTP_BODY_MAX + 1];

bool splc_http_register(splc_http_request_fn fn, void *ctx)
{
    if (fn == NULL) {
        return false;
    }
    s_request     = fn;
    s_request_ctx = ctx;
    return true;
}

uint32_t plc_http_capabilities(void)
{
    return (s_request != NULL) ? PLC_HTTP_CAP_HTTP_CLIENT : 0U;
}

void splc_http_complete(uint8_t slot, uint16_t req_id, uint16_t http_status, bool transport_error)
{
    if (slot == s_flight && slot != NO_SLOT && req_id == s_req_id && !s_have_result) {
        s_http_status     = http_status;
        s_transport_error = transport_error;
        s_have_result     = true;       /* the tags are written by the next scan */
    }
}

static void put_tag(uint16_t tag, int32_t v)
{
    if (tag_ok(tag)) {
        tag_write(tag, v);
    }
}

static void pulse(unsigned which, uint16_t tag)
{
    if (tag_ok(tag)) {
        tag_write(tag, 1);
        s_pulse[which] = (uint16_t)(tag + 1U);
    }
}

void plc_http_init(void)
{
    memset(s_rt, 0, sizeof(s_rt));
    memset(s_pulse, 0, sizeof(s_pulse));
    s_flight = NO_SLOT;
    s_rr = 0U;
}

void plc_http_slot_changed(unsigned slot)
{
    if (slot >= SLOTS) {
        return;
    }
    memset(&s_rt[slot], 0, sizeof(s_rt[slot]));
    if (s_flight == slot && !s_stale) {
        put_tag(s_busy_tag, 0);
        s_stale = true;                 /* still counts as in flight until the host completes it */
    }
}

/* Value of a tag as text, by its type in the Tag Catalog. false for NaN / Inf. */
static bool value_text(uint16_t tag, char *out, size_t cap)
{
    const int32_t v = tag_read(tag);
#if SPLC_REAL_ENABLE
    const plc_tagtype_t type = plc_tagtype_get(tag);
    if (type == PLC_TAGTYPE_REAL) {
        return splc_mqtt_fmt_real_is_finite((uint32_t)v) && splc_mqtt_fmt_real(out, cap, (uint32_t)v) >= 0;
    }
    if (type == PLC_TAGTYPE_BOOL) {
        return snprintf(out, cap, "%d", v != 0) > 0;
    }
#endif
    return splc_mqtt_fmt_number(out, cap, v, 0U) >= 0;
}

static int render(const splc_http_slot_t *s)
{
    const unsigned payload = splc_http_payload(s->control);
    char           num[16];

    if (payload == SPLC_HTTP_PAYLOAD_JSON) {
        size_t len = 0U;
        for (unsigned i = 0; i < s->field_count; i++) {
            char key[KEY_BYTES + 1];
            unsigned k = 0;
            for (; k < KEY_BYTES && reg_char(s->fields[i].key, k) != '\0'; k++) {
                key[k] = reg_char(s->fields[i].key, k);
            }
            key[k] = '\0';
            if (!value_text(s->fields[i].tag_index, num, sizeof(num))) {
                return -1;
            }
            len += (size_t)snprintf(&s_body[len], sizeof(s_body) - len, "%c\"%s\":%s", i == 0U ? '{' : ',', key, num);
        }
        s_body[len++] = '}';
        s_body[len] = '\0';
        return (int)len;
    }

    /* Raw and Custom: one bound tag, DataTagIndex. */
    if (!value_text(s->data_tag, num, sizeof(num))) {
        return -1;
    }
    if (payload == SPLC_HTTP_PAYLOAD_RAW) {
        return snprintf(s_body, sizeof(s_body), "%s", num);
    }

    splc_mqtt_fmt_in_t in;
    char               device[PLC_MQTT_DEVICE_NAME_MAX + 1U];
    uint32_t           epoch = 0U;
    char               tmpl[STR_BYTES];

    memset(&in, 0, sizeof(in));
    plc_mqtt_device_name(device);
    in.device = device;
    in.count  = 1U;
    in.tag[0] = s->data_tag;
    in.val[0] = tag_read(s->data_tag);
#if SPLC_REAL_ENABLE
    {
        const plc_tagtype_t type = plc_tagtype_get(s->data_tag);
        in.kind[0] = (type == PLC_TAGTYPE_REAL) ? SPLC_MQTT_FMT_KIND_REAL :
                     (type == PLC_TAGTYPE_BOOL) ? SPLC_MQTT_FMT_KIND_BOOL : SPLC_MQTT_FMT_KIND_INT;
    }
#endif
    in.ts = plc_rtc_get_epoch(&epoch) ? epoch : 0U;
    return get_str(s->body_template, tmpl) ? splc_mqtt_fmt_custom(s_body, sizeof(s_body), tmpl, STR_BYTES, &in) : -1;
}

static bool is_content_type(const char *line, size_t len)
{
    static const char name[] = "content-type";
    size_t i = 0U;
    for (; i < sizeof(name) - 1U; i++) {
        if (i >= len || (char)(line[i] | 0x20) != name[i]) {
            return false;
        }
    }
    while (i < len && line[i] == ' ') {
        i++;
    }
    return i < len && line[i] == ':';
}

/* The checked "Name: Value" lines, trimmed, CRLF terminated, plus Content-Type when the App gave none. */
static void build_headers(const splc_http_slot_t *s)
{
    char   in[STR_BYTES];
    size_t out = 0U;
    bool   has_type = false;

    if (!get_str(s->headers, in)) {
        in[0] = '\0';
    }
    for (const char *p = in; *p != '\0';) {
        const char *end = p + strcspn(p, "\r\n");
        const char *a = p, *z = end;
        while (a < z && *a == ' ') {
            a++;
        }
        while (z > a && z[-1] == ' ') {
            z--;
        }
        if (a < z) {
            const char *colon = memchr(a, ':', (size_t)(z - a));
            if (colon != NULL) {
                const char *name_end = colon, *value = colon + 1;
                while (name_end > a && name_end[-1] == ' ') {
                    name_end--;
                }
                while (value < z && *value == ' ') {
                    value++;
                }
                has_type = has_type || is_content_type(a, (size_t)(z - a));
                out += (size_t)snprintf(&s_headers[out], sizeof(s_headers) - out, "%.*s: %.*s\r\n",
                                        (int)(name_end - a), a, (int)(z - value), value);
            }
        }
        p = end + strspn(end, "\r\n");
    }
    s_headers[out] = '\0';
    if (!has_type) {
        snprintf(&s_headers[out], sizeof(s_headers) - out, "Content-Type: %s\r\n",
                 splc_http_payload(s->control) == SPLC_HTTP_PAYLOAD_RAW ? "text/plain" : "application/json");
    }
}

/* Is the slot due? Updates the trigger state. */
static void update_trigger(const splc_http_slot_t *s, slot_rt_t *rt, uint32_t now_ms)
{
    const bool has = tag_ok(s->trig_tag);
    const bool on  = has && tag_read(s->trig_tag) != 0;

    if ((s->control & SPLC_HTTP_CTRL_CYCLIC) == 0U) {
        if (on && !rt->prev_trig) {
            rt->pending = true;
        }
        rt->prev_trig = on;
    } else if (s->trig_tag != NO_TAG && !on) {
        rt->armed = false;
        rt->pending = false;
    } else if (!rt->armed || (uint32_t)(now_ms - rt->last_ms) >= (uint32_t)s->interval_sec * 1000U) {
        rt->armed = true;               /* first request at once, like a periodic publish */
        rt->last_ms = now_ms;
        rt->pending = true;
    }
}

static void send(unsigned i, const splc_http_slot_t *s, uint32_t now_ms)
{
    const int len = render(s);
    if (len < 0 || !get_str(s->url, s_url)) {
        put_tag(s->status_tag, 0);
        pulse(1U, s->error_tag);
        return;
    }
    build_headers(s);

    splc_http_request_t req;
    memset(&req, 0, sizeof(req));
    req.slot        = (uint8_t)i;
    if (++s_req_id == 0U) {
        s_req_id = 1U;
    }
    req.req_id      = s_req_id;
    req.method      = (uint8_t)splc_http_method(s->control);
    req.timeout_sec = s->timeout_sec;
    req.url         = s_url;
    req.headers     = s_headers;
    req.body        = s_body;
    req.body_len    = (size_t)len;

    /* set before the call: the host may complete from inside it */
    s_flight      = (uint8_t)i;
    s_stale       = false;
    s_have_result = false;
    s_sent_ms     = now_ms;
    s_limit_ms    = ((uint32_t)s->timeout_sec + PLC_HTTP_BACKSTOP_SEC) * 1000U;
    s_busy_tag    = s->busy_tag;
    s_status_tag  = s->status_tag;
    s_done_tag    = s->done_tag;
    s_error_tag   = s->error_tag;
    if (s_request(&req, s_request_ctx) == 0) {
        put_tag(s_busy_tag, 1);
    } else {
        s_flight = NO_SLOT;
    }
}

void plc_http_scan(uint32_t now_ms)
{
    for (unsigned p = 0; p < 2U; p++) {     /* the rules of this cycle have seen last cycle's pulses */
        if (s_pulse[p] != 0U) {
            tag_write((uint16_t)(s_pulse[p] - 1U), 0);
            s_pulse[p] = 0U;
        }
    }
    if (s_request == NULL) {
        return;
    }
    if (s_flight != NO_SLOT && !s_have_result && (uint32_t)(now_ms - s_sent_ms) >= s_limit_ms) {
        s_http_status     = 0U;             /* the host never answered: end it like a transport error */
        s_transport_error = true;
        s_have_result     = true;
    }
    if (s_flight != NO_SLOT && s_have_result) {
        if (!s_stale) {
            put_tag(s_busy_tag, 0);
            put_tag(s_status_tag, s_transport_error ? 0 : (int32_t)s_http_status);
            const bool failed = s_transport_error || s_http_status >= 400U;
            pulse(failed ? 1U : 0U, failed ? s_error_tag : s_done_tag);
        }
        s_flight = NO_SLOT;
    }

    for (unsigned i = 0; i < SLOTS; i++) {
        const splc_http_slot_t *s = (const splc_http_slot_t *)plc_mqtt_slot(i);
        const unsigned kind = (s->control & SPLC_OUTBOUND_KIND_MASK) >> SPLC_OUTBOUND_KIND_SHIFT;
        if ((s->control & SPLC_HTTP_CTRL_ENABLED) == 0U || kind != SPLC_OUTBOUND_KIND_HTTP_CLIENT) {
            continue;
        }
        update_trigger(s, &s_rt[i], now_ms);
        if (s_flight == i) {
            s_rt[i].pending = false;        /* a trigger while Busy is dropped */
        }
    }

    for (unsigned n = 0; n < SLOTS && s_flight == NO_SLOT; n++) {
        const unsigned i = (s_rr + n) % SLOTS;
        if (s_rt[i].pending) {
            s_rt[i].pending = false;
            s_rr = (i + 1U) % SLOTS;
            send(i, (const splc_http_slot_t *)plc_mqtt_slot(i), now_ms);
            break;                          /* one attempt per scan */
        }
    }
}

#endif /* SPLC_MQTT_ENABLE */