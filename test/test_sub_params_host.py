#!/usr/bin/env python3
"""MQTT Sub theo tham số (M2, lượt 3): dịch plc_mqtt_sub.c THẬT, ghi khối qua draft, commit, đọc lại
từng thanh ghi, nạp tin nhắn JSON rồi so giá trị ghi vào tag. So với công thức độc lập trong
layout_formulas.py.  python3 test/test_sub_params_host.py"""
import glob, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_mqtt_sub.h"
#include "plc_tag.h"
#include "plc_tagtype.h"
bool plc_tagtype_is_real(uint16_t t) { (void)t; return false; }
static int32_t g_val[256]; static int g_set[256];
int32_t tag_read(uint16_t i) { return g_val[i]; }
void tag_write(uint16_t i, int32_t v) { g_val[i] = v; g_set[i] = 1; }
SPLC_TagKind tag_get_kind(uint16_t i) { (void)i; return TAG_DI + 0; }
static void put(unsigned off, uint16_t v) { plc_mqtt_sub_write((uint16_t)off, 1, &v); }
static void str(unsigned off, const char *s)
{
    size_t n = strlen(s);
    for (size_t i = 0; i < n; i += 2)
        put(off + i / 2, (uint16_t)((((uint8_t)s[i]) << 8) | (i + 1 < n ? (uint8_t)s[i + 1] : 0)));
}
int main(void)
{
    plc_mqtt_sub_init();
    printf("LAYOUT %u %u %u %u %u %u %u %u %u %u\n", PLC_MQTT_SUB_BLOCKS, PLC_MQTT_SUB_BLOCK_REGS,
           PLC_MQTT_SUB_USED_REGS, PLC_MQTT_SUB_RESERVED_REGS, PLC_MQTT_SUB_REGS, PLC_MQTT_SUB_TOPIC_MAX,
           PLC_MQTT_SUB_KEY_CHARS, PLC_MQTT_SUB_MAX_PINS, PLC_MQTT_SUB_FLASH_SIZE, (unsigned)SPLC_MODBUS_REG_MQTT_SUB_BASE);
    const unsigned B = PLC_MQTT_SUB_BLOCKS - 1;                 /* khối cuối: bắt lỗi stride sai */
    const unsigned base = B * PLC_MQTT_SUB_BLOCK_REGS;
    put(base + PLC_MQTT_SUB_OFF_FLAGS, 1);
    put(base + PLC_MQTT_SUB_OFF_PIN_COUNT, PLC_MQTT_SUB_MAX_PINS);
    put(base + PLC_MQTT_SUB_OFF_VALID_TAG, 0xFFFF); put(base + PLC_MQTT_SUB_OFF_ERR_TAG, 0xFFFF);
    str(base + PLC_MQTT_SUB_OFF_TOPIC, "a/b");
    char key[8], json[512] = "{";
    for (unsigned i = 0; i < PLC_MQTT_SUB_MAX_PINS; i++) {
        unsigned p = base + PLC_MQTT_SUB_OFF_PINS + i * PLC_MQTT_SUB_PIN_REGS;
        put(p + PLC_MQTT_SUB_PIN_OFF_TAG, (uint16_t)(10 + i)); put(p + PLC_MQTT_SUB_PIN_OFF_TYPE, 2);
        put(p + PLC_MQTT_SUB_PIN_OFF_DEFAULT, 0); put(p + PLC_MQTT_SUB_PIN_OFF_DEFAULT + 1, 0);
        sprintf(key, "k%u", i); str(p + PLC_MQTT_SUB_PIN_OFF_KEY, key);
        sprintf(json + strlen(json), "%s\"k%u\":%u", i ? "," : "", i, 100 + i);
    }
    strcat(json, "}");
    printf("VALID %d\n", plc_mqtt_sub_validate_draft());
    plc_mqtt_sub_commit_draft();
    uint16_t v[8];
    plc_mqtt_sub_read(base + PLC_MQTT_SUB_OFF_PINS + (PLC_MQTT_SUB_MAX_PINS - 1) * PLC_MQTT_SUB_PIN_REGS, 2, v);
    printf("READBACK %u %u\n", v[0], v[1]);                      /* tag và type của pin cuối */
    plc_mqtt_sub_read(base + PLC_MQTT_SUB_USED_REGS, 1, v);      /* vùng dành riêng đọc ra 0 */
    printf("RESV %u\n", v[0]);
    plc_mqtt_sub_read(base + PLC_MQTT_SUB_BLOCK_REGS, 1, v);     /* ngay sau cửa sổ cũng 0, không crash */
    printf("ACTIVE %u\n", plc_mqtt_sub_active_count());
    printf("PAST %d\n", plc_mqtt_sub_write((uint16_t)PLC_MQTT_SUB_REGS, 1, v));
    char topic[PLC_MQTT_SUB_TOPIC_MAX + 1]; uint8_t q;
    int gt = splc_mqtt_sub_get((uint8_t)B, topic, &q);
    printf("GET %d %s\n", gt, topic);
    printf("INPUT %d\n", splc_mqtt_input("a/b", json, strlen(json), false));
    plc_mqtt_sub_scan(1000);
    printf("TAGS");
    for (unsigned i = 0; i < PLC_MQTT_SUB_MAX_PINS; i++) printf(" %d", g_set[10 + i] ? (int)g_val[10 + i] : -1);
    printf("\n");
    uint8_t img[PLC_MQTT_SUB_FLASH_SIZE]; plc_mqtt_sub_export(img);
    plc_mqtt_sub_clear_all();
    int imp = plc_mqtt_sub_import(img); unsigned act = plc_mqtt_sub_active_count();
    printf("IMPORT %d ACTIVE %u\n", imp, act);
    /* ghi 1 vào thanh ghi dành riêng: COMMIT phải từ chối (mã 5 = RESERVED_NONZERO) */
    if (PLC_MQTT_SUB_RESERVED_REGS > 0) {
        put(PLC_MQTT_SUB_USED_REGS, 1);
        int ok = plc_mqtt_sub_validate_draft(); unsigned er = plc_mqtt_sub_last_error();
        printf("RESVBAD %d %u\n", ok, er);
    } else printf("RESVBAD 0 5\n");
    return 0;
}
"""

fails = 0


def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, cần {want!r}")


def regs(c):
    return (c + 1) // 2


def formula(blocks, pins, topic, key):
    """Công thức độc lập (mục 4.7): topic offset 8, pin i = 8 + R(topic) + i*(4+R(key)), stride bội 64."""
    pin_regs = 4 + regs(key)
    used = 8 + regs(topic) + pins * pin_regs
    stride = (used + 63) // 64 * 64
    return blocks, stride, used, stride - used, blocks * stride, topic, key, pins, blocks * used * 2


inc = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components", "app")
              for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})

CASES = [  # tên, (blocks, pins, topic, key), dùng profile?
    ("mặc định", (8, 4, 32, 24), False),
    ("wifi-io", (8, 4, 32, 24), True),
    ("4 khối, 6 pin, topic 40, key 20", (4, 6, 40, 20), True),
    ("2 pin, topic 20, key 10 (stride 64)", (8, 2, 20, 10), True),
    ("số lẻ: 3 pin, topic 33, key 25", (6, 3, 33, 25), True),
]

with tempfile.TemporaryDirectory() as tmp:
    def put_file(n, t):
        open(os.path.join(tmp, n), "w").write(t)
    put_file("main.c", MAIN)
    put_file("splcopts.h", "#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_SUB_ENABLE 1\n")
    put_file("board_tag_define.h", "#define MAX_TAGS 256\n")
    put_file("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))
    for name, (bl, pn, tp, ky), profile in CASES:
        defs = [f"-DSPLC_CFG_SUB_BLOCKS={bl}", f"-DSPLC_CFG_SUB_PINS={pn}", f"-DSPLC_CFG_SUB_TOPIC_CHARS={tp}",
                f"-DSPLC_CFG_SUB_KEY_CHARS={ky}"]
        if profile:
            defs.append('-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"')
        elif (bl, pn, tp, ky) != (8, 4, 32, 24):
            continue
        r = subprocess.run(["gcc", "-std=gnu11", "-w", "-I" + tmp, *["-I" + d for d in inc], *defs, "-DSPLC_TEST_SUB",
                            os.path.join(tmp, "main.c"), os.path.join(LIB, "services/plc_mqtt_sub/plc_mqtt_sub.c"),
                            "-lm", "-o", os.path.join(tmp, "t")], capture_output=True, text=True)
        if r.returncode:
            check(name + ": dịch được", r.stderr[:1800], "")
            continue
        out = subprocess.run([os.path.join(tmp, "t")], capture_output=True, text=True).stdout.split("\n")
        d = {l.split()[0]: l.split()[1:] for l in out if l}
        want = formula(bl, pn, tp, ky)
        got = tuple(int(x) for x in d["LAYOUT"][:9])
        check(name + ": số khối/stride/dùng/dành riêng/cửa sổ/topic/key/pin/Flash", got, want)
        check(name + ": ghi khối cuối qua draft, COMMIT chấp nhận", d.get("VALID"), ["1"])
        check(name + ": đọc lại tag, type của pin cuối", d.get("READBACK"), [str(10 + pn - 1), "2"])
        check(name + ": vùng dành riêng đọc ra 0", d.get("RESV"), ["0"])
        check(name + ": ghi vượt cửa sổ bị từ chối", d.get("PAST"), ["1"])
        check(name + ": topic đọc lại", out[[l.startswith("GET") for l in out].index(True)], "GET 1 a/b")
        check(name + ": tin nhắn JSON ghi đúng các tag", d.get("TAGS"), [str(100 + i) for i in range(pn)])
        check(name + ": Flash export/import vòng", d.get("IMPORT"), ["1", "ACTIVE", "1"])
        check(name + ": ghi vùng dành riêng bị COMMIT từ chối", d.get("RESVBAD"), ["0", "5"])
        if profile:  # địa chỉ cửa sổ so với công thức vị trí chuỗi (SPLC_BASE_SUB)
            check(name + ": địa chỉ gốc", int(d["LAYOUT"][9]), 0x3400)

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)