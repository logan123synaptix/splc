#!/usr/bin/env python3
"""PULSE block (D2, PULSE_BLOCKS) per parameter: compiles the real plc_pulse.c with several
SPLC_CFG_PULSE_BLOCKS values, checks window length and Flash size against layout_formulas.pulse
(independent Python), writes the first and last block, validate/COMMIT, reads back, decoded view,
Flash export/import round trip, writes that reach the first register past the last block refused,
reads past the last block give 0, invalid draft/image refused, ASan/UBSan.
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

#define P PLC_PULSE_BLOCKS
#define BR PLC_PULSE_BLOCK_REGS
/* Bus block: mode 3, pin 2, channel_count 100, trigger 1 + flags 0x0B, width 7, freq 0x00012345, duty 90/10, tags,
 * colour 0x00AABBCC, trig/done/busy/error tags, reserved 0. `salt` makes the blocks differ. */
static void bus(uint16_t *r, unsigned salt)
{
    memset(r, 0, BR * 2u);
    r[0] = (uint16_t)((3u << 8) | 2u); r[1] = (uint16_t)(100u + salt); r[2] = (uint16_t)((1u << 8) | 0x0Bu);
    r[3] = 7; r[4] = 0x0001; r[5] = 0x2345; r[6] = (uint16_t)((90u << 8) | 10u); r[7] = 21; r[8] = 22;
    r[9] = 0x00AA; r[10] = 0xBBCC; r[11] = 31; r[12] = 32; r[13] = 33; r[14] = 34;
}
int main(void)
{
    plc_pulse_init();
    printf("LAY %u %u %u %u\n", P, (unsigned)PLC_PULSE_REGS, (unsigned)PLC_PULSE_FLASH_SIZE, (unsigned)PLC_PULSE_WINDOW_REGS);
    uint16_t r[BR], v[BR];
    printf("EMPTY %d %d\n", (int)plc_pulse_is_default(), (int)plc_pulse_get(P - 1, NULL));
    uint32_t g0 = plc_pulse_generation();
    bus(r, 0);   printf("W0 %d\n", (int)plc_pulse_write(0, BR, r));
    bus(r, 5);   printf("WL %d\n", (int)plc_pulse_write((uint16_t)((P - 1) * BR), BR, r));
    printf("VAL %d\n", (int)plc_pulse_validate_draft());
    plc_pulse_read((uint16_t)((P - 1) * BR), BR, v);
    printf("BEFORE %u\n", v[1]);                       /* draft is not visible before COMMIT */
    plc_pulse_commit_draft();
    plc_pulse_read((uint16_t)((P - 1) * BR), BR, v);
    printf("RL %u %u %u %u %u\n", v[0], v[1], v[5], v[10], v[14]);
    plc_pulse_read(0, BR, v);
    printf("R0 %u %u\n", v[0], v[1]);
    plc_pulse_cfg_t c;
    int gl = (int)plc_pulse_get((uint8_t)(P - 1), &c);
    printf("GET %d %u %u %u %u %u %u %u %u %u\n", gl, c.mode, c.target_pin, c.channel_count, c.trigger_mode,
           (unsigned)c.active_high, (unsigned)c.chip, (unsigned)c.pwm_freq_hz, c.duty_max, (unsigned)c.default_color_rgb);
    printf("GEN %d\n", (int)(plc_pulse_generation() != g0));
    printf("OOR %d\n", (int)plc_pulse_get((uint8_t)P, NULL));        /* block == P does not exist */
    /* a block never written stays empty (needs P >= 3) */
    printf("MID %d\n", P >= 3 ? (int)plc_pulse_get(1, NULL) : 0);
    /* past the last block: reads 0 up to the end of the documented window, writes refused, draft untouched */
    uint16_t w = 7, two[2] = {1, 1};
    plc_pulse_read((uint16_t)PLC_PULSE_REGS, BR, v);
    unsigned nz = 0; for (unsigned i = 0; i < BR; i++) { nz |= v[i]; }
    plc_pulse_read((uint16_t)(PLC_PULSE_WINDOW_REGS - 1), 1, v);
    printf("PAST %u %u\n", nz, v[0]);
    uint32_t g1 = plc_pulse_generation();
    int o1 = (int)plc_pulse_write((uint16_t)PLC_PULSE_REGS, 1, &w);
    int o2 = (int)plc_pulse_write((uint16_t)(PLC_PULSE_REGS - 1), 2, two);   /* last register + first past the end */
    int o3 = (int)plc_pulse_write((uint16_t)(PLC_PULSE_WINDOW_REGS - 1), 1, &w);
    plc_pulse_commit_draft();
    plc_pulse_read((uint16_t)(PLC_PULSE_REGS - 1), 1, v);
    printf("OVER %d %d %d %u %d\n", o1, o2, o3, v[0], (int)(plc_pulse_generation() != g1));
    /* an invalid draft (mode 4) fails validation; discard drops it and the running block stays */
    bus(r, 9); r[0] = (uint16_t)((4u << 8) | 2u);
    plc_pulse_write((uint16_t)((P - 1) * BR), BR, r);
    int vbad = (int)plc_pulse_validate_draft();
    plc_pulse_discard_draft();
    plc_pulse_read((uint16_t)((P - 1) * BR), BR, v);
    printf("BAD %d %u %d\n", vbad, v[1], (int)plc_pulse_validate_draft());
    /* Flash: export, clear, import */
    uint8_t *img = malloc(PLC_PULSE_FLASH_SIZE);
    plc_pulse_export(img);
    const unsigned lo = 32u * (P - 1);
    printf("IMG %u %u %u %u\n", img[lo], img[lo + 1], img[lo + 2], img[lo + 3]);   /* reg0 hi/lo, reg1 hi/lo */
    plc_pulse_clear_all();
    printf("CLR %d\n", (int)plc_pulse_is_default());
    int imp = (int)plc_pulse_import(img);
    plc_pulse_read((uint16_t)((P - 1) * BR), BR, v);
    plc_pulse_read(0, BR, r);
    printf("FLASH %d %u %u %u\n", imp, v[1], v[10], r[1]);
    /* an image whose last block has a bad mode is refused and applies nothing */
    uint8_t *bad = malloc(PLC_PULSE_FLASH_SIZE);
    memcpy(bad, img, PLC_PULSE_FLASH_SIZE);
    bad[lo] = 4;
    plc_pulse_clear_all();
    int imp2 = (int)plc_pulse_import(bad);
    printf("FLASHBAD %d %d\n", imp2, (int)plc_pulse_is_default());
    free(bad); free(img);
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
CASES = [  # name, PULSE_BLOCKS (None = board default), profile?
    ("default", None, False),
    ("wifi-io", None, True),
    ("1 block", 1, True),
    ("2 blocks", 2, True),
    ("3 blocks", 3, True),
    ("5 blocks", 5, True),
    ("7 blocks", 7, True),
    ("8 blocks", 8, True),
]

def build(tmp, defs, out):
    return subprocess.run(["gcc", "-std=gnu11", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                           "-I" + tmp, *["-I" + d for d in inc], "-DSPLC_PULSE_ENABLE=1", *defs, os.path.join(tmp, "main.c"),
                           os.path.join(LIB, "services/plc_pulse/plc_pulse.c"), "-lm", "-o", out],
                          capture_output=True, text=True)

with tempfile.TemporaryDirectory() as tmp:
    def put_file(n, t): open(os.path.join(tmp, n), "w").write(t)
    put_file("main.c", MAIN)
    put_file("splcopts.h", "#define SPLC_MQTT_ENABLE 0\n")
    put_file("board_tag_define.h", "#define MAX_TAGS 256\n")
    put_file("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))
    for name, P, profile in CASES:
        defs = ([f"-DSPLC_CFG_PULSE_BLOCKS={P}"] if P else [])
        if profile:
            defs.append('-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"')
        want_p = P or 8
        r = build(tmp, defs, os.path.join(tmp, "t"))
        if r.returncode:
            check(name + ": compiles", r.stderr[:1500], ""); continue
        p = subprocess.run([os.path.join(tmp, "t")], capture_output=True, text=True)
        check(name + ": no sanitizer error", p.returncode, 0)
        if p.returncode:
            continue                       # crashed (sanitizer / assert): the output is incomplete
        d = {l.split()[0]: [int(x) for x in l.split()[1:]] for l in p.stdout.split("\n") if l}
        f = LF.pulse(want_p)
        check(name + ": blocks / registers / Flash / window", d["LAY"], [want_p, f["regs"], f["flash"], f["window"]])
        check(name + ": empty at boot (is_default, last block unused)", d["EMPTY"], [1, 0])
        check(name + ": write first and last block, draft validates", (d["W0"], d["WL"], d["VAL"]), ([0], [0], [1]))
        check(name + ": draft not visible before COMMIT", d["BEFORE"], [0])
        check(name + ": last block read back (reg0, count, freq lo, colour lo, error tag)", d["RL"], [0x0302, 105, 0x2345, 0xBBCC, 34])
        check(name + ": first block read back (the last one when there is a single block)", d["R0"], [0x0302, 105 if want_p == 1 else 100])
        check(name + ": decoded last block (mode, pin, count, trigger, active_high, chip, freq, duty_max, colour)",
              d["GET"], [1, 3, 2, 105, 1, 1, 1, 0x12345, 90, 0xAABBCC])
        check(name + ": generation moved on COMMIT", d["GEN"], [1])
        check(name + ": block == PULSE_BLOCKS does not exist", d["OOR"], [0])
        check(name + ": a block never written stays empty", d["MID"], [0])
        check(name + ": reads past the last block are 0 (to the end of the 256-register window)", d["PAST"], [0, 0])
        check(name + ": writes reaching past the last block refused, nothing changes",
              d["OVER"], [1, 1, 1, 0, 0])
        check(name + ": invalid draft refused by validate, discard keeps the running block", d["BAD"], [0, 105, 1])
        check(name + ": Flash image, last block record (reg0 hi/lo, reg1 hi/lo)", d["IMG"], [3, 2, 0, 105])
        check(name + ": clear_all empties every block", d["CLR"], [1])
        check(name + ": Flash round trip (ok, count, colour lo, first block count)", d["FLASH"], [1, 105, 0xBBCC, 105 if want_p == 1 else 100])
        check(name + ": image with a bad mode refused, nothing applied", d["FLASHBAD"], [0, 1])
    # 0 and more than 8 blocks must not compile (8-bit draft mask)
    for name, defs in (("PULSE_BLOCKS 0", ["-DSPLC_CFG_PULSE_BLOCKS=0"]), ("PULSE_BLOCKS 9", ["-DSPLC_CFG_PULSE_BLOCKS=9"])):
        r = build(tmp, defs + ['-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"'], os.path.join(tmp, "x"))
        check(name + ": refused at compile time", r.returncode != 0, True)

print("KẾT QUẢ:", "OK" if fails == 0 else f"{fails} FAIL")
sys.exit(1 if fails else 0)