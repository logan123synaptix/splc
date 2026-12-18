#!/usr/bin/env python3
"""Timer/Counter block (D2, TIMER/COUNTER) per parameter: compiles the real plc_fb.c with several
SPLC_CFG_TIMER_BLOCKS / SPLC_CFG_COUNTER_BLOCKS pairs, checks window length, Counter offset and Flash
size against layout_formulas.fb (independent Python), writes the last Timer and the first/last Counter,
COMMIT, reads back, Flash round trip (current and legacy image), gap and window-overrun writes refused,
ASan/UBSan.   python3 test/test_fb_params_host.py"""
import glob, os, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import layout_formulas as LF
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")
MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_fb.h"
#include "plc_rule.h"
#include "plc_tag.h"
SPLC_RuleRecord g_rule_table[MAX_RULES];
SPLC_RuleRuntime g_rule_runtime[MAX_RULES];
SPLC_RuleTableInfo g_rule_count;
int32_t tag_read(uint16_t i) { (void)i; return 0; }
SPLC_TagKind tag_get_kind(uint16_t i) { return i < 256 ? TAG_VREG : TAG_NONE; }

#define T PLC_FB_TIMERS
#define C PLC_FB_COUNTERS
#define BR PLC_FB_BLOCK_REGS
static void blk(uint16_t *r, unsigned mode, unsigned hi, unsigned lo, unsigned f6)
{
    memset(r, 0, BR * 2u);
    r[1] = (uint16_t)mode; r[2] = (uint16_t)hi; r[3] = (uint16_t)lo; r[6] = (uint16_t)f6;
}
int main(void)
{
    plc_fb_init();
    printf("LAY %u %u %u %u %u %u\n", T, C, (unsigned)PLC_FB_REG_COUNT, (unsigned)PLC_FB_COUNTER_OFF,
           (unsigned)PLC_FB_FLASH_SIZE, (unsigned)PLC_FB_FLASH_SIZE_V1);
    uint16_t r[BR], v[BR];
    /* last Timer: TON, 1.234.567 ms (0x0012D687), rule_ref 3 */
    blk(r, PLC_FB_TIMER_TON, 0x0012, 0xD687, 3);
    printf("WT %d\n", (int)plc_fb_write((uint16_t)((T - 1) * BR), BR, r));
    /* first and last Counter: CTU preset 5 / CTD preset 9, CV tags 10 / 11 (first == last when C == 1) */
    blk(r, PLC_FB_COUNTER_CTU, 0, 5, 10);
    printf("WC0 %d\n", (int)plc_fb_write((uint16_t)PLC_FB_COUNTER_OFF, BR, r));
    blk(r, PLC_FB_COUNTER_CTD, 0, 9, 11);
    printf("WCL %d\n", (int)plc_fb_write((uint16_t)(PLC_FB_COUNTER_OFF + (C - 1) * BR), BR, r));
    plc_fb_commit_draft();
    plc_fb_read((uint16_t)((T - 1) * BR), BR, v);
    printf("RT %u %u %u %u\n", v[1], v[2], v[3], v[6]);
    plc_fb_read((uint16_t)PLC_FB_COUNTER_OFF, BR, v);
    printf("RC0 %u %u %u\n", v[1], v[3], v[6]);
    plc_fb_read((uint16_t)(PLC_FB_COUNTER_OFF + (C - 1) * BR), BR, v);
    printf("RCL %u %u %u\n", v[1], v[3], v[6]);
    /* a block never written is unused after COMMIT */
    plc_fb_read(0, BR, v);
    printf("RT0 %u\n", T == 1 ? 1u : (unsigned)(v[1] == 0));
    /* gap between the Timer span and the Counter start: reads 0, writes refused, draft untouched */
    unsigned gap = PLC_FB_COUNTER_OFF - PLC_FB_TIMER_SPAN;
    if (gap > 0) {
        uint16_t w = 7;
        plc_fb_read((uint16_t)PLC_FB_TIMER_SPAN, 1, v);
        int g1 = (int)plc_fb_write((uint16_t)PLC_FB_TIMER_SPAN, 1, &w);
        int g2 = (int)plc_fb_write((uint16_t)(PLC_FB_COUNTER_OFF - 1), 1, &w);
        uint16_t two[2] = {1, 1};
        int g3 = (int)plc_fb_write((uint16_t)(PLC_FB_TIMER_SPAN - 1), 2, two);   /* Timer end -> gap */
        int g4 = (int)plc_fb_write((uint16_t)(PLC_FB_COUNTER_OFF - 1), 2, two);  /* gap -> Counter start */
        printf("GAP %u %d %d %d %d\n", gap, g1, g2, g3, g4);
    } else {
        printf("GAP 0 1 1 1 1\n");
    }
    /* the refused writes must not have flagged any block: COMMIT keeps nothing */
    plc_fb_commit_draft();
    plc_fb_read((uint16_t)((T - 1) * BR), BR, v);
    printf("AFTERGAP %u\n", v[1]);
    /* window overrun */
    uint16_t w2[2] = {0, 0};
    printf("OVER %d %d\n", (int)plc_fb_write((uint16_t)PLC_FB_REG_COUNT, 1, w2),
           (int)plc_fb_write((uint16_t)(PLC_FB_REG_COUNT - 1), 2, w2));
    plc_fb_read((uint16_t)PLC_FB_REG_COUNT, 1, v);
    printf("PASTR %u\n", v[0]);
    /* rewrite for the Flash checks (the COMMIT above reset every block) */
    blk(r, PLC_FB_TIMER_TON, 0x0012, 0xD687, 3);
    plc_fb_write((uint16_t)((T - 1) * BR), BR, r);
    blk(r, PLC_FB_COUNTER_CTD, 0, 9, 11);
    plc_fb_write((uint16_t)(PLC_FB_COUNTER_OFF + (C - 1) * BR), BR, r);
    plc_fb_commit_draft();
    const unsigned FS = PLC_FB_FLASH_SIZE, F1 = PLC_FB_FLASH_SIZE_V1;
    uint8_t *img = malloc(FS);
    plc_fb_export(img);
    /* last Timer record at 8*(T-1), last Counter record at 8*T + 8*(C-1) */
    printf("IMGT %u %u %u %u\n", img[8 * (T - 1) + 1], img[8 * (T - 1) + 5], img[8 * (T - 1) + 6], img[8 * (T - 1) + 7]);
    printf("IMGC %u %u %u %u\n", img[8 * T + 8 * (C - 1) + 1], img[8 * T + 8 * (C - 1) + 5], img[8 * T + 8 * (C - 1) + 6],
           img[8 * T + 8 * (C - 1) + 7]);
    plc_fb_clear_all();
    int imp = plc_fb_import(img);
    plc_fb_read((uint16_t)((T - 1) * BR), BR, v);
    unsigned t_mode = v[1], t_ref = v[6];
    plc_fb_read((uint16_t)(PLC_FB_COUNTER_OFF + (C - 1) * BR), BR, v);
    printf("FLASH %d %u %u %u %u\n", imp, t_mode, t_ref, v[1], v[6]);
    /* legacy image: Timers 6 B (no rule_ref), Counters 8 B */
    uint8_t *old = malloc(F1);
    for (unsigned i = 0; i < T; i++) { memcpy(old + 6 * i, img + 8 * i, 6); }
    memcpy(old + 6 * T, img + 8 * T, 8 * C);
    plc_fb_clear_all();
    int imp1 = plc_fb_import_v1(old);
    plc_fb_read((uint16_t)((T - 1) * BR), BR, v);
    t_mode = v[1]; t_ref = v[6];
    plc_fb_read((uint16_t)(PLC_FB_COUNTER_OFF + (C - 1) * BR), BR, v);
    printf("FLASHV1 %d %u %u %u %u\n", imp1, t_mode, t_ref, v[1], v[6]);
    free(old); free(img);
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
CASES = [  # name, (timers, counters), profile?
    ("default", (8, 8), False),
    ("wifi-io", (8, 8), True),
    ("Timer 5 / Counter 8 (gap)", (5, 8), True),
    ("Timer 8 / Counter 3", (8, 3), True),
    ("Timer 1 / Counter 1 (gap)", (1, 1), True),
    ("Timer 9 / Counter 7 (gap)", (9, 7), True),
    ("Timer 12 / Counter 4", (12, 4), True),
]

def build(tmp, defs, out):
    return subprocess.run(["gcc", "-std=gnu11", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                           "-I" + tmp, *["-I" + d for d in inc], *defs, os.path.join(tmp, "main.c"),
                           os.path.join(LIB, "services/plc_fb/plc_fb.c"), "-lm", "-o", out],
                          capture_output=True, text=True)

with tempfile.TemporaryDirectory() as tmp:
    def put_file(n, t): open(os.path.join(tmp, n), "w").write(t)
    put_file("main.c", MAIN)
    put_file("splcopts.h", "#define SPLC_MQTT_ENABLE 0\n")
    put_file("board_tag_define.h", "#define MAX_TAGS 256\n")
    put_file("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))
    for name, (T, C), profile in CASES:
        defs = [f"-DSPLC_CFG_TIMER_BLOCKS={T}", f"-DSPLC_CFG_COUNTER_BLOCKS={C}"]
        if profile:
            defs.append('-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"')
        if name == "default":
            defs = []
        r = build(tmp, defs, os.path.join(tmp, "t"))
        if r.returncode:
            check(name + ": compiles", r.stderr[:1500], ""); continue
        p = subprocess.run([os.path.join(tmp, "t")], capture_output=True, text=True)
        check(name + ": no sanitizer error", p.returncode, 0)
        d = {l.split()[0]: [int(x) for x in l.split()[1:]] for l in p.stdout.split("\n") if l}
        f = LF.fb(T, C)
        check(name + ": Timers / Counters / window / Counter offset / Flash / legacy Flash", d["LAY"],
              [T, C, f["regs"], f["counter_off"], f["flash"], f["flash_v1"]])
        check(name + ": write last Timer, first and last Counter", (d["WT"], d["WC0"], d["WCL"]), ([0], [0], [0]))
        check(name + ": last Timer read back (mode, preset hi/lo word, rule_ref)", d["RT"], [1, 0x12, 0xD687, 3])
        check(name + ": first Counter read back (mode, preset, cv tag)", d["RC0"], [1, 5, 10] if C > 1 else [2, 9, 11])
        check(name + ": last Counter read back", d["RCL"], [2, 9, 11])
        check(name + ": unwritten Timer is unused", d["RT0"], [1])
        gap = f["counter_off"] - f["span"]
        check(name + ": gap size and refused writes (1 reg, 1 reg, across Timer end, across Counter start)",
              d["GAP"], [gap, 1, 1, 1, 1] if gap else [0, 1, 1, 1, 1])
        check(name + ": refused writes flag no block", d["AFTERGAP"], [0])
        check(name + ": write past the window refused, read past gives 0", (d["OVER"], d["PASTR"]), ([1, 1], [0]))
        # record offsets: Timer i at 8*i, Counter j at 8*T + 8*j; mode lo @+1, preset lo byte @+5, tag hi/lo @+6/+7
        check(name + ": Flash image, last Timer record (mode, pt_ms low byte, rule_ref hi/lo)", d["IMGT"], [1, 0x87, 0, 3])
        check(name + ": Flash image, last Counter record (mode, preset low byte, cv tag hi/lo)", d["IMGC"], [2, 9, 0, 11])
        check(name + ": Flash round trip", d["FLASH"], [1, 1, 3, 2, 11])
        check(name + ": legacy Flash image round trip (rule_ref = none)", d["FLASHV1"], [1, 1, 0, 2, 11])
    # Timer + Counter > 16 must not compile (draft mask has 16 bits); 0 blocks neither
    for name, defs in (("Timer 9 + Counter 8 = 17", ["-DSPLC_CFG_TIMER_BLOCKS=9", "-DSPLC_CFG_COUNTER_BLOCKS=8"]),
                       ("Timer 0", ["-DSPLC_CFG_TIMER_BLOCKS=0", "-DSPLC_CFG_COUNTER_BLOCKS=4"])):
        r = build(tmp, defs + ['-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"'], os.path.join(tmp, "x"))
        check(name + ": refused at compile time", r.returncode != 0, True)
print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")