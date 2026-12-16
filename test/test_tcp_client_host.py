#!/usr/bin/env python3
"""Host test of services/plc_tcp_client (step 2): wire layout, RUNNING blocks, validation of import,
and its place in the Config record (section bit 0x0400). No ARM toolchain, needs gcc.

Part 1  the module alone (stubs: plc_tag.h gives MAX_TAGS, splc_log.h).
Part 3  draft / COMMIT path of plc_tcp_client.c and its place in plc_mqtt_commit_write() (window 0x38E0..0x38E6).
Part 2  plc_config_flash.c with fake Flash and fake sibling modules and the REAL plc_tcp_client.c:
        build A (SPLC_TCP_ENABLE=1) saves a Config record and dumps the fake Flash to a file;
        build B (SPLC_TCP_ENABLE=0) loads that record and must step over the TCP section.
"""
import os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")
SVC = os.path.join(LIB, "services")
INC = [os.path.join(ROOT, p) for p in (
    "splc_config", "simple_plc/app", "simple_plc/config",
    "simple_plc/platforms/stm32/stm32h5/flash_define", "simple_plc/docs/firmware",
    "simple_plc/services/plc_config_flash", "simple_plc/services/plc_tcp_client", "simple_plc/services/plc_mqtt",
    "simple_plc/utils/mqtt_fmt")]
FMT = os.path.join(LIB, "utils", "mqtt_fmt", "splc_mqtt_fmt.c")
LOGS = "".join("#define log_%s(t,...) ((void)(t))\n" % n for n in ("debug", "info", "warn", "error"))

COMMON_C = r"""
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
static int fail_count;
#define CHECK(n, c) do { int ok_ = (c); printf("  %s  %s\n", ok_ ? "PASS" : "FAIL", n); fail_count += !ok_; } while (0)
"""

UNIT_C = COMMON_C + r"""
#include "plc_tcp_client.h"
#include "splc_mqtt_wire.h"
@ENV@

typedef uint16_t blk_t[SPLC_TCP_BLOCK_REGS];
static void put_str(uint16_t *r, unsigned regs, const char *s)
{
    memset(r, 0, regs * 2U);
    for (size_t i = 0; s[i]; i++) { if (i & 1U) r[i / 2U] |= (uint16_t)(uint8_t)s[i]; else r[i / 2U] = (uint16_t)((uint8_t)s[i] << 8); }
}
static void good(blk_t b)
{
    memset(b, 0, sizeof(blk_t));
    b[0] = SPLC_TCP_CTRL_ENABLE_BIT | (SPLC_TCP_PAYLOAD_CUSTOM << SPLC_TCP_CTRL_PAYLOAD_SHIFT) | (1 << SPLC_TCP_CTRL_REG_SHIFT);
    b[1] = 5000; b[2] = 5; b[3] = 30; b[4] = 10;
    b[5] = 1; b[6] = 2; b[7] = 3; b[8] = 4; b[9] = 5;
    b[10] = 2; b[11] = 10; b[12] = 11;
    for (int i = 2; i < 8; i++) b[11 + i] = 0xFFFF;
    put_str(&b[20], 32, "10.0.0.1"); put_str(&b[52], 8, "PING\r\n"); put_str(&b[60], 16, "HELLO"); put_str(&b[80], 128, "{vals}\r\n");
}
static void off(blk_t b) { memset(b, 0, sizeof(blk_t)); }   /* what the App writes into an unused block */
static void img(uint8_t *o, blk_t a, blk_t b)
{
    for (int k = 0; k < 2; k++) for (int r = 0; r < 208; r++) { uint16_t v = k ? b[r] : a[r]; *o++ = v >> 8; *o++ = (uint8_t)v; }
}
static int wr_str(unsigned blk, unsigned off, unsigned regs, const char *str)
{
    uint16_t t[128]; put_str(t, regs, str);
    return plc_tcp_client_write((uint16_t)(blk * 208 + off), (uint16_t)regs, t);
}
static int wr_reg(unsigned o, unsigned v) { uint16_t x = (uint16_t)v; return plc_tcp_client_write((uint16_t)o, 1, &x); }
static int rejects(const char *name, blk_t b0, blk_t b1, int code)
{
    static uint8_t before[832], now[832], in[832];
    plc_tcp_client_export(before);
    img(in, b0, b1);
    int r = !plc_tcp_client_import(in) && plc_tcp_client_last_error() == code;
    plc_tcp_client_export(now);
    r = r && memcmp(before, now, 832) == 0;           /* nothing applied */
    printf("  %s  %s (code %d)\n", r ? "PASS" : "FAIL", name, code); fail_count += !r;
    return r;
}


/* ---------------- step 3b: scan and host API ---------------- */
static int      hook_rc, hook_calls;
static uint8_t  hook_slot;
static uint16_t hook_req;
static char     hook_data[300];
static size_t   hook_len;
static int hook(const splc_tcp_send_t *r, void *ctx)
{
    (void)ctx;
    hook_calls++; hook_slot = r->slot; hook_req = r->req_id; hook_len = r->len;
    memcpy(hook_data, r->data, r->len); hook_data[r->len] = 0;
    return hook_rc;
}
static uint32_t now;
static void scan(void) { plc_tcp_client_scan(now); }
static void world(blk_t a, blk_t b)           /* clean tags, config loaded, host registered, link down */
{
    uint8_t im[832];
    memset(g_tag, 0, sizeof g_tag);
    plc_tcp_client_init();
    img(im, a, b);
    if (!plc_tcp_client_import(im)) { printf("  FAIL  scan setup import (code %d)\n", plc_tcp_client_last_error()); fail_count++; }
    hook_rc = 0; hook_calls = 0; now = 0; hook_req = 0; hook_data[0] = 0;
    splc_tcp_register(hook, NULL);
}
#define T_TRIG g_tag[1]
#define T_CONN g_tag[2]
#define T_BUSY g_tag[3]
#define T_DONE g_tag[4]
#define T_ERR  g_tag[5]
static void edge(void) { T_TRIG = 0; scan(); T_TRIG = 1; scan(); }

static void scan_tests(void)
{
    blk_t a, b;
    splc_tcp_config_t cfg;
    good(a); off(b);
    { uint8_t im[832]; plc_tcp_client_init(); img(im, a, b); plc_tcp_client_import(im);   /* no host registered yet */
      memset(g_tag, 0, sizeof g_tag); g_tag[2] = 9; g_tag[1] = 1; scan(); now = 5; g_tag[1] = 0; scan(); g_tag[1] = 1; scan();
      CHECK("no host registered: the scan writes nothing", g_tag[2] == 9 && g_tag[3] == 0 && g_tag[5] == 0); }
    CHECK("register(NULL) refused", !splc_tcp_register(NULL, NULL));
    CHECK("capability: 0 while no host registered", plc_tcp_client_capabilities() == 0U);

    world(a, b);
    CHECK("capability: bit 17 (0x00020000) once a host registered", plc_tcp_client_capabilities() == 0x00020000UL);
    CHECK("get(0): config of the active slot", splc_tcp_get(0, &cfg) && cfg.slot == 0 && cfg.remote_port == 5000 &&
          cfg.reconnect_delay_sec == 5 && cfg.heartbeat_interval_sec == 30 && cfg.registration &&
          !strcmp(cfg.remote_host, "10.0.0.1") && !strcmp(cfg.heartbeat_payload, "PING\r\n") && !strcmp(cfg.registration_payload, "HELLO"));
    CHECK("get(1): disabled slot, get(2), get(NULL) refused", !splc_tcp_get(1, &cfg) && !splc_tcp_get(2, &cfg) && !splc_tcp_get(0, NULL));
    { uint32_t g = splc_tcp_generation(); uint8_t im[832]; img(im, a, b); plc_tcp_client_import(im);
      CHECK("generation moves on import", splc_tcp_generation() != g);
      g = splc_tcp_generation(); plc_tcp_client_clear_all();
      CHECK("generation moves on clear", splc_tcp_generation() != g);
      CHECK("cleared slot is not active", !splc_tcp_get(0, &cfg));
      g = splc_tcp_generation(); wr_reg(1, 5000); plc_tcp_client_discard_draft();
      CHECK("generation does not move on a discarded draft", splc_tcp_generation() == g);
      plc_tcp_client_import(im);                      /* block 0 running again */
      g = splc_tcp_generation(); wr_reg(1, 5001);
      CHECK("draft pending: generation still the same", splc_tcp_generation() == g);
      plc_tcp_client_validate_draft(); plc_tcp_client_commit_draft();
      CHECK("generation moves on COMMIT of a draft", splc_tcp_generation() != g);
      g = splc_tcp_generation(); plc_tcp_client_commit_draft();
      CHECK("an empty COMMIT does not move it", splc_tcp_generation() == g); }

    /* the active-slot rule [CHỐT, App 16/12/2026]: Enable only; the Active Count is a report */
    { blk_t x, y; good(x); good(y); world(x, y);
      CHECK("both enabled: both active", splc_tcp_get(0, &cfg) && splc_tcp_get(1, &cfg) && cfg.slot == 1);
      off(x); world(x, y);
      CHECK("only block 1 enabled: slot 1 runs, slot 0 does not", !splc_tcp_get(0, &cfg) && splc_tcp_get(1, &cfg) && cfg.slot == 1);
      CHECK("... and the Active Count still reports 1", plc_tcp_client_active_count() == 1); }

    /* conn tag */
    world(a, b);
    scan();
    CHECK("conn tag written once at activation (0)", T_CONN == 0);
    T_CONN = 9; scan();
    CHECK("not rewritten while unchanged", T_CONN == 9);
    splc_tcp_set_connected(0, true); scan();
    CHECK("connected: conn tag 1", T_CONN == 1);
    splc_tcp_set_connected(0, false); scan();
    CHECK("disconnected: conn tag 0", T_CONN == 0);

    /* Event */
    world(a, b); splc_tcp_set_connected(0, true); scan();
    g_tag[10] = 7; g_tag[11] = -3;
    scan(); T_TRIG = 1; scan();
    CHECK("event: rising edge sends once", hook_calls == 1 && hook_slot == 0 && hook_req != 0 && !strcmp(hook_data, "7,-3\r\n") && hook_len == 6);
    CHECK("busy tag 1 while in flight", T_BUSY == 1);
    scan(); CHECK("level held high: no second send", hook_calls == 1);
    edge();
    CHECK("a trigger while busy is dropped", hook_calls == 1 && T_BUSY == 1);
    { uint16_t r = hook_req; splc_tcp_complete(0, (uint16_t)(r + 1), true); scan();
      CHECK("complete with a wrong req_id is ignored", T_BUSY == 1 && T_DONE == 0);
      splc_tcp_complete(1, r, true); scan();
      CHECK("complete for another slot is ignored", T_BUSY == 1);
      splc_tcp_complete(0, r, true); scan();
      CHECK("complete ok: busy 0, done pulse 1", T_BUSY == 0 && T_DONE == 1 && T_ERR == 0);
      scan(); CHECK("done pulse lasts one scan", T_DONE == 0); }
    edge();
    CHECK("next trigger sends again, req_id changed", hook_calls == 2 && T_BUSY == 1);
    splc_tcp_complete(0, hook_req, false); scan();
    CHECK("complete failed: busy 0, error pulse 1", T_BUSY == 0 && T_ERR == 1 && T_DONE == 0);
    scan(); CHECK("error pulse lasts one scan", T_ERR == 0);
    splc_tcp_complete(0, hook_req, true); scan();
    CHECK("a second complete of the same send changes nothing", T_DONE == 0 && T_BUSY == 0);

    /* link down on an Event */
    splc_tcp_set_connected(0, false); scan();
    edge();
    CHECK("event with the link down: not sent, error pulse", hook_calls == 2 && T_ERR == 1);
    CHECK("... and the host is woken once", splc_tcp_take_wake(0) && !splc_tcp_take_wake(0));
    scan();

    /* the host refuses */
    world(a, b); splc_tcp_set_connected(0, true); scan();
    hook_rc = -1; edge();
    CHECK("host refuses (-1): busy never set, error pulse", hook_calls == 1 && T_BUSY == 0 && T_ERR == 1);
    hook_rc = 0; scan(); edge();
    CHECK("the next trigger tries again", hook_calls == 2 && T_BUSY == 1);

    /* host never answers */
    now = PLC_TCP_BACKSTOP_SEC * 1000 - 1; scan();          /* the send above was accepted at now = 0 */
    CHECK("backstop: still busy 1 ms before the limit", T_BUSY == 1);
    now += 1; scan();
    CHECK("backstop: ended as a failure at the limit", T_BUSY == 0 && T_ERR == 1);

    /* empty template */
    { blk_t x; good(x); memset(&x[80], 0, 256); world(x, b); splc_tcp_set_connected(0, true); scan(); edge();
      CHECK("empty template: nothing sent, error pulse", hook_calls == 0 && T_ERR == 1); }

    /* config changed under a flight */
    world(a, b); splc_tcp_set_connected(0, true); scan(); edge();
    CHECK("in flight", T_BUSY == 1);
    { blk_t x; uint8_t im[832]; good(x); x[1] = 6000; img(im, x, b); plc_tcp_client_import(im); }
    CHECK("config replaced: busy tag dropped at once", T_BUSY == 0);
    T_CONN = 9;                                   /* something else wrote the conn tag */
    splc_tcp_complete(0, hook_req, true); scan();
    CHECK("late result of a replaced config: no done pulse", T_DONE == 0 && T_ERR == 0);
    scan();
    CHECK("conn tag rewritten after the change", T_CONN == 1);

    /* Cyclic */
    { blk_t x; good(x); x[0] |= SPLC_TCP_CTRL_TRIGGER_BIT; x[4] = 2; x[5] = 0xFFFF;       /* every 2 s, no trigger tag */
      world(x, b);
      scan();
      CHECK("cyclic, link down: nothing sent, no error pulse", hook_calls == 0 && T_ERR == 0);
      splc_tcp_set_connected(0, true); now = 100; scan();
      CHECK("cyclic: first send right after the connect", hook_calls == 1);
      splc_tcp_complete(0, hook_req, true); now = 2099; scan();
      CHECK("cyclic: nothing 1 ms before the interval", hook_calls == 1);
      now = 2100; scan();
      CHECK("cyclic: sends at the interval", hook_calls == 2);
      /* not completed: the tick at 4100 is dropped, not queued */
      now = 4100; scan();
      CHECK("cyclic: a tick while busy is dropped", hook_calls == 2);
      splc_tcp_complete(0, hook_req, true); now = 4101; scan();
      CHECK("... and not queued", hook_calls == 2);
      now = 6100; scan();
      CHECK("cyclic: the next tick still comes", hook_calls == 3);
      splc_tcp_complete(0, hook_req, true); scan();
      splc_tcp_set_connected(0, false); now = 9000; scan(); now = 9001; scan();
      CHECK("cyclic: link down stops it", hook_calls == 3);
      splc_tcp_set_connected(0, true); now = 9002; scan();
      CHECK("cyclic: first send at once after the reconnect", hook_calls == 4);


      good(x); x[0] |= SPLC_TCP_CTRL_TRIGGER_BIT; x[4] = 1; world(x, b);       /* trigger tag 1 gates it */
      splc_tcp_set_connected(0, true); now = 0; T_TRIG = 0; scan();
      CHECK("cyclic gated by trig_tag: off -> nothing", hook_calls == 0);
      T_TRIG = 1; now = 5; scan();
      CHECK("cyclic gated by trig_tag: on -> sends", hook_calls == 1); }

    /* reconnect_delay_sec = 0 [CHỐT, App 16/12/2026]: no timer, connect only on a wake */
    { blk_t x; good(x); x[0] |= SPLC_TCP_CTRL_TRIGGER_BIT; x[0] &= (uint16_t)~SPLC_TCP_CTRL_REG_MASK;
      x[2] = 0; x[3] = 0; x[4] = 2; x[5] = 0xFFFF;                  /* Cyclic every 2 s, no trig tag, no registration / heartbeat */
      world(x, b);
      now = 0; scan();
      CHECK("delay 0 cyclic, link down: the first tick wakes the host", splc_tcp_take_wake(0) && !splc_tcp_take_wake(0));
      CHECK("... the tick is not sent, error pulse (tick failed)", hook_calls == 0 && T_ERR == 1);
      scan(); CHECK("... the error pulse lasts one scan", T_ERR == 0);
      now = 1999; scan();
      CHECK("delay 0 cyclic: no wake 1 ms before the interval", !splc_tcp_take_wake(0) && T_ERR == 0);
      now = 2000; scan();
      CHECK("delay 0 cyclic: wake and error pulse again at the next tick", splc_tcp_take_wake(0) && T_ERR == 1);
      scan();
      splc_tcp_set_connected(0, true); now = 2001; scan();
      CHECK("delay 0 cyclic: after the connect the next tick sends", hook_calls == 0 && !splc_tcp_take_wake(0));
      now = 4000; scan();
      CHECK("delay 0 cyclic, connected: sends at the tick, no wake", hook_calls == 1 && !splc_tcp_take_wake(0) && T_ERR == 0);
      splc_tcp_complete(0, hook_req, true); scan();
      splc_tcp_set_connected(0, false); now = 6000; scan();
      CHECK("delay 0 cyclic: link lost again, the tick wakes", splc_tcp_take_wake(0) && T_ERR == 1);

      good(x); x[0] |= SPLC_TCP_CTRL_TRIGGER_BIT; x[0] &= (uint16_t)~SPLC_TCP_CTRL_REG_MASK; x[2] = 0; x[3] = 0; x[4] = 1;  /* gated by trig tag 1 */
      world(x, b); now = 0; T_TRIG = 0; scan(); now = 5000; scan();
      CHECK("delay 0 cyclic gated off, link down: no wake, no error", !splc_tcp_take_wake(0) && T_ERR == 0);
      T_TRIG = 1; now = 5001; scan();
      CHECK("... trig tag on: the tick wakes", splc_tcp_take_wake(0) && T_ERR == 1);

      good(x); x[2] = 5; x[0] |= SPLC_TCP_CTRL_TRIGGER_BIT; x[4] = 1; x[5] = 0xFFFF; world(x, b);       /* delay 5: unchanged */
      now = 0; scan(); now = 3000; scan();
      CHECK("delay 5 cyclic, link down: no wake, no error (the host has its timer)", !splc_tcp_take_wake(0) && T_ERR == 0); }

    /* after a COMMIT / start with delay 0: one wake for Registration OnConnect or a heartbeat, none otherwise */
    { blk_t x; uint8_t im[832];
      good(x); x[2] = 0; world(x, b); scan();                         /* Event, registration + heartbeat 30 */
      CHECK("delay 0, registration + heartbeat: one wake at start, no pulse", splc_tcp_take_wake(0) && !splc_tcp_take_wake(0) && T_ERR == 0);
      scan(); scan(); now = 100000; scan();
      CHECK("... a failed first connect is not retried by the scan", !splc_tcp_take_wake(0));
      img(im, x, b); plc_tcp_client_import(im); scan();
      CHECK("... a new COMMIT / import wakes once more", splc_tcp_take_wake(0) && !splc_tcp_take_wake(0));
      good(x); x[2] = 0; x[3] = 0; x[0] &= (uint16_t)~SPLC_TCP_CTRL_REG_MASK; world(x, b); scan();
      CHECK("delay 0, Event without registration / heartbeat: waits for the first Trig", !splc_tcp_take_wake(0));
      edge();
      CHECK("... the first Trig wakes the host", splc_tcp_take_wake(0));
      good(x); x[2] = 0; x[3] = 0; world(x, b); scan();               /* registration only */
      CHECK("delay 0, Registration OnConnect alone: wake at start", splc_tcp_take_wake(0));
      good(x); x[2] = 0; x[0] &= (uint16_t)~SPLC_TCP_CTRL_REG_MASK; world(x, b); scan();   /* heartbeat only */
      CHECK("delay 0, heartbeat alone: wake at start", splc_tcp_take_wake(0));
      good(x); x[2] = 0; world(x, b); splc_tcp_set_connected(0, true); scan();
      CHECK("delay 0, already connected: no wake at start", !splc_tcp_take_wake(0));
      good(x); world(x, b); scan();                                  /* delay 5 */
      CHECK("delay 5, registration + heartbeat: no wake at start (the host has its timer)", !splc_tcp_take_wake(0)); }
}

int main(void)
{
    static uint8_t in[832], out[832], zero[832];
    blk_t a, b; uint16_t rd[416];

    CHECK("block = 416 B, map ends at 0x3D9F, Flash image 832 B", sizeof(SPLC_TcpClientBlock_t) == 416 && PLC_TCP_FLASH_SIZE == 832 && SPLC_MODBUS_REG_TCP_BASE + SPLC_TCP_REGS - 1 == 0x3D9F);
    plc_tcp_client_init();
    CHECK("init: all 416 registers read 0", plc_tcp_client_read(0, 416, rd) && ({ int z = 1; for (int i = 0; i < 416; i++) z &= rd[i] == 0; z; }));
    plc_tcp_client_export(out);
    CHECK("init: export is 832 zero bytes", memcmp(out, zero, 832) == 0);
    CHECK("read past 415 refused", !plc_tcp_client_read(415, 2, rd) && !plc_tcp_client_read(416, 1, rd) && plc_tcp_client_read(415, 1, rd));
    off(a); off(b); img(in, a, b);
    CHECK("all-zero image (both disabled) accepted", plc_tcp_client_import(in) && plc_tcp_client_last_error() == 0);

    good(a); off(b); img(in, a, b);
    CHECK("valid block 0 + disabled block 1 accepted", plc_tcp_client_import(in));
    plc_tcp_client_export(out);
    CHECK("export = import, byte for byte", memcmp(in, out, 832) == 0);
    CHECK("read: block 0 +1 = 5000, +80 = '{v'", plc_tcp_client_read(1, 1, rd) && rd[0] == 5000 && plc_tcp_client_read(80, 1, rd) && rd[0] == (('{' << 8) | 'v'));
    good(b); b[1] = 7777; img(in, a, b);
    CHECK("two valid blocks accepted, block 1 starts at register 208", plc_tcp_client_import(in) && plc_tcp_client_read(209, 1, rd) && rd[0] == 7777);
    plc_tcp_client_export(out);
    CHECK("two blocks: export = import", memcmp(in, out, 832) == 0);

    /* every rule: the running state (two valid blocks) must survive a refused import */
    good(a); good(b);
    a[19] = 1;                      rejects("reserved +19 != 0", a, b, SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO); good(a);
    a[78] = 1;                      rejects("reserved +76..+79 != 0", a, b, SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO); good(a);
    a[0] |= 0x0040;                 rejects("ControlFlags bit 6 set", a, b, SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO); good(a);
    a[0] |= 0x8000;                 rejects("ControlFlags bit 15 set", a, b, SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO); good(a);
    off(a); a[19] = 1;              rejects("reserved != 0 in a DISABLED block", a, b, SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO); good(a);
    a[0] &= ~0x0030;                rejects("PayloadMode 0", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[0] = (a[0] & ~0x0030) | 0x0010; rejects("PayloadMode 1", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[0] |= 0x0030;                 rejects("PayloadMode 3", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[0] = (a[0] & ~0x000C) | (2 << 2); rejects("Registration 2", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[0] |= 0x000C;                 rejects("Registration 3", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[1] = 0;                       rejects("remote_port 0", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[5] = 0x7FFF;                  rejects("trig_tag out of range", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[9] = 0x7FFF;                  rejects("error_tag out of range", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[10] = 9;                      rejects("tag_count 9", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[12] = 0x7FFF;                 rejects("listed tag index out of range", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[12] = 0xFFFF;                 rejects("listed tag index = 0xFFFF", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    for (int i = 0; i < 8; i++) a[11 + i] = 20 + i;
    a[10] = 8;                      CHECK("tag_count 8 with 8 valid tags accepted", ({ static uint8_t t[832]; img(t, a, b); plc_tcp_client_import(t); })); good(a); good(b);
    for (int i = 0; i < 8; i++) a[11 + i] = 20 + i;
    a[10] = 9;                      rejects("tag_count 9 with 8 valid tags", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[10] = 0xFFFF;                 rejects("tag_count 0xFFFF", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[5] = 127;                     CHECK("trig_tag = MAX_TAGS - 1 accepted", ({ static uint8_t t[832]; img(t, a, b); plc_tcp_client_import(t); })); good(a); good(b);
    a[5] = 128;                     rejects("trig_tag = MAX_TAGS", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    /* cross-field rules [CHỐT, App 16/12/2026], all code 6 */
    a[0] |= SPLC_TCP_CTRL_TRIGGER_BIT; a[4] = 0;
                                    rejects("Cyclic with interval_sec 0", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[4] = 0;                       CHECK("Event with interval_sec 0 accepted", ({ static uint8_t t[832]; img(t, a, b); plc_tcp_client_import(t); })); good(a); good(b);
    a[0] |= SPLC_TCP_CTRL_TRIGGER_BIT; a[4] = 1;
                                    CHECK("Cyclic with interval_sec 1 accepted", ({ static uint8_t t[832]; img(t, a, b); plc_tcp_client_import(t); })); good(a); good(b);
    put_str(&a[60], 16, "");        rejects("OnConnect with an empty registration_payload", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[0] &= (uint16_t)~SPLC_TCP_CTRL_REG_MASK; put_str(&a[60], 16, "");
                                    CHECK("Registration None with an empty payload accepted", ({ static uint8_t t[832]; img(t, a, b); plc_tcp_client_import(t); })); good(a); good(b);
    put_str(&a[52], 8, "");         rejects("heartbeat_interval_sec 30 with an empty heartbeat_payload", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[3] = 0; put_str(&a[52], 8, "");
                                    CHECK("heartbeat_interval_sec 0 with an empty payload accepted", ({ static uint8_t t[832]; img(t, a, b); plc_tcp_client_import(t); })); good(a); good(b);
    a[11] = 128;                    rejects("listed tag index = MAX_TAGS", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[10] = 0;                      rejects("tag_count 0 but indices not all 0xFFFF", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    for (int i = 0; i < 32; i++) a[20 + i] = 0x4141;
                                    rejects("remote_host 64 chars, no NUL", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    for (int i = 0; i < 128; i++) a[80 + i] = 0x4141;
                                    rejects("template 256 chars, no NUL", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    a[52] = 0xC341;                 rejects("heartbeat holds a non-ASCII byte", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    for (int i = 0; i < 8; i++) a[52 + i] = 0x4141;
                                    rejects("heartbeat 16 chars, no NUL", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(a);
    b[1] = 0;                       rejects("block 1 bad while block 0 good: neither applied", a, b, SPLC_MQTT_COMMIT_ERR_INVALID_FIELD); good(b);

    off(a); a[1] = 0; a[10] = 9; a[20] = 0xFFFF; off(b); img(in, a, b);
    CHECK("disabled block: other fields are not checked", plc_tcp_client_import(in));
    plc_tcp_client_init();
    plc_tcp_client_read(0, 416, rd);
    CHECK("init after use clears everything", rd[1] == 0 && rd[20] == 0 && plc_tcp_client_last_error() == 0);

    /* ---------------- step 3: draft / COMMIT / validation ---------------- */
    plc_tcp_client_init();
    CHECK("boot: active count 0", plc_tcp_client_active_count() == 0);
    good(a);
    CHECK("write 208 registers into the draft", plc_tcp_client_write(0, 208, a) == PLC_TCP_WRITE_OK);
    plc_tcp_client_read(1, 1, rd);
    CHECK("draft does not touch the running block", rd[0] == 0 && plc_tcp_client_active_count() == 0);
    CHECK("validate ok", plc_tcp_client_validate_draft() && plc_tcp_client_last_error() == 0);
    plc_tcp_client_commit_draft();
    plc_tcp_client_read(1, 1, rd);
    CHECK("commit: block 0 running, active count 1", rd[0] == 5000 && plc_tcp_client_active_count() == 1);
    { uint16_t v = 6000; plc_tcp_client_write(209, 1, &v); }
    CHECK("FC06 into a disabled block 1 validates", plc_tcp_client_validate_draft());
    plc_tcp_client_commit_draft();
    plc_tcp_client_read(209, 1, rd);
    CHECK("block 1 changed, active count still 1", rd[0] == 6000 && plc_tcp_client_active_count() == 1);
    { uint16_t v = 9999; plc_tcp_client_write(1, 1, &v); }
    CHECK("partial write validates", plc_tcp_client_validate_draft());
    plc_tcp_client_commit_draft();
    plc_tcp_client_read(1, 1, rd); { uint16_t t5, t80; plc_tcp_client_read(5, 1, &t5); plc_tcp_client_read(80, 1, &t80);
    CHECK("partial write keeps the rest of the block", rd[0] == 9999 && t5 == 1 && t80 == (('{' << 8) | 'v')); }
    CHECK("write past register 415 refused", plc_tcp_client_write(415, 2, rd) == PLC_TCP_WRITE_BAD_ADDRESS && plc_tcp_client_write(416, 1, rd) == PLC_TCP_WRITE_BAD_ADDRESS);
    CHECK("write at 415 accepted", plc_tcp_client_write(415, 1, rd) == PLC_TCP_WRITE_OK);
    plc_tcp_client_discard_draft();
    #define WR_STR(blk, off, regs, str) wr_str((blk), (off), (regs), (str))
    #define WR_REG(o, v) wr_reg((o), (v))
    #define VCODE() (plc_tcp_client_validate_draft() ? 0 : plc_tcp_client_last_error())
    #define EXPECT(name, setup, code) do { setup; int c_ = VCODE(); plc_tcp_client_discard_draft(); int ok_ = (c_ == (code)); \
        printf("  %s  %s (code %d)\n", ok_ ? "PASS" : "FAIL", name, c_); fail_count += !ok_; } while (0)
    static char big[300];
    plc_tcp_client_read(1, 1, rd);
    EXPECT("draft with a bad port is refused (6)", WR_REG(1, 0), 6);
    plc_tcp_client_read(1, 1, rd);
    CHECK("refused draft leaves the running block alone", rd[0] == 9999);
    EXPECT("reserved register written into the draft (5)", WR_REG(19, 1), 5);
    EXPECT("reserved wins over a field error", (WR_REG(19, 1), WR_REG(1, 0)), 5);
    EXPECT("field rule wins over the host rule", (WR_REG(1, 0), WR_STR(0, 20, 32, "")), 6);
    EXPECT("remote_host empty (1)", WR_STR(0, 20, 32, ""), 1);
    EXPECT("remote_host with a space (8)", WR_STR(0, 20, 32, "bad host"), 8);
    EXPECT("remote_host starting with '-' (8)", WR_STR(0, 20, 32, "-a"), 8);
    EXPECT("remote_host starting with '.' (8)", WR_STR(0, 20, 32, ".a"), 8);
    EXPECT("remote_host with '..' (8)", WR_STR(0, 20, 32, "a..b"), 8);
    EXPECT("remote_host ending with '.' (8)", WR_STR(0, 20, 32, "a."), 8);
    EXPECT("remote_host ending with '-' (8)", WR_STR(0, 20, 32, "a-"), 8);
    EXPECT("remote_host with '/' (8)", WR_STR(0, 20, 32, "http://a"), 8);
    EXPECT("remote_host with ':' (8)", WR_STR(0, 20, 32, "a:80"), 8);
    EXPECT("remote_host host name accepted", WR_STR(0, 20, 32, "plc_1.example-2.com"), 0);
    EXPECT("remote_host IPv4 accepted", WR_STR(0, 20, 32, "192.168.1.10"), 0);
    memset(big, 'a', 63); big[63] = 0;
    EXPECT("remote_host 63 characters accepted", WR_STR(0, 20, 32, big), 0);
    EXPECT("template {unit} refused (3)", WR_STR(0, 80, 128, "{unit}"), 3);
    EXPECT("template {val3} with tag_count 2 refused (3)", WR_STR(0, 80, 128, "{val3}"), 3);
    EXPECT("template {val1 unbalanced refused (3)", WR_STR(0, 80, 128, "x{val1"), 3);
    EXPECT("template {ts}{device}{vals}{val2:2} accepted", WR_STR(0, 80, 128, "{ts}{device}{vals}{val2:2}"), 0);
    EXPECT("empty template accepted", WR_STR(0, 80, 128, ""), 0);
    big[0] = 0; for (int i = 0; i < 21; i++) strcat(big, "{val1}");
    EXPECT("21 x {val1} (252 B worst case) accepted", WR_STR(0, 80, 128, big), 0);
    strcat(big, "abc");
    EXPECT("worst case 255 B accepted", WR_STR(0, 80, 128, big), 0);
    strcat(big, "d");
    EXPECT("worst case 256 B refused (4)", WR_STR(0, 80, 128, big), 4);
    big[0] = 0; for (int i = 0; i < 40; i++) strcat(big, "{val1}");
    EXPECT("40 x {val1} refused (4)", WR_STR(0, 80, 128, big), 4);
    EXPECT("block 1: template {unit} refused (3)", (WR_REG(208 + 0, 0x0021), WR_REG(208 + 1, 1), WR_REG(208 + 11, 0xFFFF), WR_REG(208 + 12, 0xFFFF), WR_REG(208 + 13, 0xFFFF), WR_REG(208 + 14, 0xFFFF), WR_REG(208 + 15, 0xFFFF), WR_REG(208 + 16, 0xFFFF), WR_REG(208 + 17, 0xFFFF), WR_REG(208 + 18, 0xFFFF), WR_STR(1, 20, 32, "h"), WR_STR(1, 80, 128, "{unit}")), 3);
    EXPECT("block 1 enabled and fine accepted", (WR_REG(208 + 0, 0x0021), WR_REG(208 + 1, 1), WR_REG(208 + 10, 0), WR_REG(208 + 11, 0xFFFF), WR_REG(208 + 12, 0xFFFF), WR_REG(208 + 13, 0xFFFF), WR_REG(208 + 14, 0xFFFF), WR_REG(208 + 15, 0xFFFF), WR_REG(208 + 16, 0xFFFF), WR_REG(208 + 17, 0xFFFF), WR_REG(208 + 18, 0xFFFF), WR_STR(1, 20, 32, "h")), 0);
    EXPECT("disabled block: host and template are not checked", (WR_REG(0, 0), WR_STR(0, 20, 32, ""), WR_STR(0, 80, 128, "{unit}")), 0);

    /* a bad block 1 refuses the whole draft even though block 0 is fine, and nothing is applied */
    WR_REG(1, 4321); WR_REG(208 + 0, 0x0021); WR_REG(208 + 1, 0);
    CHECK("block 0 fine + block 1 bad: refused", !plc_tcp_client_validate_draft() && plc_tcp_client_last_error() == 6);
    plc_tcp_client_discard_draft();
    plc_tcp_client_read(1, 1, rd);
    CHECK("... and the running port is still 9999", rd[0] == 9999);
    WR_REG(1, 1234);                               /* a pending draft of block 0 ... */
    plc_tcp_client_clear_all();                    /* ... must not survive CLEAR_RULES / FACTORY_RESET */
    plc_tcp_client_commit_draft();
    plc_tcp_client_read(0, 416, rd);
    CHECK("clear_all: every register 0, active count 0, pending draft dropped", ({ int z = 1; for (int i = 0; i < 416; i++) z &= rd[i] == 0; z; }) && plc_tcp_client_active_count() == 0);
    good(a); off(b); img(in, a, b); plc_tcp_client_import(in);
    plc_tcp_client_write(1, 1, &(uint16_t){ 1 });
    plc_tcp_client_import(in);
    CHECK("import drops a pending draft", plc_tcp_client_validate_draft() && ({ plc_tcp_client_commit_draft(); plc_tcp_client_read(1, 1, rd); rd[0] == 5000; }));
    good(a); a[20] = 0; off(b); img(in, a, b);
    CHECK("import applies the host rule too (empty host refused, code 1)", !plc_tcp_client_import(in) && plc_tcp_client_last_error() == 1);
    good(a); put_str(&a[80], 128, "{unit}"); img(in, a, b);
    CHECK("import applies the template rule too ({unit}, code 3)", !plc_tcp_client_import(in) && plc_tcp_client_last_error() == 3);
    scan_tests();

    printf("\nTOTAL FAIL = %d\n", fail_count);
    return fail_count != 0;
}
"""

# what plc_tcp_client.c calls outside itself (the real ones: plc_tag.c, plc_rtc.c, plc_mqtt.c, plc_tagtype.c)
ENV_C = r"""
static int32_t g_tag[256];
int32_t tag_read(uint16_t i) { return g_tag[i]; }
void tag_write(uint16_t i, int32_t v) { g_tag[i] = v; }
bool plc_rtc_get_epoch(uint32_t *e) { *e = 1700000000u; return true; }
void plc_mqtt_device_name(char out[33]) { strcpy(out, "dev1"); }
#if SPLC_REAL_ENABLE
#include "plc_tagtype.h"
plc_tagtype_t plc_tagtype_get(uint16_t i) { (void)i; return PLC_TAGTYPE_INT; }
#endif
"""

MQTT_C = COMMON_C + r"""
#include "plc_mqtt.h"
#include "plc_tcp_client.h"
#include "plc_rtc.h"
#include "plc_tagtype.h"
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
int32_t tag_read(uint16_t i) { (void)i; return 0; }
plc_tagtype_t plc_tagtype_get(uint16_t i) { (void)i; return (plc_tagtype_t)0; }
bool plc_rtc_get_epoch(uint32_t *e) { (void)e; return false; }
static int saves;
static bool save(void) { saves++; return true; }
static uint16_t cr(unsigned o) { uint16_t v; plc_mqtt_commit_read((uint16_t)o, 1, &v); return v; }
static int commit(void) { uint16_t m = 0xA5A5; return plc_mqtt_commit_write(0, 1, &m, save); }
static void wblk(uint16_t port, const char *host, int enable)
{
    uint16_t b[208]; memset(b, 0, sizeof b);
    b[0] = enable ? 0x0021 : 0; b[1] = port;
    for (int i = 11; i < 19; i++) b[i] = 0xFFFF;
    for (size_t i = 0; host[i]; i++) { if (i & 1U) b[20 + i / 2] |= (uint8_t)host[i]; else b[20 + i / 2] = (uint16_t)((uint8_t)host[i] << 8); }
    plc_tcp_client_write(0, 208, b);
}
int main(void)
{
    plc_tcp_client_init();
    CHECK("commit window is 7 registers (0x38E0..0x38E6) with TCP", PLC_MQTT_COMMIT_REGS == 7 && SPLC_MQTT_COMMIT_REG_ACTIVE_TCP == 6);
    CHECK("V3 macro stays 6", SPLC_MQTT_COMMIT_REGS == 6);
    CHECK("0x38E6 reads 0 at boot", cr(6) == 0);
    wblk(5000, "10.0.0.1", 1);
    CHECK("commit with a TCP draft: write OK", commit() == PLC_MQTT_WRITE_OK);
    CHECK("status SUCCESS (2), error 0, saved once", cr(1) == 2 && cr(2) == 0 && saves == 1);
    CHECK("0x38E6 = active TCP blocks = 1", cr(6) == 1);
    CHECK("0x38E3..0x38E5 unchanged (pub 0, sub 0, http 0)", cr(3) == 0 && cr(4) == 0 && cr(5) == 0);
    wblk(0, "10.0.0.1", 1);
    CHECK("commit with a bad TCP draft: write OK", commit() == PLC_MQTT_WRITE_OK);
    CHECK("status ERROR (3), error 6, NOT saved", cr(1) == 3 && cr(2) == 6 && saves == 1);
    CHECK("running TCP block unchanged", cr(6) == 1 && ({ uint16_t v; plc_tcp_client_read(1, 1, &v); v == 5000; }));
    CHECK("the bad draft was dropped: next commit succeeds with no change", commit() == PLC_MQTT_WRITE_OK && cr(1) == 2 && cr(2) == 0 && saves == 2);
    wblk(5000, "", 1);
    commit();
    CHECK("empty remote_host: error 1", cr(1) == 3 && cr(2) == 1);
    wblk(5000, "bad host", 1);
    commit();
    CHECK("bad remote_host: error 8", cr(1) == 3 && cr(2) == 8);
    wblk(0, "10.0.0.1", 0);
    commit();
    CHECK("disable the block: active count 0", cr(1) == 2 && cr(6) == 0);
    { uint16_t m = 0xA5A5; CHECK("write to +6 refused (read-only)", plc_mqtt_commit_write(6, 1, &m, save) == PLC_MQTT_WRITE_BAD_ADDRESS); }
    { uint16_t m = 0x1234; CHECK("wrong magic refused, nothing changes", plc_mqtt_commit_write(0, 1, &m, save) == PLC_MQTT_WRITE_VALUE); }
    printf("\nTOTAL FAIL = %d\n", fail_count);
    return fail_count != 0;
}
"""

# ---- part 2: the Config record -------------------------------------------------------------------
MODS = [("mbm", "plc_mbm", 640, "PLC_MBM_FLASH_SIZE"), ("mbw", "plc_mbw", 512, "PLC_MBW_FLASH_SIZE"),
        ("tagtype", "plc_tagtype", 128, "PLC_TAGTYPE_FLASH_SIZE"), ("zigbee", "plc_zigbee", 64, "PLC_ZIGBEE_FLASH_SIZE"),
        ("will", "plc_mqtt_will", 64, "PLC_MQTT_WILL_FLASH_SIZE"), ("wifi", "plc_wifi", 114, "PLC_WIFI_FLASH_SIZE"),
        ("broker", "plc_mqtt_broker", 192, "PLC_MQTT_BROKER_FLASH_SIZE"), ("sub", "plc_mqtt_sub", 1408, "PLC_MQTT_SUB_FLASH_SIZE"),
        ("headers", "plc_mqtt_headers", 1536, "PLC_MQTT_HEADERS_FLASH_SIZE")]
HDR = {"mbm": "plc_mbm.h", "mbw": "plc_mbw.h", "tagtype": "plc_tagtype.h", "zigbee": "plc_zigbee.h",
       "will": "plc_mqtt.h", "wifi": "plc_wifi.h", "broker": "plc_mqtt.h", "sub": "plc_mqtt_sub.h", "headers": "plc_mqtt.h"}
FLAGS = ("MQTT", "MQTT_SUB", "MBM", "MBW", "REAL", "ZIGBEE", "WIFI")

def stubs_and_funcs():
    stubs = {"stm32h5xx_hal.h": "#define FLASH_BASE 0x08000000UL\n",
             "plc_modbus_cfg.h": "#include <stdint.h>\nuint16_t crc16_modbus_update(uint16_t, uint8_t);\n",
             "sx_flash.h": "#include <stdint.h>\nvoid sx_flash_read(uint32_t, void *, uint32_t); void sx_flash_write(uint32_t, const void *, uint32_t);\n"
                           "void sx_flash_erase(uint32_t, uint32_t); void sx_flash_unlock(void); void sx_flash_lock(void);\n",
             "plc_retain.h": "static inline void retain_flash_op_begin(void){}\nstatic inline void retain_flash_op_end(void){}\n",
             "plc_wdt.h": "#define plc_wdt_grace(a,b) ((void)0)\n", "splc_log.h": LOGS,
             "plc_tag.h": "#include <stdint.h>\n#define MAX_TAGS 128\nint32_t tag_read(uint16_t);\nvoid tag_write(uint16_t, int32_t);\n",
             "plc_rtc.h": "#include <stdbool.h>\n#include <stdint.h>\nbool plc_rtc_get_epoch(uint32_t *);\n"}
    funcs = ""
    for i, (name, fn, size, macro) in enumerate(MODS):
        h = HDR[name]
        stubs[h] = stubs.get(h, "#include <stdint.h>\n#include <stdbool.h>\n") + \
            "#define %s %dU\nvoid %s_export(uint8_t *); bool %s_import(const uint8_t *);\n" % (macro, size, fn, fn)
        funcs += "void %s_export(uint8_t *o) { memset(o, %d, %d); }\n" % (fn, i + 1, size)
        funcs += "bool %s_import(const uint8_t *in) { got[%d] = in[0] == %d && in[%d] == %d; return true; }\n" % (fn, i, i + 1, size - 1, i + 1)
    stubs["plc_tagtype.h"] += "typedef enum { PLC_TAGTYPE_INT = 0, PLC_TAGTYPE_BOOL = 1, PLC_TAGTYPE_REAL = 2 } plc_tagtype_t;\nplc_tagtype_t plc_tagtype_get(uint16_t);\n"
    stubs["plc_mqtt.h"] += "#define PLC_MQTT_FLASH_SIZE 2048U\n#define PLC_MQTT_DEVICE_NAME_MAX 32U\nvoid plc_mqtt_device_name(char out[33]);\nbool plc_mqtt_will_is_default(void);\n" \
        "void plc_mqtt_outbound_export(uint8_t *); bool plc_mqtt_outbound_import(const uint8_t *, const uint8_t *);\n"
    return stubs, funcs

CFG_C = COMMON_C + r"""
#include "plc_config_flash.h"
#include "splc_flash_define.h"
#if SPLC_TCP_ENABLE
#include "plc_tcp_client.h"
#endif
@ENV@
static uint8_t flash[SPLC_FLASH_CONFIG_SIZE], payload[8192];
static int got[10], out_calls;
static uint8_t *at(uint32_t a) { return flash + (a - SPLC_FLASH_CONFIG_ADDR); }
void sx_flash_read(uint32_t a, void *d, uint32_t n) { memcpy(d, at(a), n); }
void sx_flash_write(uint32_t a, const void *s, uint32_t n) { memcpy(at(a), s, n); }
void sx_flash_erase(uint32_t a, uint32_t n) { memset(at(a), 0xFF, n); }
void sx_flash_unlock(void) {} void sx_flash_lock(void) {}
uint16_t crc16_modbus_update(uint16_t c, uint8_t b) { c ^= b; for (int i = 0; i < 8; i++) c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1; return c; }
bool plc_mqtt_will_is_default(void) { return false; }
void plc_mqtt_outbound_export(uint8_t *o) { memset(o, 0x5A, 2048); }
bool plc_mqtt_outbound_import(const uint8_t *h, const uint8_t *t) { (void)t; out_calls++; got[9] = h[0] == 0x5A && h[2047] == 0x5A; return true; }
@FUNCS@
static int all(void) { for (int i = 0; i < 10; i++) if (!got[i]) return 0; return 1; }

int main(int argc, char **argv)
{
    const char *mode = argc > 2 ? argv[1] : "";
    const char *file = argc > 2 ? argv[2] : "";
#if SPLC_TCP_ENABLE
    if (!strcmp(mode, "save")) {
        static uint8_t im[832]; uint16_t rd[416];
        memset(im, 0, sizeof im);
        im[0] = 0x00; im[1] = 0x21;                  /* block 0: Enable + PayloadMode 2 */
        im[2] = 0x13; im[3] = 0x88;                  /* port 5000 */
        im[20 * 2] = 'A'; im[20 * 2 + 1] = 0;        /* remote_host "A" */
        im[416] = 0x00; im[417] = 0x21; im[418] = 0x1B; im[419] = 0x58;   /* block 1: port 7000 */
        im[416 + 40] = 'B';
        for (int b = 0; b < 2; b++) for (int i = 0; i < 8; i++) { im[b * 416 + 22 + 2 * i] = 0xFF; im[b * 416 + 23 + 2 * i] = 0xFF; }
        CHECK("record max = 7562 (6730 + 832)", SPLC_CONFIG_FLASH_RECORD_MAX_SIZE == 7562 && SPLC_CONFIG_FLASH_RECORD_MAX_SIZE <= SPLC_FLASH_CONFIG_SIZE);
        CHECK("flag 0x0400 is known", (SPLC_CONFIG_FLASH_KNOWN_BITS & 0x0400) == 0x0400 && SPLC_CONFIG_FLASH_BIT_TCP == 0x0400);
        memset(flash, 0xFF, sizeof flash);
        CHECK("tcp image imported", plc_tcp_client_import(im));
        CHECK("save", plc_config_flash_save(7, 3, 0x11223344));
        CHECK("version 3, flags 0x07FF", flash[9] == 3 && flash[10] == 0x07 && flash[11] == 0xFF);
        CHECK("body length 7546", ((flash[12] << 8) | flash[13]) == 7546);
        CHECK("headers at 5194, TCP at 6730", flash[5194] == 9 && flash[6729] == 9 && flash[6730] == 0x00 && flash[6731] == 0x21);
        CHECK("TCP block 1 at 6730 + 416, last byte of the record at 7561", flash[6730 + 416 + 1] == 0x21 && flash[6730 + 416 + 40] == 'B' && flash[7545 + 16] == 0 && flash[7562] == 0xFF);
        plc_tcp_client_init();
        plc_tcp_client_read(0, 416, rd); CHECK("running state cleared", rd[1] == 0);
        plc_config_flash_apply(payload);
        CHECK("every other section restored", all());
        plc_tcp_client_read(0, 416, rd);
        CHECK("TCP restored from Config (port 5000, host 'A', block 1 port 7000)", rd[1] == 5000 && rd[20] == ('A' << 8) && rd[209] == 7000 && rd[208 + 20] == ('B' << 8));
        flash[6730 + 1] = 0x22;                      /* corrupt: PayloadMode 2 -> bits changed; CRC must catch it */
        CHECK("a changed TCP byte invalidates the record", plc_config_flash_check(7, NULL) != PLC_CONFIG_OK);
        flash[6730 + 1] = 0x21;
        FILE *f = fopen(file, "wb"); if (!f) return 2; fwrite(flash, 1, sizeof flash, f); fclose(f);
    }
#else
    if (!strcmp(mode, "load")) {
        FILE *f = fopen(file, "rb"); if (!f) return 2; fread(flash, 1, sizeof flash, f); fclose(f);
        CHECK("record max stays 6730 without TCP", SPLC_CONFIG_FLASH_RECORD_MAX_SIZE == 6730);
        CHECK("flag 0x0400 is still known (a reader steps over it)", (SPLC_CONFIG_FLASH_KNOWN_BITS & 0x0400) == 0x0400);
        CHECK("record with a TCP section is valid", plc_config_flash_check(7, NULL) == PLC_CONFIG_OK);
        plc_config_flash_apply(payload);
        CHECK("every other section restored", all());
    }
#endif
    (void)mode; (void)file;
    printf("\nTOTAL FAIL = %d\n", fail_count);
    return fail_count != 0;
}
"""

def gcc(tmp, name, src, defs, extra):
    exe = os.path.join(tmp, name + ".exe")
    path = os.path.join(tmp, name + ".c")
    open(path, "w").write(src)
    cmd = ["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I" + tmp] + ["-I" + d for d in INC]
    cmd += ["-D%s" % d for d in defs] + [path] + extra + ["-o", exe]
    if subprocess.run(cmd).returncode:
        sys.exit("BUILD FAILED: " + name)
    return exe

def part3(tmp):
    """The same harness as test_mqtt_v3_host.py: every folder of the library on the include path."""
    import glob
    d = os.path.join(tmp, "p3"); os.makedirs(d)
    inc = sorted({os.path.dirname(p) for sub in ("services", "core", "utils", "config", "port", "components")
                  for p in glob.glob(os.path.join(LIB, sub, "**", "*.h"), recursive=True)})
    open(os.path.join(d, "main.c"), "w").write(MQTT_C)
    open(os.path.join(d, "splcopts.h"), "w").write("#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_SUB_ENABLE 0\n#define SPLC_TCP_ENABLE 1\n")
    open(os.path.join(d, "board_tag_define.h"), "w").write("#define MAX_TAGS 256\n")
    open(os.path.join(d, "splc_log.h"), "w").write(LOGS)
    exe = os.path.join(d, "t.exe")
    cmd = ["gcc", "-std=gnu11", "-Wall", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections", "-I" + d] + ["-I" + i for i in inc]
    cmd += [os.path.join(d, "main.c"), os.path.join(SVC, "plc_mqtt", "plc_mqtt.c"), os.path.join(SVC, "plc_http", "plc_http.c"),
            os.path.join(SVC, "plc_tcp_client", "plc_tcp_client.c"), FMT, "-lm", "-o", exe]
    if subprocess.run(cmd).returncode:
        sys.exit("BUILD FAILED: part3")
    return subprocess.run([exe]).returncode

def main():
    rc = 0
    with tempfile.TemporaryDirectory() as tmp:
        stubs, funcs = stubs_and_funcs()
        for n, t in stubs.items():
            open(os.path.join(tmp, n), "w").write(t)
        tcp = os.path.join(SVC, "plc_tcp_client", "plc_tcp_client.c")
        cfg = os.path.join(SVC, "plc_config_flash", "plc_config_flash.c")
        flags = ["SPLC_%s_ENABLE=1" % f for f in FLAGS]

        print("PART 1: plc_tcp_client alone")
        exe = gcc(tmp, "unit", UNIT_C.replace("@ENV@", ENV_C), ["SPLC_TCP_ENABLE=1", "SPLC_MQTT_ENABLE=1"], [tcp, FMT])
        rc |= subprocess.run([exe]).returncode

        print("\nPART 2a: Config record with TCP (save)")
        dump = os.path.join(tmp, "flash.bin")
        src = CFG_C.replace("@FUNCS@", funcs).replace("@ENV@", ENV_C)
        exe = gcc(tmp, "cfg_tcp", src, flags + ["SPLC_TCP_ENABLE=1"], [cfg, tcp, FMT])
        rc |= subprocess.run([exe, "save", dump]).returncode

        print("\nPART 2b: the same record read by a build without TCP (load)")
        exe = gcc(tmp, "cfg_notcp", src, flags, [cfg])
        rc |= subprocess.run([exe, "load", dump]).returncode
        print("\nPART 3: plc_mqtt_commit_write() with a TCP draft (real plc_mqtt.c, plc_http.c, plc_tcp_client.c)")
        rc |= part3(tmp)
    print("\nRESULT:", "FAIL" if rc else "ALL PASS")
    sys.exit(1 if rc else 0)

main()