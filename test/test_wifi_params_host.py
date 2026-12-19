#!/usr/bin/env python3
"""WIFI block per parameter (SPLC_CFG_WIFI_SSID_CHARS / SPLC_CFG_WIFI_PASS_CHARS): compiles the real plc_wifi.c with
several string lengths (fake host ops), checks the layout against layout_formulas.wifi (independent Python), writes
and reads back the full configuration, status / command / scan-table registers, CONNECT, Flash export / import,
ASan/UBSan. Then plc_modbus_cfg.c (via test/layout_modbus_host.c): read-table row, window overlap assert, table 0x0A40
WIFI row ("0 = default" convention).
    python3 test/test_wifi_params_host.py"""
import glob, os, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import layout_formulas as LF

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")
PROFILE = '-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"'

MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_wifi.h"
#define C   ((unsigned)SPLC_WIFI_CFG_RW_REGS)
#define CMD PLC_WIFI_OFF_CMD
#define TBL PLC_WIFI_OFF_TABLE
#define NS  (2u * SPLC_WIFI_SSID_REGS)
#define NP  (2u * SPLC_WIFI_PASS_REGS)

static splc_wifi_config_t g_got; static int g_connects;
static int  op_connect(void *c, const splc_wifi_config_t *cfg) { (void)c; g_got = *cfg; g_connects++; return 0; }
static int  op_disc(void *c) { (void)c; return 0; }
static bool op_status(void *c, splc_wifi_status_t *o) {
    (void)c; memset(o, 0, sizeof(*o)); o->conn_status = 3; o->rssi_dbm = -60; o->ip = 0xC0A80164u;
    for (int i = 0; i < 6; i++) o->mac[i] = (uint8_t)(0x10 + i);
    o->scan_state = 2; o->ap_count = 3; o->error_code = 7; return true; }
static int  op_scan(void *c) { (void)c; return 0; }
static bool op_ap(void *c, uint8_t i, splc_wifi_ap_t *o) {
    (void)c; if (i >= 8) return false; memset(o, 0, sizeof(*o));
    if (i == 0) { strcpy(o->ssid, "ABC"); }
    else { for (int k = 0; k < 32; k++) o->ssid[k] = (char)('a' + (k % 26)); }
    o->rssi_dbm = (int16_t)(-50 - i); o->auth_mode = 3; o->channel = (uint8_t)(6 + i);
    for (int k = 0; k < 6; k++) o->bssid[k] = (uint8_t)(0x20 + k + i); return true; }

static char sch(unsigned i) { return (char)('a' + (i % 26)); }
static char pch(unsigned i) { return (char)('A' + (i % 26)); }

int main(void) {
    splc_wifi_ops_t ops = { NULL, op_connect, op_disc, op_status, op_scan, op_ap };
    printf("LAY %u %u %u %u %u %u %u %u\n", C, (unsigned)CMD, (unsigned)TBL, (unsigned)PLC_WIFI_REGS,
           (unsigned)PLC_WIFI_FLASH_SIZE, (unsigned)sizeof(((splc_wifi_config_t *)0)->ssid),
           (unsigned)sizeof(((splc_wifi_config_t *)0)->password), (unsigned)SPLC_STRIDE_WIFI);
    printf("REG %d\n", (int)splc_wifi_register(&ops));
    uint16_t *w = calloc(C, 2), *r = calloc(PLC_WIFI_REGS, 2), *img_r = calloc(C, 2);
    w[0] = 0x0019u;
    for (unsigned i = 0; i < SPLC_WIFI_SSID_REGS; i++) w[1 + i] = (uint16_t)((sch(2 * i) << 8) | (uint8_t)sch(2 * i + 1));
    for (unsigned i = 0; i < SPLC_WIFI_PASS_REGS; i++) w[1 + SPLC_WIFI_SSID_REGS + i] = (uint16_t)((pch(2 * i) << 8) | (uint8_t)pch(2 * i + 1));
    unsigned ip = 1 + SPLC_WIFI_SSID_REGS + SPLC_WIFI_PASS_REGS;
    w[ip] = 0xC0A8; w[ip + 1] = 0x0164; w[ip + 2] = 0xFFFF; w[ip + 3] = 0xFF00; w[ip + 4] = 0xC0A8; w[ip + 5] = 0x0101; w[ip + 6] = 0x0808; w[ip + 7] = 0x0808;
    printf("WR %d\n", (int)plc_wifi_write(0, (uint16_t)C, w));
    plc_wifi_read(0, (uint16_t)C, r);
    printf("RB %d\n", memcmp(r, w, C * 2u) == 0);
    plc_wifi_read((uint16_t)C, 7, r);
    printf("STAT %u %u %u %u %u %u %u\n", r[0], (unsigned)(uint16_t)r[1], r[2], r[3], r[4], r[5], r[6]);
    plc_wifi_read((uint16_t)CMD, 16, r);
    printf("CMDA"); for (int i = 0; i < 16; i++) printf(" %u", r[i]); printf("\n");
    uint16_t v = 0x1234;
    int g1 = (int)plc_wifi_write((uint16_t)C, 1, &v);
    plc_wifi_read((uint16_t)C, 1, r);
    printf("IGN %d %u\n", g1, r[0]);
    int t0 = (int)plc_wifi_write((uint16_t)TBL, 1, &v);
    int t1 = (int)plc_wifi_write((uint16_t)(TBL - 1), 1, &v);
    uint16_t two[2] = {0, 0};
    int t2 = (int)plc_wifi_write((uint16_t)(TBL - 1), 2, two);
    int t3 = (int)plc_wifi_write((uint16_t)(PLC_WIFI_REGS - 1), 1, &v);
    printf("TBLW %d %d %d %d\n", t0, t1, t2, t3);
    plc_wifi_read((uint16_t)TBL, 2, r);
    printf("E0 %u %u\n", r[0], r[1]);
    plc_wifi_read((uint16_t)(TBL + 22), 16, r);
    int ok = 1; for (unsigned k = 0; k < 16; k++) if (r[k] != (uint16_t)((sch(2 * k) << 8) | (uint8_t)sch(2 * k + 1))) ok = 0;
    printf("E1 %d\n", ok);
    plc_wifi_read((uint16_t)(TBL + 7 * 22 + 16), 2, r);
    printf("E7 %d %u\n", (int)(int16_t)r[0], r[1]);
    plc_wifi_read((uint16_t)(PLC_WIFI_REGS - 1), 1, r);
    printf("LAST %u\n", r[0]);
    plc_wifi_read((uint16_t)PLC_WIFI_REGS, 4, r);        /* past the window: 0 */
    printf("PAST %u\n", r[0] | r[1] | r[2] | r[3]);
    /* CONNECT: the host gets the whole SSID / password */
    plc_wifi_read(0, (uint16_t)C, r);                    /* config as the App last wrote it (status write ignored above) */
    uint16_t cmd = PLC_WIFI_CMD_CONNECT;
    printf("CONN %d\n", (int)plc_wifi_write((uint16_t)CMD, 1, &cmd));
    int sok = (strlen(g_got.ssid) == NS), pok = (strlen(g_got.password) == NP);
    for (unsigned i = 0; i < NS && sok; i++) if (g_got.ssid[i] != sch(i)) sok = 0;
    for (unsigned i = 0; i < NP && pok; i++) if (g_got.password[i] != pch(i)) pok = 0;
    printf("GOT %d %d %d %u %u %u %u %u\n", g_connects, sok, pok, g_got.control_flags, (unsigned)g_got.static_ip,
           (unsigned)g_got.static_subnet, (unsigned)g_got.static_gateway, (unsigned)g_got.static_dns);
    /* Flash image: big-endian register image */
    uint8_t *img = malloc(PLC_WIFI_FLASH_SIZE);
    plc_wifi_export(img);
    printf("IMG %u %u %u %u %u %u\n", img[0], img[1], img[2], img[3], img[PLC_WIFI_FLASH_SIZE - 2], img[PLC_WIFI_FLASH_SIZE - 1]);
    plc_wifi_read(0, (uint16_t)C, img_r);
    splc_wifi_unregister();
    splc_wifi_register(&ops);
    plc_wifi_read(0, (uint16_t)C, r);
    unsigned nz = 0; for (unsigned i = 0; i < C; i++) nz |= r[i];
    printf("WIPE %u\n", nz);
    printf("IMP %d\n", (int)plc_wifi_import(img));
    plc_wifi_read(0, (uint16_t)C, r);
    printf("RT %d\n", memcmp(r, img_r, C * 2u) == 0);
    free(img); free(w); free(r); free(img_r);
    return 0;
}
"""

fails = 0
def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, need {want!r}")

INC = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components", "app", "platforms")
              for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})
CASES = [  # name, SSID chars (None = default), PASS chars, profile?
    ("default", None, None, False), ("wifi-io", None, None, True),
    ("SSID 33 (odd)", 33, None, True), ("PASS 65 (odd)", None, 65, True),
    ("SSID 31 / PASS 63", 31, 63, True), ("SSID 1 / PASS 1", 1, 1, True),
    ("SSID 64 / PASS 128", 64, 128, True), ("SSID 33 / PASS 127", 33, 127, True),
]

def build_wifi(tmp, defs, out):
    return subprocess.run(["gcc", "-std=gnu11", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                           "-I" + tmp, *["-I" + d for d in INC], "-DSPLC_WIFI_ENABLE=1", *defs, os.path.join(tmp, "main.c"),
                           os.path.join(LIB, "services/plc_wifi/plc_wifi.c"), "-o", out], capture_output=True, text=True)

ON = ("MQTT", "MQTT_SUB", "MQTT_TLS_CERT", "TCP", "MBM", "MBW", "REAL", "WIFI", "PULSE", "SYSTAG", "ZIGBEE")

with tempfile.TemporaryDirectory() as tmp:
    def put_file(n, t):
        open(os.path.join(tmp, n), "w").write(t)
    put_file("main.c", MAIN)
    put_file("splcopts.h", "#define SPLC_MQTT_ENABLE 0\n")
    put_file("board_tag_define.h", "#define MAX_TAGS 256\n")
    put_file("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))

    for name, S, P, profile in CASES:
        defs = ([f"-DSPLC_CFG_WIFI_SSID_CHARS={S}"] if S else []) + ([f"-DSPLC_CFG_WIFI_PASS_CHARS={P}"] if P else [])
        if profile:
            defs.append(PROFILE)
        s, p_ = S or 32, P or 64
        r = build_wifi(tmp, defs, os.path.join(tmp, "t"))
        if r.returncode:
            check(name + ": compiles", r.stderr[:1500], ""); continue
        p = subprocess.run([os.path.join(tmp, "t")], capture_output=True, text=True)
        check(name + ": no sanitizer error", p.returncode, 0)
        if p.returncode:
            continue
        d = {l.split()[0]: [int(x) for x in l.split()[1:]] for l in p.stdout.split("\n") if l}
        f = LF.wifi(s, p_)
        check(name + ": cfg / command / table / window / Flash / buffers / stride",
              d["LAY"], [f["cfg"], f["cmd"], f["table"], f["regs"], f["flash"], f["ssid_buf"], f["pass_buf"], f["stride"]])
        check(name + ": registered", d["REG"], [1])
        check(name + ": full-length configuration written and read back identical", (d["WR"], d["RB"]), ([0], [1]))
        check(name + ": status registers (conn, rssi, ip 2, mac 3)", d["STAT"], [3, 65476, 0xC0A8, 0x0164, 0x1011, 0x1213, 0x1415])
        check(name + ": scan state / count / error, command and reserved read 0",
              d["CMDA"], [0, 2, 3, 7] + [0] * 12)
        check(name + ": write on a read-only status register accepted but ignored", d["IGN"], [0, 3])
        check(name + ": scan table: write at / into / last register refused, register before it accepted",
              d["TBLW"], [1, 0, 1, 1])
        check(name + ": scan table entry 0 (ABC)", d["E0"], [0x4142, 0x4300])
        check(name + ": scan table entry 1: 32-character SSID", d["E1"], [1])
        check(name + ": scan table entry 7 rssi and auth<<8|channel", d["E7"], [-57, (3 << 8) | 13])
        check(name + ": last window register reads 0, past the window reads 0", (d["LAST"], d["PAST"]), ([0], [0]))
        check(name + ": CONNECT accepted", d["CONN"], [0])
        check(name + ": host got whole SSID / password, flags, addresses",
              d["GOT"], [1, 1, 1, 0x19, 0xC0A80164, 0xFFFFFF00, 0xC0A80101, 0x08080808])
        check(name + ": Flash image big-endian (control, SSID first reg, last reg)", d["IMG"], [0, 0x19, 0x61, 0x62, 8, 8])
        check(name + ": unregister then register: RAM configuration wiped", d["WIPE"], [0])
        check(name + ": import then read back identical", (d["IMP"], d["RT"]), ([1], [1]))

    # 0 characters must not compile
    for name, defs in (("SSID_CHARS 0", ["-DSPLC_CFG_WIFI_SSID_CHARS=0"]), ("PASS_CHARS 0", ["-DSPLC_CFG_WIFI_PASS_CHARS=0"])):
        r = build_wifi(tmp, defs + [PROFILE], os.path.join(tmp, "x"))
        check(name + ": refused at compile time", r.returncode != 0, True)

    # ---- plc_modbus_cfg.c through the Modbus callbacks (same harness as test_layout_modbus_host.py) ----
    HINC = sorted({os.path.dirname(q) for q in glob.glob(os.path.join(LIB, "**", "*.h"), recursive=True)})
    def harness(extra):
        lines = ["#define SPLC_PLATFORM SPLC_PLATFORM_STM32H5", "#define SPLC_BOARD SPLC_BOARD_WIFI_IO",
                 "#define SPLC_MODBUS_MAX_TRANSPORTS 2", "#define SPLC_LOG_LEVEL 0", "#define SPLC_LOG_COMPILE_FILTER 1"]
        lines += [f"#define SPLC_{n}_ENABLE 1" for n in ON]
        lines += ['#define SPLC_BOARD_PROFILE_H "boards/splc_profile_wifi_io.h"'] + list(extra)
        put_file("splcopts.h", "\n".join(lines) + "\n")
        return subprocess.run(["gcc", "-std=gnu11", "-w", "-no-pie", "-I" + tmp, *["-I" + d for d in HINC],
                               os.path.join(ROOT, "test/layout_modbus_host.c"),
                               "-Wl,--unresolved-symbols=ignore-all", "-o", os.path.join(tmp, "m")],
                              capture_output=True, text=True)
    def run_m(cmds):
        out = subprocess.run([os.path.join(tmp, "m")], input="\n".join(cmds) + "\n", capture_output=True, text=True).stdout
        return [[int(x) for x in l.split()] for l in out.splitlines() if l.strip()]
    def tbl(S, P, rsv):
        e = ([f"#define SPLC_CFG_WIFI_SSID_CHARS {S}"] if S else []) + ([f"#define SPLC_CFG_WIFI_PASS_CHARS {P}"] if P else [])
        return e + ([f"#define SPLC_RSV_WIFI {rsv}"] if rsv else [])

    for name, S, P, rsv in (("defaults", None, None, 0), ("SSID 31 / PASS 63", 31, 63, 0), ("SSID 32 / PASS 65 + RSV", None, 65, 0x100),
                            ("SSID 33 / PASS 64 + RSV", 33, None, 0x100), ("SSID 64 / PASS 128 + RSV", 64, 128, 0x100)):
        r = harness(tbl(S, P, rsv))
        if r.returncode:
            check(f"{name}: harness compiles", r.stderr[:800], ""); continue
        f = LF.wifi(S or 32, P or 64)
        cmds = ["blk 0 0"]
        n_rows_probe = len(run_m(["blk 0 0"]))
        for i in range(15):
            cmds += [f"w6 2640 {i}", "r 2640 13"]
        res = run_m(cmds)
        rows = res[:n_rows_probe]
        check(f"{name}: read table has the WIFI row 0x1300 .. 0x1300+{f['regs'] - 1} (window {f['regs']})",
              any(x[0] == 0x1300 and x[1] == 0x1300 + f["regs"] - 1 for x in rows), True)
        entries = [x for x in res[n_rows_probe:] if len(x) == 14 and x[2] == 7]
        want = [0x1300, 1, f["stride"], 0, (S if S and S != 32 else 0), (P if P and P != 64 else 0), 0, 0, 0, rsv]
        check(f"{name}: table 0x0A40 WIFI row (base, count, stride, max_pins, p0 = SSID, p1 = PASS, p2..p4, rsv)",
              entries[0][4:] if len(entries) == 1 else entries, want)

    # configuration 58 registers gives a 257-register window: it does not fit 256, so RSV is required
    r = harness(tbl(33, None, 0))
    check("SSID 33 without SPLC_RSV_WIFI: refused (window 257 > 256)", (r.returncode != 0, "WIFI window overlaps" in r.stderr), (True, True))
    r = harness(tbl(64, 128, 0))
    check("SSID 64 / PASS 128 without SPLC_RSV_WIFI: refused (window 304 > 256)", (r.returncode != 0, "WIFI window overlaps" in r.stderr), (True, True))

print("KẾT QUẢ:", "OK" if fails == 0 else f"{fails} FAIL")
sys.exit(1 if fails else 0)