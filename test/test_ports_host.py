#!/usr/bin/env python3
"""RS-485 port table (D2, PORTS) per parameter: compiles the real plc_mbm.c with several
SPLC_CFG_PORTS / SPLC_MBM_PORT_COUNT pairs, checks window/stride/Flash image size against an
independent formula, writes the first and last device port, COMMIT, reads back, Flash round trip,
window overrun, port-field validation, ASan/UBSan.   python3 test/test_ports_host.py"""
import glob, os, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")
MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_mbm.h"
#include "plc_tag.h"
#include "plc_tagtype.h"
#include "modbus_serial.h"
int32_t tag_read(uint16_t i) { (void)i; return 0; }
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
SPLC_TagKind tag_get_kind(uint16_t i) { return i < 256 ? TAG_VREG : TAG_NONE; }
bool plc_tagtype_is_real(uint16_t t) { (void)t; return false; }
bool modbus_rtu_master_init(modbus_rtu_master_t *m, const modbus_serial_port_t *p) { (void)m; (void)p; return true; }
bool modbus_rtu_master_read_fc(modbus_rtu_master_t *m, uint8_t u, uint8_t fc, uint16_t a, uint16_t n, uint32_t t) { (void)m; (void)u; (void)fc; (void)a; (void)n; (void)t; return false; }
bool modbus_rtu_master_write_fc(modbus_rtu_master_t *m, uint8_t u, uint8_t fc, uint16_t a, const uint16_t *v, uint16_t n, uint32_t t) { (void)m; (void)u; (void)fc; (void)a; (void)v; (void)n; (void)t; return false; }
modbus_master_state_t modbus_rtu_master_poll(modbus_rtu_master_t *m) { (void)m; return (modbus_master_state_t)0; }
void modbus_rtu_master_set_min_gap_ms(modbus_rtu_master_t *m, uint16_t g) { (void)m; (void)g; }
bool modbus_rtu_master_is_busy(const modbus_rtu_master_t *m) { (void)m; return false; }
const uint16_t *modbus_rtu_master_regs(const modbus_rtu_master_t *m) { (void)m; return NULL; }
modbus_master_error_t modbus_rtu_master_error(const modbus_rtu_master_t *m) { (void)m; return (modbus_master_error_t)0; }


#define PR 16u
static void rec(uint16_t *r, unsigned port_no, unsigned baud, unsigned parity)
{
    memset(r, 0, PR * 2u);
    r[0] = (uint16_t)(0x0100u | port_no); r[2] = (uint16_t)baud; r[3] = (uint16_t)parity;
    r[4] = (8u << 8) | 1u; r[5] = 200; r[6] = 20; r[7] = 1;
}
int main(void)
{
    plc_mbm_init();
    const unsigned N = PLC_MBM_PORT_MAX, C = SPLC_MBM_PORT_COUNT, T = PLC_MBM_PORT_TABLE_REGS;
    printf("LAY %u %u %u %u %u\n", N, T, PLC_MBM_FLASH_SIZE, (unsigned)PLC_MBM_PORT_ZIGBEE, C);
    uint16_t r[PR], v[PR];
    /* last port the device has */
    rec(r, C, 19200, 2);
    printf("WLAST %d\n", (int)plc_mbm_ports_write((uint16_t)((C - 1) * PR), PR, r));
    printf("VALID %d\n", plc_mbm_validate_draft());
    plc_mbm_commit_draft();
    plc_mbm_ports_read((uint16_t)((C - 1) * PR), PR, v);
    printf("READ %u %u %u\n", v[0] & 0xFF, v[2], v[3]);
    /* port 0 is untouched default (9600) unless C == 1 */
    plc_mbm_ports_read(0, PR, v);
    printf("FIRST %u\n", C == 1 ? v[2] == 19200 : v[2] == 9600);
    /* a record on the wire for a port the device lacks is dropped; last wire record */
    if (N > C) {
        rec(r, N, 4800, 1);
        printf("WLACK %d\n", (int)plc_mbm_ports_write((uint16_t)((N - 1) * PR), PR, r));
        printf("VLACK %d\n", plc_mbm_validate_draft());
        plc_mbm_commit_draft();
        plc_mbm_ports_read((uint16_t)((N - 1) * PR), PR, v);
        printf("RLACK %u\n", v[0] | v[2] | v[3]);
    } else { printf("WLACK 0\nVLACK 1\nRLACK 0\n"); }
    /* window overrun */
    printf("OVER %d %d\n", (int)plc_mbm_ports_write((uint16_t)T, 1, r), (int)plc_mbm_ports_write((uint16_t)(T - 1), 2, r));
    plc_mbm_ports_read((uint16_t)T, 1, v);
    printf("PASTR %u\n", v[0]);
    /* Flash image: exact size, round trip, tail zero */
    const unsigned FS = PLC_MBM_FLASH_SIZE;
    uint8_t *img = malloc(FS);
    plc_mbm_export(img);
    unsigned tail = 0;
    for (unsigned i = (PLC_MBM_REGS + C * PR) * 2u; i < FS; i++) { tail |= img[i]; }
    plc_mbm_clear_all();
    int imp = plc_mbm_import(img);
    plc_mbm_ports_read((uint16_t)((C - 1) * PR), PR, v);
    printf("FLASH %d %u %u %u %u\n", imp, v[0] & 0xFF, v[2], v[3], tail);
    free(img);
    /* the block port field: index C is not a port the device has (no Zigbee build) */
    unsigned b = 0;
    for (unsigned k = 0; k < 2; k++) {
        unsigned port = k == 0 ? C - 1 : C;
        plc_mbm_clear_all();
        uint16_t w;
#define MP(o, x) do { w = (uint16_t)(x); plc_mbm_write((uint16_t)(b + (o)), 1, &w); } while (0)
        MP(0, 1u | (port << 4)); MP(1, (3u << 8) | 1u); MP(3, 16); MP(5, 1000); MP(7, 500);
        MP(8, 0xFFFF); MP(9, 0xFFFF); MP(10, 0xFFFF); MP(11, 1); MP(13, 0xFFFF);
        MP(16, 20); MP(17, 0); MP(18, 3); MP(20, 0x3F80);
        printf("BLK%u %d\n", k, plc_mbm_validate_draft());
        plc_mbm_discard_draft();
    }
    return 0;
}
"""

fails = 0
def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, need {want!r}")

inc = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components", "app")
              for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})
CASES = [  # name, (PORTS, device ports), profile?
    ("default", (4, 1), False),
    ("wifi-io", (4, 1), True),
    ("PORTS 4 / 4 ports", (4, 4), True),
    ("PORTS 1 / 1 port", (1, 1), True),
    ("PORTS 8 / 3 ports", (8, 3), True),
    ("PORTS 15 / 15 ports", (15, 15), True),
    ("PORTS 15 / 1 port", (15, 1), True),
]

def build(tmp, defs, out):
    return subprocess.run(["gcc", "-std=gnu11", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                           "-I" + tmp, *["-I" + d for d in inc], *defs, os.path.join(tmp, "main.c"),
                           os.path.join(LIB, "services/plc_mbm/plc_mbm.c"), "-lm", "-o", out],
                          capture_output=True, text=True)

with tempfile.TemporaryDirectory() as tmp:
    def put_file(n, t): open(os.path.join(tmp, n), "w").write(t)
    put_file("main.c", MAIN)
    put_file("splcopts.h", "#define SPLC_MQTT_ENABLE 0\n#define SPLC_MBM_ENABLE 1\n#define SPLC_MBW_ENABLE 0\n")
    put_file("board_tag_define.h", "#define MAX_TAGS 256\n")
    put_file("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))
    for name, (ports, cnt), profile in CASES:
        defs = [f"-DSPLC_CFG_PORTS={ports}", f"-DSPLC_MBM_PORT_COUNT={cnt}"]
        if profile:
            defs.append('-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"')
        if name == "default":
            defs = [f"-DSPLC_MBM_PORT_COUNT={cnt}"]
        r = build(tmp, defs, os.path.join(tmp, "t"))
        if r.returncode:
            check(name + ": compiles", r.stderr[:1500], ""); continue
        p = subprocess.run([os.path.join(tmp, "t")], capture_output=True, text=True)
        check(name + ": no sanitizer error", p.returncode, 0)
        d = {l.split()[0]: [int(x) for x in l.split()[1:]] for l in p.stdout.split("\n") if l}
        regs = ports * 16                       # independent formula: 16 registers per port record
        check(name + ": PORT_MAX / window / Flash size / Zigbee index / device ports", d["LAY"],
              [ports, regs, (256 + regs) * 2, ports, cnt])
        check(name + ": last device port: write/validate", (d["WLAST"], d["VALID"]), ([0], [1]))
        check(name + ": last device port read back (no, baud, parity)", d["READ"], [cnt, 19200, 2])
        check(name + ": port 0 keeps its value", d["FIRST"], [1])
        check(name + ": record of a port the device lacks is dropped", (d["WLACK"], d["VLACK"], d["RLACK"]), ([0], [1], [0]))
        check(name + ": write past the window refused, read past gives 0", (d["OVER"], d["PASTR"]), ([1, 1], [0]))
        check(name + ": Flash export/import round trip, tail zero", d["FLASH"], [1, cnt, 19200, 2, 0])
        check(name + ": block on port cnt-1 accepted, on port cnt refused", (d["BLK0"], d["BLK1"]), ([1], [0]))
    # PORTS out of 1..15 and device ports > PORTS must not compile
    for name, defs in (("PORTS 16", ["-DSPLC_CFG_PORTS=16", "-DSPLC_MBM_PORT_COUNT=1"]),
                       ("PORTS 0", ["-DSPLC_CFG_PORTS=0", "-DSPLC_MBM_PORT_COUNT=1"]),
                       ("device ports 5 > PORTS 4", ["-DSPLC_CFG_PORTS=4", "-DSPLC_MBM_PORT_COUNT=5"])):
        r = build(tmp, defs + ['-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"'], os.path.join(tmp, "x"))
        check(name + ": refused at compile time", r.returncode != 0, True)
print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)