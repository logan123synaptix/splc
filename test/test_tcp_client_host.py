#!/usr/bin/env python3
"""Host test of services/plc_tcp_client (step 2): wire layout, RUNNING blocks, validation of import,
and its place in the Config record (section bit 0x0400). No ARM toolchain, needs gcc.

Part 1  the module alone (stubs: plc_tag.h gives MAX_TAGS, splc_log.h).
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
    "simple_plc/services/plc_config_flash", "simple_plc/services/plc_tcp_client", "simple_plc/services/plc_mqtt")]
LOGS = "".join("#define log_%s(t,...) ((void)(t))\n" % n for n in ("debug", "info", "warn", "error"))

COMMON_C = r"""
#include <stdio.h>
#include <string.h>
static int fail_count;
#define CHECK(n, c) do { int ok_ = (c); printf("  %s  %s\n", ok_ ? "PASS" : "FAIL", n); fail_count += !ok_; } while (0)
"""

UNIT_C = COMMON_C + r"""
#include "plc_tcp_client.h"
#include "splc_mqtt_wire.h"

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
             "plc_tag.h": "#define MAX_TAGS 128\n"}
    funcs = ""
    for i, (name, fn, size, macro) in enumerate(MODS):
        h = HDR[name]
        stubs[h] = stubs.get(h, "#include <stdint.h>\n#include <stdbool.h>\n") + \
            "#define %s %dU\nvoid %s_export(uint8_t *); bool %s_import(const uint8_t *);\n" % (macro, size, fn, fn)
        funcs += "void %s_export(uint8_t *o) { memset(o, %d, %d); }\n" % (fn, i + 1, size)
        funcs += "bool %s_import(const uint8_t *in) { got[%d] = in[0] == %d && in[%d] == %d; return true; }\n" % (fn, i, i + 1, size - 1, i + 1)
    stubs["plc_mqtt.h"] += "#define PLC_MQTT_FLASH_SIZE 2048U\nbool plc_mqtt_will_is_default(void);\n" \
        "void plc_mqtt_outbound_export(uint8_t *); bool plc_mqtt_outbound_import(const uint8_t *, const uint8_t *);\n"
    return stubs, funcs

CFG_C = COMMON_C + r"""
#include "plc_config_flash.h"
#include "splc_flash_define.h"
#if SPLC_TCP_ENABLE
#include "plc_tcp_client.h"
#endif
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
        exe = gcc(tmp, "unit", UNIT_C, ["SPLC_TCP_ENABLE=1", "SPLC_MQTT_ENABLE=1"], [tcp])
        rc |= subprocess.run([exe]).returncode

        print("\nPART 2a: Config record with TCP (save)")
        dump = os.path.join(tmp, "flash.bin")
        src = CFG_C.replace("@FUNCS@", funcs)
        exe = gcc(tmp, "cfg_tcp", src, flags + ["SPLC_TCP_ENABLE=1"], [cfg, tcp])
        rc |= subprocess.run([exe, "save", dump]).returncode

        print("\nPART 2b: the same record read by a build without TCP (load)")
        exe = gcc(tmp, "cfg_notcp", src, flags, [cfg])
        rc |= subprocess.run([exe, "load", dump]).returncode
    print("\nRESULT:", "FAIL" if rc else "ALL PASS")
    sys.exit(1 if rc else 0)

main()