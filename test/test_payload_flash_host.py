#!/usr/bin/env python3
"""Host test of services/plc_payload_flash (layout v2.2) with a fake Flash. No ARM toolchain."""
import os, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SVC = os.path.join(ROOT, "simple_plc", "services")
STUBS = {
 "splc_flash_define.h": "#define SPLC_FLASH_PAYLOAD_ADDR 0u\n#define SPLC_FLASH_PAYLOAD_SIZE 8192u\n",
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
#include "plc_payload_flash.h"
#include "plc_secure_block.h"
static uint8_t flash[8192], img[8192], got[8192];
static int erases, broken, fail;
void sx_flash_read(uint32_t a, void *d, uint32_t n){ memcpy(d, flash + a, n); }
void sx_flash_write(uint32_t a, const void *s, uint32_t n){ if (!broken) memcpy(flash + a, s, n); }
void sx_flash_erase(uint32_t a, uint32_t n){ erases++; memset(flash + a, 0xFF, n); }
void sx_flash_unlock(void){} void sx_flash_lock(void){}
#define CHECK(n, c) do { int ok = (c); printf("  %s  %s\n", ok ? "PASS" : "FAIL", n); fail += !ok; } while (0)
int main(void)
{
    uint32_t seq, crc, seq2, crc2;
    memset(flash, 0xFF, sizeof flash);
    CHECK("CRC-32/ISO-HDLC check value", plc_secure_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u);
    CHECK("all zero: seq 0, no erase", plc_payload_flash_save(img, 5, &seq, &crc) && !seq && !crc && !erases);
    CHECK("seq 0 loads as EMPTY", plc_payload_flash_load(0, 0, got) == PLC_PAYLOAD_LOAD_EMPTY);
    img[0] = 1; img[8191] = 2;
    CHECK("first save: seq 1", plc_payload_flash_save(img, 0, &seq, &crc) && seq == 1 && erases == 1);
    CHECK("load matches", plc_payload_flash_load(seq, crc, got) == PLC_PAYLOAD_LOAD_OK && !memcmp(img, got, 8192));
    CHECK("unchanged: no erase, same seq", plc_payload_flash_save(img, seq, &seq2, &crc2) && seq2 == seq && crc2 == crc && erases == 1);
    img[512] = 3;
    CHECK("changed: seq + 1", plc_payload_flash_save(img, seq, &seq2, &crc2) && seq2 == 2 && erases == 2);
    CHECK("old Config CRC is rejected", plc_payload_flash_load(seq, crc, got) == PLC_PAYLOAD_LOAD_MISSING);
    img[1] = 4;
    CHECK("seq wraps past 0", plc_payload_flash_save(img, 0xFFFFFFFFu, &seq, &crc) && seq == 1);
    img[2] = 5; broken = 1;
    CHECK("write that does not verify fails", !plc_payload_flash_save(img, 1, &seq, &crc) && !seq && !crc);
    broken = 0;
    CHECK("factory erase", plc_payload_flash_erase());
    printf("\nTOTAL FAIL = %d\n", fail);
    return fail != 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    for n, t in STUBS.items():
        open(os.path.join(tmp, n), "w").write(t)
    open(os.path.join(tmp, "main.c"), "w").write(MAIN)
    exe = os.path.join(tmp, "t.exe")
    cmd = ["gcc", "-std=c11", "-Wall", "-I" + tmp, "-I" + os.path.join(SVC, "plc_payload_flash"),
           "-I" + os.path.join(SVC, "plc_secure"), os.path.join(tmp, "main.c"),
           os.path.join(SVC, "plc_payload_flash", "plc_payload_flash.c"),
           os.path.join(SVC, "plc_secure", "plc_secure_block.c"), "-o", exe]
    if subprocess.run(cmd).returncode:
        sys.exit("BUILD FAILED")
    sys.exit(subprocess.run([exe]).returncode)