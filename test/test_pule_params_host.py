#!/usr/bin/env python3
"""PULSE blocks (D2, PULSE_BLOCKS) per parameter: compiles the real plc_pulse.c with several
SPLC_CFG_PULSE_BLOCKS values and checks block count, register span, window, Flash image size and the
Rule-record EXT size against layout_formulas.pulse (independent Python). Writes the last block, COMMIT,
reads back, refuses writes that reach past the last block, Flash round trip, invalid image applies nothing,
ASan/UBSan. 0 or more than 8 blocks (8-bit draft mask) must not compile.
  python3 test/test_pulse_params_host.py"""
import glob, os, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import layout_formulas as LF
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")
MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_pulse.h"
#include "splc_flash_sizes.h"

#define P PLC_PULSE_BLOCKS
#define BR PLC_PULSE_BLOCK_REGS
int main(void)
{
    plc_pulse_init();
    printf("LAY %u %u %u %u %u %u\n", (unsigned)P, (unsigned)PLC_PULSE_REGS, (unsigned)PLC_PULSE_WINDOW_REGS,
           (unsigned)PLC_PULSE_FLASH_SIZE, (unsigned)SPLC_FSZ_PULSE, (unsigned)SPLC_COUNT_PULSE);
    printf("DEF %d\n", (int)plc_pulse_is_default());
    uint16_t r[BR], v[BR + 4];
    memset(r, 0, sizeof(r));
    r[0] = (1u << 8) | 3u;  r[3] = 1234; r[4] = 0x0001; r[5] = 0x86A0; r[11] = 7; r[14] = 9;   /* PWM, pin 3 */
    printf("WL %d\n", (int)plc_pulse_write((uint16_t)((P - 1) * BR), BR, r));
    printf("VAL %d\n", (int)plc_pulse_validate_draft());
    plc_pulse_commit_draft();
    plc_pulse_read((uint16_t)((P - 1) * BR), BR, v);
    printf("RL %u %u %u %u %u %u\n", v[0], v[3], v[4], v[5], v[11], v[14]);
    plc_pulse_read(0, BR, v);
    printf("R0 %u\n", P == 1 ? 1u : (unsigned)(v[0] == 0 && v[3] == 0));
    printf("DEF2 %d\n", (int)plc_pulse_is_default());
    /* past the last block: read gives 0 up to the end of the window, writes are refused and change nothing */
    uint16_t two[2] = {5, 5};
    int o1 = (int)plc_pulse_write((uint16_t)PLC_PULSE_REGS, 1, two);
    int o2 = (int)plc_pulse_write((uint16_t)(PLC_PULSE_REGS - 1), 2, two);
    int o3 = (int)plc_pulse_write((uint16_t)(PLC_PULSE_WINDOW_REGS - 1), 1, two);
    printf("OVER %d %d %d\n", o1, o2, o3);
    plc_pulse_commit_draft();
    plc_pulse_read((uint16_t)(PLC_PULSE_REGS - 2), 4, v);
    printf("EDGE %u %u %u %u\n", v[0], v[1], v[2], v[3]);
    uint16_t *big = calloc(PLC_PULSE_WINDOW_REGS, 2);
    memset(big, 0xFF, PLC_PULSE_WINDOW_REGS * 2u);
    plc_pulse_read((uint16_t)PLC_PULSE_REGS, (uint16_t)(PLC_PULSE_WINDOW_REGS - PLC_PULSE_REGS), big);
    unsigned nz = 0;
    for (unsigned i = 0; i < PLC_PULSE_WINDOW_REGS - PLC_PULSE_REGS; i++) { nz += big[i] != 0; }
    printf("PAST %u\n", nz);
    free(big);
    /* draft that fails COMMIT rules */
    uint16_t bad = (9u << 8);
    plc_pulse_write(0, 1, &bad);
    printf("VALBAD %d\n", (int)plc_pulse_validate_draft());
    plc_pulse_discard_draft();
    /* Flash image: exact-size buffer so ASan catches any overrun */
    const unsigned FS = PLC_PULSE_FLASH_SIZE;
    uint8_t *img = malloc(FS);
    plc_pulse_export(img);
    const unsigned lb = 32u * (P - 1);
    printf("IMG %u %u %u %u %u\n", img[lb], img[lb + 1], img[lb + 6], img[lb + 7], img[FS - 1]);
    plc_pulse_clear_all();
    printf("DEF3 %d\n", (int)plc_pulse_is_default());
    printf("IMP %d\n", (int)plc_pulse_import(img));
    plc_pulse_read((uint16_t)((P - 1) * BR), 1, v);
    printf("FLASH %u\n", v[0]);
    /* invalid image (block 0 mode 9, last block changed): nothing applied */
    uint8_t *badimg = malloc(FS);
    memcpy(badimg, img, FS);
    badimg[lb] = 2; badimg[lb + 1] = 1;
    badimg[0] = 9; badimg[1] = 0;
    printf("IMPBAD %d\n", (int)plc_pulse_import(badimg));
    plc_pulse_read((uint16_t)((P - 1) * BR), 1, v);
    printf("KEPT %u\n", v[0]);
    free(badimg); free(img);
    plc_pulse_clear();
    printf("CLR %d\n", (int)plc_pulse_is_default());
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
CASES = [("default", 8, False), ("wifi-io", 8, True), ("4 blocks", 4, True), ("2 blocks", 2, True),
         ("7 blocks", 7, True), ("1 block", 1, True)]

def build(tmp, defs, out):
    return subprocess.run(["gcc", "-std=gnu11", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                           "-I" + tmp, *["-I" + d for d in inc], *defs, os.path.join(tmp, "main.c"),
                           os.path.join(LIB, "services/plc_pulse/plc_pulse.c"), "-o", out],
                          capture_output=True, text=True)

PROFILE = '-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"'
with tempfile.TemporaryDirectory() as tmp:
    def put_file(n, t): open(os.path.join(tmp, n), "w").write(t)
    put_file("main.c", MAIN)
    put_file("splcopts.h", "#define SPLC_PULSE_ENABLE 1\n")
    put_file("board_tag_define.h", "#define MAX_TAGS 256\n")
    put_file("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))
    for name, P, profile in CASES:
        defs = ([PROFILE] if profile else []) + ([] if name == "default" else [f"-DSPLC_CFG_PULSE_BLOCKS={P}"])
        r = build(tmp, defs, os.path.join(tmp, "t"))
        if r.returncode:
            check(name + ": compiles", r.stderr[:1500], ""); continue
        p = subprocess.run([os.path.join(tmp, "t")], capture_output=True, text=True)
        check(name + ": no sanitizer error", p.returncode, 0)
        d = {l.split()[0]: [int(x) for x in l.split()[1:]] for l in p.stdout.split("\n") if l}
        f = LF.pulse(P)
        check(name + ": blocks / registers / window / Flash / SPLC_FSZ_PULSE / layout-table count", d["LAY"],
              [P, f["regs"], f["window"], f["flash"], f["flash"], P])
        check(name + ": Rule-record EXT size = 4 + Flash image (formula)", f["ext"], 4 + d["LAY"][3])
        check(name + ": starts empty, write to the last block ACKs, COMMIT rules pass", (d["DEF"], d["WL"], d["VAL"]), ([1], [0], [1]))
        check(name + ": last block read back (reg 0, 3, 4, 5, 11, 14)", d["RL"], [(1 << 8) | 3, 1234, 1, 0x86A0, 7, 9])
        check(name + ": unwritten block 0 stays empty", d["R0"], [1])
        check(name + ": not empty after COMMIT", d["DEF2"], [0])
        check(name + ": writes past the last block refused (first past, crossing the end, end of window)", d["OVER"], [1, 1, 1])
        check(name + ": refused writes change nothing (read across the end)", d["EDGE"], [9, 0, 0, 0])
        check(name + ": window above the last block reads 0", d["PAST"], [0])
        check(name + ": invalid draft fails validate", d["VALBAD"], [0])
        # image: block i at 32*i, reg 0 big-endian at +0/+1, reg 3 at +6/+7
        check(name + ": Flash image, last block (reg 0 hi/lo, reg 3 hi/lo, last byte)", d["IMG"], [1, 3, 4, 0xD2, 0])
        check(name + ": clear_all empties", d["DEF3"], [1])
        check(name + ": Flash round trip", (d["IMP"], d["FLASH"]), ([1], [259]))
        check(name + ": invalid image refused, nothing applied", (d["IMPBAD"], d["KEPT"]), ([0], [259]))
        check(name + ": clear empties", d["CLR"], [1])
    # 0 blocks, and more than 8 (draft mask is 8 bits), must not compile
    for name, n in (("0 blocks", 0), ("9 blocks", 9), ("16 blocks", 16)):
        r = build(tmp, [PROFILE, f"-DSPLC_CFG_PULSE_BLOCKS={n}"], os.path.join(tmp, "x"))
        check(name + ": refused at compile time", r.returncode != 0, True)
print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")