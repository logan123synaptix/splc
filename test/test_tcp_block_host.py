#!/usr/bin/env python3
"""TCP client block count (D2, TCP_BLOCKS): compiles the real plc_tcp_client.c with 1, 2, 3 and 8
blocks, checks stride / window / Flash image size against the independent formula in
layout_formulas.py, writes the first and the last block, COMMIT, reads back, Flash export/import,
window overrun, ASan/UBSan.   python3 test/test_tcp_blocks_host.py"""
import pathlib, subprocess, sys, tempfile
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from layout_formulas import tcp

LIB = pathlib.Path(__file__).resolve().parent.parent / "simple_plc"
INC = [LIB / p for p in ("config", "services/plc_tcp_client", "services/plc_mqtt", "utils/mqtt_fmt")]
SRC = [LIB / "services/plc_tcp_client/plc_tcp_client.c", LIB / "utils/mqtt_fmt/splc_mqtt_fmt.c"]
STUBS = {
    "splcopts.h": "#define SPLC_TCP_ENABLE 1\n#define SPLC_MQTT_ENABLE 1\n",
    "splc_log.h": "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")),
    "plc_tag.h": "#include <stdint.h>\n#define MAX_TAGS 128\nint32_t tag_read(uint16_t);\nvoid tag_write(uint16_t, int32_t);\n",
    "plc_rtc.h": "#include <stdbool.h>\n#include <stdint.h>\nbool plc_rtc_get_epoch(uint32_t *);\n",
    "plc_tagtype.h": "#include <stdint.h>\ntypedef enum { PLC_TAGTYPE_INT, PLC_TAGTYPE_BOOL, PLC_TAGTYPE_REAL } plc_tagtype_t;\n"
                     "plc_tagtype_t plc_tagtype_get(uint16_t);\n",
}
MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_tcp_client.h"
#include "plc_tagtype.h"
#include "plc_tag.h"
int32_t tag_read(uint16_t i) { return 2500 + i; }
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
plc_tagtype_t plc_tagtype_get(uint16_t i) { (void)i; return PLC_TAGTYPE_INT; }
bool plc_rtc_get_epoch(uint32_t *e) { *e = 1; return true; }
void plc_mqtt_device_name(char out[33]) { strcpy(out, "dev"); }
static void put(uint16_t *r, const char *s)
{
    for (size_t i = 0; s[i]; i++) r[i / 2] |= (uint16_t)((uint8_t)s[i] << ((i & 1) ? 0 : 8));
}
#define S ((unsigned)SPLC_TCP_BLOCK_REGS)
static void mk(uint16_t *b, uint16_t port)
{
    memset(b, 0, S * 2u);
    b[SPLC_TCP_OFF_CONTROL] = SPLC_TCP_CTRL_ENABLE_BIT | SPLC_TCP_CTRL_TRIGGER_BIT | (2 << SPLC_TCP_CTRL_PAYLOAD_SHIFT);
    b[SPLC_TCP_OFF_REMOTE_PORT] = port; b[SPLC_TCP_OFF_INTERVAL] = 1; b[SPLC_TCP_OFF_RECONNECT_DELAY] = 1;
    for (int i = SPLC_TCP_OFF_TRIG_TAG; i <= SPLC_TCP_OFF_ERROR_TAG; i++) b[i] = SPLC_TCP_TAG_NONE;
    b[SPLC_TCP_OFF_TAG_COUNT] = 1;
    for (int i = 0; i < SPLC_TCP_MAX_TAGS; i++) b[SPLC_TCP_OFF_TAG_INDICES + i] = (uint16_t)(i < 1 ? 1 : SPLC_TCP_TAG_NONE);
    put(&b[SPLC_TCP_OFF_REMOTE_HOST], "host");
    put(&b[SPLC_TCP_OFF_TEMPLATE], "{val1}");
}
int main(void)
{
    const unsigned B = PLC_TCP_BLOCKS;
    uint16_t *a = malloc(S * 2u), *z = malloc(S * 2u), *rd = malloc(S * 2u);
    plc_tcp_client_init();
    printf("LAY %u %u %u %u %u\n", B, S, PLC_TCP_REGS, (unsigned)PLC_TCP_FLASH_SIZE, (unsigned)PLC_TCP_BASE);
    mk(a, 5000); mk(z, 6000);
    printf("WFIRST %d\n", (int)plc_tcp_client_write(0, S, a));
    printf("WLAST %d\n", (int)plc_tcp_client_write((uint16_t)((B - 1) * S), S, z));
    printf("VALID %d\n", plc_tcp_client_validate_draft());
    plc_tcp_client_commit_draft();
    printf("ACTIVE %u\n", plc_tcp_client_active_count());
    int ok1 = (B == 1u) || (plc_tcp_client_read(0, S, rd) && !memcmp(rd, a, S * 2u));   /* B == 1: first == last, z overwrote a */
    int ok2 = plc_tcp_client_read((uint16_t)((B - 1) * S), S, rd) && !memcmp(rd, z, S * 2u);
    printf("READ %d %d\n", ok1, ok2);
    /* window overrun: the write is refused; a read past the window does not succeed */
    printf("OVER %d %d\n", (int)plc_tcp_client_write((uint16_t)(B * S), 1, a), (int)plc_tcp_client_write((uint16_t)(B * S - 1), 2, a));
    printf("PASTR %d\n", (int)plc_tcp_client_read((uint16_t)(B * S), 1, rd));
    /* Flash image: exact size so ASan sees any overrun */
    uint8_t *img = malloc(PLC_TCP_FLASH_SIZE);
    plc_tcp_client_export(img);
    plc_tcp_client_clear_all();
    int imp = plc_tcp_client_import(img);
    ok1 = (B == 1u) || (plc_tcp_client_read(0, S, rd) && !memcmp(rd, a, S * 2u));   /* B == 1: first == last, z overwrote a */
    ok2 = plc_tcp_client_read((uint16_t)((B - 1) * S), S, rd) && !memcmp(rd, z, S * 2u);
    printf("FLASH %d %d %d\n", imp, ok1, ok2);
    free(img); free(a); free(z); free(rd);
    return 0;
}
"""
fails = 0

def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, need {want!r}")

with tempfile.TemporaryDirectory() as tmp:
    d = pathlib.Path(tmp)
    for n, t in STUBS.items():
        (d / n).write_text(t)
    (d / "main.c").write_text(MAIN)
    CASES = [("1 block", 1, {}), ("2 blocks (default)", 2, {}), ("3 blocks", 3, {}), ("8 blocks", 8, {}),
             ("3 blocks, 13 tags", 3, {"TCP_TAGS": 13}), ("8 blocks, host 64", 8, {"TCP_HOST_CHARS": 64})]
    for name, B, extra in CASES:
        cfg = dict(extra, TCP_BLOCKS=B)
        r = subprocess.run(["gcc", "-std=gnu11", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                            f"-I{d}", *[f"-I{i}" for i in INC], *[f"-DSPLC_CFG_{k}={v}" for k, v in cfg.items()],
                            str(d / "main.c"), *map(str, SRC), "-o", str(d / "t")], capture_output=True, text=True)
        if r.returncode:
            check(name + ": compiles", r.stderr[:1500], ""); continue
        p = subprocess.run([str(d / "t")], capture_output=True, text=True)
        check(name + ": no sanitizer error", p.returncode, 0)
        if p.returncode: print(p.stderr[:700])
        o = {l.split()[0]: [int(x) for x in l.split()[1:]] for l in p.stdout.splitlines() if l}
        S, _ = tcp(extra.get("TCP_TAGS", 8), extra.get("TCP_HOST_CHARS", 63), 15, 31, 255)   # independent formula
        check(name + ": blocks / stride / registers / Flash bytes / base", o["LAY"], [B, S, B * S, B * S * 2, 0x3C00])
        check(name + ": write first and last block", (o["WFIRST"], o["WLAST"], o["VALID"]), ([0], [0], [1]))
        check(name + ": active blocks after COMMIT", o["ACTIVE"], [min(B, 2)])
        check(name + ": first and last block read back identical", o["READ"], [1, 1])
        check(name + ": write past the window refused (BAD_ADDRESS = 1)", o["OVER"], [1, 1])
        check(name + ": read past the window not served", o["PASTR"], [0])
        check(name + ": Flash export/import round trip", o["FLASH"], [1, 1, 1])
print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)