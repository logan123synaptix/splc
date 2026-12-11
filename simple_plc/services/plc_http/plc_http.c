/* plc_http.c - HTTP_CLIENT slot check, docs/firmware/SPLC_LAYOUT_HTTP.md section 5 (phase 1: http only). */

#include "splc_opt.h"

#if SPLC_MQTT_ENABLE

#include <stdbool.h>
#include <string.h>

#include "board_tag_define.h"
#include "plc_http.h"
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

#endif /* SPLC_MQTT_ENABLE */