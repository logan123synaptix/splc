#!/usr/bin/env python3
"""
test_plc_retain_host.py - HOST test (no board) of services/plc_retain/plc_retain.c, flash layout v2.

What it does
  * Compiles the REAL plc_retain.c (and reads the REAL splc_flash_define.h) into a shared library
    with gcc, plus a tiny C glue file that only forwards the Flash / tag / tick calls to Python.
  * The Flash itself (one 8 KB sector, erase-to-0xFF, 16-byte quad-word programming, no write
    over a non-blank quad-word) and every check are written in Python, so the page format is
    verified independently of the C code (own CRC-16/MODBUS, own page builder/parser).

NOT a board test and NOT an ARM build: a PASS here shows the retain LOGIC is right against a
simulated Flash. It says nothing about HAL timing, the PVD interrupt, linker placement or the
real sx_flash driver. ASSUMPTION: nmbs_crc_calc() returns the CRC byte-swapped (RTU wire order),
as nanoMODBUS does; plc_retain.c swaps it back. The glue reproduces that.

Checks
  [1] layout constants taken from the real header (256 KB chip, 1/1/1) and the retain address
  [2] first boot on blank Flash: nothing erased, tags stay 0
  [3] 130 saves with reboots in between: every reboot restores the last saved values, exactly 2
      compactions, the PVD reserve pages stay blank, the newest page parses with the Python parser
  [4] garbage in the sector: erased at boot, tags 0
  [5] PVD emergency write: uses the reserve pages, never erases, value restored after reboot
  [6] newest page corrupted (power cut): the previous valid page wins
  [7] a page built by THIS script (not by the C code) is restored; a half-programmed next page is
      skipped (next write goes to the page after it)
  [8] retain_service(): no write before the period, no write when nothing changed, one write
      after the period when a value changed; retain_has_unsaved_changes()
  [9] no illegal Flash access in any test (outside the sector, not 16-byte aligned, programming a
      non-blank quad-word, erase of anything but the retain sector)

Requires: Python 3.8+, gcc (or set CC=...). Windows: MinGW-w64 gcc works.

Run (from the repo root, the folder that holds test/ and simple_plc/; one command per block):

    python3 test/test_plc_retain_host.py

Other file locations (e.g. a folder that holds the files to check before they are committed):

    python3 test/test_plc_retain_host.py --retain-dir <dir with plc_retain.c/.h> --define-dir <dir with splc_flash_define.h>

Exit code 0 = all PASS, 1 = a FAIL, 2 = could not build (no gcc): nothing was tested.
"""
import argparse
import ctypes
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

try:
    sys.stdout.reconfigure(encoding="utf-8")
except Exception:
    pass

SECTOR = 0x2000
FLASH_BASE = 0x08000000
EXPECT_RETAIN_BASE_256 = 0x08036000
REL_RETAIN = "simple_plc/services/plc_retain"
REL_DEFINE = "simple_plc/platforms/stm32/stm32h5/flash_define"

# ---------------------------------------------------------------------------- C glue
GLUE_C = r'''
#include <stdint.h>
#include <stdbool.h>
#include "stubs.h"
#include "plc_retain.h"
#include "splc_flash_define.h"

typedef void     (*read_cb)(uint32_t addr, uint8_t *buf, uint32_t n);
typedef int      (*write_cb)(uint32_t addr, const uint8_t *buf, uint32_t n);
typedef void     (*erase_cb)(uint32_t addr, uint32_t n);
typedef int32_t  (*tagr_cb)(uint16_t idx);
typedef void     (*tagw_cb)(uint16_t idx, int32_t v);

static read_cb g_r; static write_cb g_w; static erase_cb g_e; static tagr_cb g_tr; static tagw_cb g_tw;
static uint32_t g_tick;

void glue_set(read_cb r, write_cb w, erase_cb e, tagr_cb tr, tagw_cb tw) { g_r = r; g_w = w; g_e = e; g_tr = tr; g_tw = tw; }
void glue_set_tick(uint32_t t) { g_tick = t; }
uint32_t glue_retain_base(void)   { return SPLC_FLASH_RETAIN_BASE_ADDR; }
uint32_t glue_page_size(void)     { return SPLC_RETAIN_PAGE_SIZE; }
uint32_t glue_pages(void)         { return SPLC_RETAIN_PAGES_PER_SECTOR; }
uint32_t glue_main_pages(void)    { return SPLC_RETAIN_MAIN_PAGES; }
uint32_t glue_period_ms(void)     { return RETAIN_SNAPSHOT_PERIOD_MS; }
uint32_t glue_rule_a(void)        { return SPLC_FLASH_RULE_TABLE_A_ADDR; }
uint32_t glue_rule_b(void)        { return SPLC_FLASH_RULE_TABLE_B_ADDR; }
uint32_t glue_payload(void)       { return SPLC_FLASH_PAYLOAD_ADDR; }
uint32_t glue_payload_bak(void)   { return SPLC_FLASH_PAYLOAD_BACKUP_ADDR; }
uint32_t glue_cert(void)          { return SPLC_FLASH_CERT_ADDR; }

/* ---- the externals plc_retain.c calls (see the stub headers) ---- */
uint32_t sx_get_tick_ms(void) { return g_tick; }
void sx_flash_read(uint32_t a, void *d, uint32_t n) { g_r(a, (uint8_t *)d, n); }
bool sx_flash_write(uint32_t a, const void *d, uint32_t n) { return g_w(a, (const uint8_t *)d, n) != 0; }
bool sx_flash_write_quiet(uint32_t a, const void *d, uint32_t n) { return g_w(a, (const uint8_t *)d, n) != 0; }
void sx_flash_unlock(void) {}
void sx_flash_lock(void) {}
void sx_flash_erase(uint32_t a, uint32_t n) { g_e(a, n); }
void plc_wdt_grace(int ch, uint32_t ms) { (void)ch; (void)ms; }
uint16_t nmbs_crc_calc(const uint8_t *d, uint32_t n, void *x)
{
    (void)x;
    uint16_t c = 0xFFFF;
    for (uint32_t i = 0; i < n; i++) {
        c ^= d[i];
        for (int b = 0; b < 8; b++) c = (c & 1) ? (uint16_t)((c >> 1) ^ 0xA001) : (uint16_t)(c >> 1);
    }
    return (uint16_t)((c << 8) | (c >> 8));   /* wire order, like nanoMODBUS */
}
uint16_t tag_vreg_retain_base_index(void) { return 100; }
int32_t  tag_read(uint16_t i) { return g_tr(i); }
void     tag_write(uint16_t i, int32_t v) { g_tw(i, v); }
int      tag_get_kind(uint16_t i) { return (i >= 100 && i < 132) ? TAG_VREG_RETAIN : 0; }
'''

STUBS_H = r'''
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
uint32_t sx_get_tick_ms(void);
void sx_flash_read(uint32_t a, void *d, uint32_t n);
bool sx_flash_write(uint32_t a, const void *d, uint32_t n);
bool sx_flash_write_quiet(uint32_t a, const void *d, uint32_t n);
void sx_flash_unlock(void);
void sx_flash_lock(void);
void sx_flash_erase(uint32_t a, uint32_t n);
#define PLC_WDT_CH_PLC 0
void plc_wdt_grace(int ch, uint32_t ms);
uint16_t nmbs_crc_calc(const uint8_t *d, uint32_t n, void *x);
#define MAX_TAGS 256
#define TAG_VREG_RETAIN 7
uint16_t tag_vreg_retain_base_index(void);
int32_t tag_read(uint16_t i);
void tag_write(uint16_t i, int32_t v);
int tag_get_kind(uint16_t i);
#define log_info(t, ...)  ((void)(t))
#define log_error(t, ...) ((void)(t))
#define log_debug(t, ...) ((void)(t))
'''

PLATFORM_CONFIG_H = r'''
#pragma once
#define STM32H5_PLATFORM 1
#define SPLC_FLASH_SIZE_KB 256
#define SPLC_FLASH_STORE_RULE_NUM 1
#define SPLC_FLASH_STORE_PAYLOAD_NUM 1
#define SPLC_FLASH_STORE_RETAIN_NUM 1
#define MAX_RULES 100
#define SPLC_MQTT_ENABLE 1
#define SPLC_MBM_ENABLE 0
#define SPLC_REAL_ENABLE 0
#define SPLC_MQTT_SUB_ENABLE 1
#define SPLC_MBW_ENABLE 0
#define SPLC_ZIGBEE_ENABLE 0
#define SPLC_PULSE_ENABLE 1
'''

OPT_H = r'''
#pragma once
#define RETAIN_SNAPSHOT_PERIOD_MS (10U * 60U * 1000U)
#define RETAIN_EMERGENCY_MIN_INTERVAL_MS 0U
#define SPLC_WDG_FLASH_GRACE_MS 3000U
'''

# ---------------------------------------------------------------------------- build
def build(retain_dir, define_dir, workdir):
    w = Path(workdir)
    for f in (Path(retain_dir) / "plc_retain.c", Path(retain_dir) / "plc_retain.h",
              Path(define_dir) / "splc_flash_define.h"):
        if not f.is_file():
            print("MISSING FILE: %s\nUse --retain-dir / --define-dir (see the header of this script). "
                  "Nothing was tested." % f)
            sys.exit(2)
    (w / "stubs.h").write_text(STUBS_H)
    for h in ("sx_flash.h", "sx_time.h", "plc_wdt.h", "splc_nmbs.h", "plc_tag.h", "splc_log.h"):
        (w / h).write_text('#include "stubs.h"\n')
    (w / "sx_platform_config.h").write_text(PLATFORM_CONFIG_H)
    (w / "stm32h5xx_hal.h").write_text("#define FLASH_BASE 0x08000000UL\n")
    (w / "splc_opt.h").write_text(OPT_H)
    (w / "glue.c").write_text(GLUE_C)
    ext = {"win32": ".dll", "darwin": ".dylib"}.get(sys.platform, ".so")
    out = w / ("libretain" + ext)
    cc = os.environ.get("CC", "gcc")
    if shutil.which(cc) is None:
        print("SKIP: host C compiler '%s' not found in PATH (set CC=... to another gcc/clang). "
              "arm-none-eabi-gcc cannot be used: it builds ARM code, not a library for this PC. "
              "Nothing was tested." % cc)
        sys.exit(2)
    inc = ["-I", str(w), "-I", str(retain_dir), "-I", str(define_dir)]
    pic = [] if sys.platform == "win32" else ["-fPIC"]
    o_retain, o_glue = w / "plc_retain.o", w / "glue.o"

    def run(step, cmd):
        """Run one build step; on failure print everything and stop."""
        r = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
        if r.returncode == 0:
            return
        print("BUILD FAILED at step '%s' (exit code %s)\ncompiler: %s\ncommand: %s\n"
              "--- stdout ---\n%s\n--- stderr ---\n%s" % (step, r.returncode, shutil.which(cc), " ".join(cmd),
                                                           r.stdout, r.stderr))
        if not (r.stdout or r.stderr):
            # silent failure: run the same step verbosely to see where the compiler stops
            v = subprocess.run(cmd + ["-v"], capture_output=True, text=True, errors="replace")
            tail = (v.stdout + v.stderr).strip().splitlines()[-40:]
            print("The compiler printed nothing. The same step with -v (exit code %s), last lines:\n%s"
                  % (v.returncode, "\n".join(tail)))
        sys.exit(1)

    run("gcc --version", [cc, "--version"])
    run("compile glue.c", [cc, "-c", "-std=gnu11", "-O1", "-Wall"] + pic + inc + [str(w / "glue.c"), "-o", str(o_glue)])
    run("compile plc_retain.c", [cc, "-c", "-std=gnu11", "-O1", "-Wall"] + pic + inc +
        [str(Path(retain_dir) / "plc_retain.c"), "-o", str(o_retain)])
    run("link shared library", [cc, "-shared", str(o_retain), str(o_glue), "-o", str(out)])
    if not out.is_file():
        print("BUILD FAILED: the link step reported success but %s does not exist" % out)
        sys.exit(1)
    return out

# ---------------------------------------------------------------------------- Python model
def crc16_modbus(data):
    c = 0xFFFF
    for b in data:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return c

PAGE_FMT = 0xA5
TAG_COUNT = 32

def build_page(seq, vals, page_size):
    raw = bytearray(page_size)
    struct.pack_into(">I", raw, 0, seq)
    raw[4] = PAGE_FMT
    raw[5] = TAG_COUNT
    for i, v in enumerate(vals):
        struct.pack_into(">i", raw, 8 + 4 * i, v)
    struct.pack_into(">H", raw, 6, crc16_modbus(bytes(raw)))
    return bytes(raw)

def parse_page(raw, page_size):
    """-> (seq, [values]) for a valid page, else None."""
    if len(raw) != page_size or raw[4] != PAGE_FMT or raw[5] > TAG_COUNT:
        return None
    z = bytearray(raw)
    stored = struct.unpack_from(">H", z, 6)[0]
    z[6] = z[7] = 0
    if stored != crc16_modbus(bytes(z)):
        return None
    if any(raw[8 + 4 * TAG_COUNT:]):          # padding is written as 0
        return None
    return (struct.unpack_from(">I", raw, 0)[0],
            [struct.unpack_from(">i", raw, 8 + 4 * i)[0] for i in range(raw[5])])

class Board:
    """One fresh copy of the library + a simulated retain sector."""
    RD = ctypes.CFUNCTYPE(None, ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint8), ctypes.c_uint32)
    WR = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint8), ctypes.c_uint32)
    ER = ctypes.CFUNCTYPE(None, ctypes.c_uint32, ctypes.c_uint32)
    TR = ctypes.CFUNCTYPE(ctypes.c_int32, ctypes.c_uint16)
    TW = ctypes.CFUNCTYPE(None, ctypes.c_uint16, ctypes.c_int32)
    _n = 0

    def __init__(self, libpath):
        Board._n += 1
        copy = Path(libpath).with_name("inst%d%s" % (Board._n, Path(libpath).suffix))
        shutil.copyfile(libpath, copy)          # own copy = own C statics (a fresh "power-on")
        self.lib = ctypes.CDLL(str(copy))
        for n in ("retain_snapshot_write", "retain_has_unsaved_changes"):
            getattr(self.lib, n).restype = ctypes.c_bool
        for n in ("glue_retain_base", "glue_page_size", "glue_pages", "glue_main_pages", "glue_period_ms",
                  "glue_rule_a", "glue_rule_b", "glue_payload", "glue_payload_bak", "glue_cert"):
            getattr(self.lib, n).restype = ctypes.c_uint32
        self.base = self.lib.glue_retain_base()
        self.page = self.lib.glue_page_size()
        self.pages = self.lib.glue_pages()
        self.main_pages = self.lib.glue_main_pages()
        self.period = self.lib.glue_period_ms()
        self.flash = bytearray(b"\xFF" * SECTOR)
        self.tags = {}
        self.erases = 0
        self.programs = []          # (offset, length) of every successful program call
        self.errors = []            # illegal Flash access, recorded by the callbacks
        self._cb = (self.RD(self._read), self.WR(self._write), self.ER(self._erase),
                    self.TR(lambda i: self.tags.get(i, 0)), self.TW(self._tagw))
        self.lib.glue_set(*self._cb)
        self.tick(0)

    # --- simulated Flash ---
    def _read(self, addr, buf, n):
        off = addr - self.base
        if off < 0 or off + n > SECTOR:
            self.errors.append("read outside the retain sector: 0x%08X+%d" % (addr, n))
            data = b"\xFF" * n
        else:
            data = bytes(self.flash[off:off + n])
        ctypes.memmove(buf, data, n)

    def _write(self, addr, buf, n):
        off = addr - self.base
        if off < 0 or off + n > SECTOR:
            self.errors.append("program outside the retain sector: 0x%08X+%d" % (addr, n))
            return 0
        if addr % 16 or n % 16:
            self.errors.append("program not 16-byte aligned: 0x%08X+%d" % (addr, n))
            return 0
        data = bytes(ctypes.string_at(buf, n))
        for q in range(0, n, 16):                # a quad-word is programmed once between erases
            if any(b != 0xFF for b in self.flash[off + q:off + q + 16]):
                self.errors.append("program over a non-blank quad-word at 0x%08X" % (addr + q))
                return 0
        self.flash[off:off + n] = data
        self.programs.append((off, n))
        return 1

    def _erase(self, addr, n):
        if addr != self.base or n != SECTOR:
            self.errors.append("erase of something other than the retain sector: 0x%08X+%d" % (addr, n))
            return
        self.flash[:] = b"\xFF" * SECTOR
        self.erases += 1

    def _tagw(self, idx, v):
        self.tags[idx] = v

    # --- helpers ---
    def tick(self, ms):
        self.lib.glue_set_tick(ms)

    def set_vals(self, k):
        for i in range(TAG_COUNT):
            self.tags[100 + i] = k * 1000 + i - 5

    def vals(self):
        return [self.tags.get(100 + i, 0) for i in range(TAG_COUNT)]

    def expect(self, k):
        return [k * 1000 + i - 5 for i in range(TAG_COUNT)]

    def reboot(self):
        """Power cycle: tags back to 0 (RAM), then the boot-time restore."""
        for i in range(TAG_COUNT):
            self.tags[100 + i] = 0
        self.lib.retain_store_restore()

    def page_raw(self, n):
        return bytes(self.flash[n * self.page:(n + 1) * self.page])

    def valid_pages(self):
        out = []
        for n in range(self.pages):
            p = parse_page(self.page_raw(n), self.page)
            if p:
                out.append((n, p[0], p[1]))
        return out

# ---------------------------------------------------------------------------- checks
PASS = FAIL = 0

def check(cond, msg):
    global PASS, FAIL
    if cond:
        PASS += 1
        print("  PASS  " + msg)
    else:
        FAIL += 1
        print("  FAIL  " + msg)

def main():
    ap = argparse.ArgumentParser()
    root = Path(__file__).resolve().parent.parent
    ap.add_argument("--retain-dir", default=str(root / REL_RETAIN))
    ap.add_argument("--define-dir", default=str(root / REL_DEFINE))
    a = ap.parse_args()

    work = tempfile.mkdtemp(prefix="retain_host_")
    try:
        lib = build(a.retain_dir, a.define_dir, work)
        all_boards = []

        def new_board():
            b = Board(lib)
            all_boards.append(b)
            return b

        print("[1] layout constants (real splc_flash_define.h, 256 KB, 1/1/1)")
        b = new_board()
        check(b.base == EXPECT_RETAIN_BASE_256, "retain base = 0x%08X" % b.base)
        exp = {"rule_a": 0x0803E000, "rule_b": 0x0803C000, "payload": 0x0803A000,
               "payload_bak": 0x08038000, "cert": 0x08034000}
        got = {"rule_a": b.lib.glue_rule_a(), "rule_b": b.lib.glue_rule_b(), "payload": b.lib.glue_payload(),
               "payload_bak": b.lib.glue_payload_bak(), "cert": b.lib.glue_cert()}
        check(got == exp, "Rule A/B, Payload, Payload backup, Cert addresses: " +
              ", ".join("%s=0x%08X" % kv for kv in got.items()))
        check((b.page, b.pages, b.main_pages) == (144, 56, 54), "page 144 B, 56 pages, 54 main + 2 PVD reserve")
        check(b.period == 600000, "RETAIN_SNAPSHOT_PERIOD_MS = 10 minutes in this build")

        print("[2] first boot on blank Flash")
        b = new_board()
        b.lib.retain_store_restore()
        check(b.erases == 0, "a blank sector is not erased")
        check(b.vals() == [0] * TAG_COUNT, "retain tags stay 0")
        check(not b.lib.retain_has_unsaved_changes(), "no unsaved changes right after boot")

        print("[3] 130 saves with reboots in between")
        b = new_board()
        b.lib.retain_store_restore()
        ok_write = ok_restore = ok_fmt = ok_reserve = True
        for k in range(1, 131):
            b.set_vals(k)
            ok_write &= bool(b.lib.retain_snapshot_write())
            vp = b.valid_pages()
            newest = max(vp, key=lambda t: t[1]) if vp else None
            ok_fmt &= newest is not None and newest[2] == b.expect(k)
            # the 2 PVD reserve pages must stay blank: only the interrupt may use them
            ok_reserve &= all(b.page_raw(n) == b"\xFF" * b.page for n in range(b.main_pages, b.pages))
            if k % 7 == 0 or k == 130:
                b.reboot()
                ok_restore &= (b.vals() == b.expect(k))
        check(ok_write, "every retain_snapshot_write() returned true (read-back verified)")
        check(ok_fmt, "after every save the newest page parses (Python CRC) and holds the saved values")
        check(ok_restore, "after every reboot the last saved values are restored")
        check(ok_reserve, "the main loop never touches the 2 PVD reserve pages (54, 55)")
        check(b.erases == 2, "exactly 2 compactions in 130 saves (%d)" % b.erases)

        print("[4] garbage in the sector")
        b = new_board()
        b.flash[:] = b"\xA5" * SECTOR
        b.lib.retain_store_restore()
        check(b.erases == 1 and b.flash == bytearray(b"\xFF" * SECTOR), "garbage sector erased once at boot")
        check(b.vals() == [0] * TAG_COUNT, "tags 0")

        print("[5] PVD emergency write")
        b = new_board()
        b.lib.retain_store_restore()
        for k in range(1, 55):
            b.set_vals(k)
            b.lib.retain_snapshot_write()
        check(b.erases == 0 and len(b.valid_pages()) == 54, "54 main pages used, no erase yet")
        b.set_vals(900)
        e = b.erases
        b.lib.retain_emergency_snapshot()
        b.lib.retain_emergency_snapshot()          # second call: nothing changed, must not write again
        pages = [n for n, _, _ in b.valid_pages()]
        check(b.erases == e, "the PVD write never erases")
        check(max(pages) == 54 and len(pages) == 55, "it wrote reserve page 54 once (pages used: %d)" % len(pages))
        b.reboot()
        check(b.vals() == b.expect(900), "value restored after reboot")

        print("[6] newest page corrupted")
        b = new_board()
        b.lib.retain_store_restore()
        b.set_vals(1); b.lib.retain_snapshot_write()
        b.set_vals(2); b.lib.retain_snapshot_write()
        b.flash[b.page + 20] ^= 0xFF               # page 1 = newest
        b.reboot()
        check(b.vals() == b.expect(1), "falls back to the previous valid page")

        print("[7] page built by this script; half-programmed page skipped")
        b = new_board()
        b.flash[0:b.page] = build_page(41, b.expect(7), b.page)
        half = build_page(42, b.expect(8), b.page)
        b.flash[b.page:b.page + 16] = half[:16]    # power cut after the first quad-word
        b.reboot()
        check(b.vals() == b.expect(7), "page written by the Python builder is restored (seq 41)")
        b.set_vals(9)
        check(b.lib.retain_snapshot_write(), "next write succeeds")
        vp = {n: (s, v) for n, s, v in b.valid_pages()}
        check(2 in vp and vp[2][0] == 42 and vp[2][1] == b.expect(9),
              "it went to page 2 with seq 42 (the half-programmed page 1 was skipped)")
        check(b.errors == [], "no write over the half-programmed page")

        print("[8] retain_service() and unsaved-changes flag")
        b = new_board()
        b.tick(1000)
        b.lib.retain_store_restore()
        n0 = len(b.programs)
        b.tick(1000 + b.period)
        b.lib.retain_service()
        check(len(b.programs) == n0, "period elapsed but nothing changed: no Flash write")
        b.set_vals(3)
        check(b.lib.retain_has_unsaved_changes(), "retain_has_unsaved_changes() is true after a tag change")
        b.tick(1000 + b.period + 100)
        b.lib.retain_service()
        check(len(b.programs) == n0, "changed, but the new period has not elapsed: no write")
        b.tick(1000 + 2 * b.period)
        b.lib.retain_service()
        check(len(b.programs) == n0 + 1, "changed and the period elapsed: exactly one page written")
        check(not b.lib.retain_has_unsaved_changes(), "no unsaved changes after the save")
        b.reboot()
        check(b.vals() == b.expect(3), "the periodic save survives a reboot")

        print("[9] illegal Flash access over all tests")
        errs = [e for bd in all_boards for e in bd.errors]
        check(errs == [], "no illegal Flash access (%s)" % (errs[:3] if errs else "none"))
    finally:
        shutil.rmtree(work, ignore_errors=True)

    print("\nTOTAL: %d PASS, %d FAIL" % (PASS, FAIL))
    sys.exit(0 if FAIL == 0 else 1)


if __name__ == "__main__":
    main()