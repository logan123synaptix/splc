#!/usr/bin/env python3
"""Host test of services/plc_payload_flash (layout v2.2) with a fake Flash. No ARM toolchain.

The REAL plc_payload_flash.c is built for several (TMPL_BYTES, PUB_SLOTS, Payload sectors) sets: the image is
SLOTS x TMPL_BYTES and may span several sectors. Each set runs the same checks (zero image, save, load,
unchanged, changed, wrong CRC, seq wrap, failed verify, factory erase) with markers in the first and last byte
of the image. A set whose image does not fit the region must NOT compile (compile-time assert).

  python3 test/test_payload_flash_host.py        exit 0 = all PASS
"""
import os, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")
SVC = os.path.join(LIB, "services")
SECTOR = 8192
STUBS = {
 "sx_flash.h": """#include <stdint.h>
void sx_flash_read(uint32_t, void *, uint32_t); void sx_flash_write(uint32_t, const void *, uint32_t);
void sx_flash_erase(uint32_t, uint32_t); void sx_flash_unlock(void); void sx_flash_lock(void);\n""",
 "plc_retain.h": "static inline void retain_flash_op_begin(void){}\nstatic inline void retain_flash_op_end(void){}\n",
 "plc_wdt.h": "#define plc_wdt_grace(a,b) ((void)0)\n",
 "splc_log.h": "#define log_warn(t,...) ((void)(t))\n#define log_info(t,...) ((void)(t))\n",
}
MAIN = r"""
#include <stdio.h>
#include <string.h>
#include "splc_flash_define.h"
#include "plc_payload_flash.h"
#include "plc_secure_block.h"
#define IMG PLC_PAYLOAD_FLASH_IMAGE_SIZE
static uint8_t flash[SPLC_FLASH_PAYLOAD_SIZE], img[IMG], got[IMG];
static int erases, broken, fail;
static uint32_t last_erase_len;
void sx_flash_read(uint32_t a, void *d, uint32_t n){ memcpy(d, flash + a, n); }
void sx_flash_write(uint32_t a, const void *s, uint32_t n){ if (!broken) memcpy(flash + a, s, n); }
void sx_flash_erase(uint32_t a, uint32_t n){ erases++; last_erase_len = n; memset(flash + a, 0xFF, n); }
void sx_flash_unlock(void){} void sx_flash_lock(void){}
#define CHECK(n, c) do { int ok = (c); printf("  %s  %s\n", ok ? "PASS" : "FAIL", n); fail += !ok; } while (0)
int main(void)
{
    uint32_t seq, crc, seq2, crc2;
    printf("IMAGE %u REGION %u\n", (unsigned)IMG, (unsigned)SPLC_FLASH_PAYLOAD_SIZE);
    memset(flash, 0xFF, sizeof flash);
    CHECK("CRC-32/ISO-HDLC check value", plc_secure_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u);
    CHECK("all zero: seq 0, no erase", plc_payload_flash_save(img, 5, &seq, &crc) && !seq && !crc && !erases);
    CHECK("seq 0 loads as EMPTY", plc_payload_flash_load(0, 0, got) == PLC_PAYLOAD_LOAD_EMPTY);
    img[0] = 1; img[IMG - 1] = 2;
    CHECK("first save: seq 1, whole region erased", plc_payload_flash_save(img, 0, &seq, &crc) && seq == 1 && erases == 1 && last_erase_len == SPLC_FLASH_PAYLOAD_SIZE);
    CHECK("load matches (first and last byte of the image)", plc_payload_flash_load(seq, crc, got) == PLC_PAYLOAD_LOAD_OK && !memcmp(img, got, IMG) && got[IMG - 1] == 2);
    CHECK("unchanged: no erase, same seq", plc_payload_flash_save(img, seq, &seq2, &crc2) && seq2 == seq && crc2 == crc && erases == 1);
    img[IMG / 2] = 3;
    CHECK("changed: seq + 1", plc_payload_flash_save(img, seq, &seq2, &crc2) && seq2 == 2 && erases == 2);
    CHECK("old Config CRC is rejected", plc_payload_flash_load(seq, crc, got) == PLC_PAYLOAD_LOAD_MISSING);
    img[1] = 4;
    CHECK("seq wraps past 0", plc_payload_flash_save(img, 0xFFFFFFFFu, &seq, &crc) && seq == 1);
    img[IMG - 2] = 5; broken = 1;
    CHECK("write that does not verify fails", !plc_payload_flash_save(img, 1, &seq, &crc) && !seq && !crc);
    broken = 0;
    CHECK("factory erase", plc_payload_flash_erase());
    printf("\nTOTAL FAIL = %d\n", fail);
    return fail != 0;
}
"""
# (TMPL_BYTES, PUB_SLOTS, Payload sectors, must compile)
CASES = ((512, 16, 1, True),    # wifi-io: 8192 B, one sector
         (256, 16, 1, True),    # 4096 B in one sector
         (1024, 16, 2, True),   # 16384 B, two sectors
         (2048, 16, 4, True),   # 32768 B, four sectors
         (512, 20, 2, True),    # 10240 B: the image ends in the middle of the second sector
         (1024, 16, 1, False),  # 16384 B in one 8 KB sector: compile-time assert
         (512, 16, 1, True))
fails = 0
def check(name, ok, info=""):
    global fails
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else info)

inc = [os.path.join(SVC, "plc_payload_flash"), os.path.join(SVC, "plc_secure"), os.path.join(LIB, "config")]
with tempfile.TemporaryDirectory() as tmp:
    def put(n, t): open(os.path.join(tmp, n), "w").write(t)
    for n, t in STUBS.items(): put(n, t)
    put("main.c", MAIN)
    for tmpl, slots, sect, ok_build in CASES:
        tag = f"TMPL_BYTES={tmpl} SLOTS={slots} sectors={sect}"
        # Fake splc_flash_define.h: region = sectors x 8 KB, address 0.
        put("splc_flash_define.h", f"#define SPLC_FLASH_PAYLOAD_ADDR 0u\n#define SPLC_FLASH_PAYLOAD_SIZE {sect * SECTOR}u\n")
        exe = os.path.join(tmp, "t.exe")
        if os.path.exists(exe): os.remove(exe)
        cmd = ["gcc", "-std=c11", "-Wall", "-Werror", "-I" + tmp, *["-I" + d for d in inc],
               f"-DSPLC_CFG_TMPL_BYTES={tmpl}", f"-DSPLC_CFG_PUB_SLOTS={slots}",
               os.path.join(tmp, "main.c"), os.path.join(SVC, "plc_payload_flash", "plc_payload_flash.c"),
               os.path.join(SVC, "plc_secure", "plc_secure_block.c"), "-o", exe]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if not ok_build:
            check(tag + ": image larger than the region does NOT compile", r.returncode != 0 and "must fit the Payload region" in r.stderr, r.stderr[:300])
            continue
        if r.returncode:
            check(tag + ": builds", False, r.stderr[:600]); continue
        run = subprocess.run([exe], capture_output=True, text=True)
        want = f"IMAGE {tmpl * slots} REGION {sect * SECTOR}"
        check(tag + ": image size = slots x TMPL_BYTES", run.stdout.splitlines()[0] == want, run.stdout.splitlines()[0])
        check(tag + ": all checks PASS", run.returncode == 0 and "FAIL  " not in run.stdout and "TOTAL FAIL = 0" in run.stdout, run.stdout[-400:])
print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)