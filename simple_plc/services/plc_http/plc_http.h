#ifndef PLC_HTTP_H
#define PLC_HTTP_H

/* HTTP_CLIENT Outbound slots. The slot storage, draft and Flash image belong to plc_mqtt.c; this
 * module holds what is specific to HTTP: the COMMIT-time check and the request scan. Built with
 * SPLC_MQTT_ENABLE. There is no network client here: the host registers one. Engine context only. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PLC_HTTP_CAP_HTTP_CLIENT   0x00001000UL   /* bit 12 of 0x0A08 */

/* No result TimeoutSec + this many seconds after a request was accepted: the library drops it
 * (Busy = 0, status 0, Error pulse), so a faulty host cannot block every HTTP slot for ever. */
#define PLC_HTTP_BACKSTOP_SEC      10U

/* ------------------------------------------------------------------ host-facing API */

typedef struct {
    uint8_t     slot;
    uint16_t    req_id;        /* never 0; give it back to splc_http_complete() */
    uint8_t     method;        /* 1 POST, 2 PUT */
    bool        use_tls;       /* phase 1: always false */
    bool        use_mtls;
    uint8_t     ca_source;
    uint16_t    timeout_sec;   /* the host enforces it and always ends with splc_http_complete() */
    const char *url;           /* NUL-terminated, at most SPLC_CFG_HTTP_URL_CHARS characters (87 by default) */
    const char *headers;       /* "Name: Value\r\n" lines, Content-Type included */
    const char *body;          /* NUL-terminated */
    size_t      body_len;
} splc_http_request_t;

/* Must not block. 0 = accepted, < 0 = busy or failed (the request is dropped; the next trigger tries
 * again). Copy what you need: the buffers are reused after the call returns. */
typedef int (*splc_http_request_fn)(const splc_http_request_t *req, void *ctx);

bool splc_http_register(splc_http_request_fn fn, void *ctx);

/* Result of the accepted request. A req_id that is not the one in flight is ignored. http_status = the real HTTP code; transport_error = DNS, TLS,
 * timeout or connection failure (the status tag then gets 0). */
void splc_http_complete(uint8_t slot, uint16_t req_id, uint16_t http_status, bool transport_error);

/* ------------------------------------------------------------------ library side */

/* Check an ENABLED slot with BlockKind = 1 (320 registers) and its 48 Headers registers (NULL = Headers
 * not checked). 0 = accepted, otherwise the SPLC_MQTT_COMMIT_ERR_* code to report. */
uint8_t  plc_http_slot_check(const uint16_t *slot, const uint16_t *headers);

void     plc_http_init(void);                    /* the registration is kept */
void     plc_http_slot_changed(unsigned slot);   /* the running config of the slot was replaced */
void     plc_http_scan(uint32_t now_ms);         /* once per cycle, after the rules */
uint32_t plc_http_capabilities(void);            /* PLC_HTTP_CAP_HTTP_CLIENT once a host registered */

#endif /* PLC_HTTP_H */