#!/usr/bin/env python3
"""
check_flash_layout.py - STATIC check of the Flash layout v2 (no board, no compiler needed).

Reads splc_flash_define.h, evaluates its #define's AND its _Static_assert's in pure Python
(a small C-expression evaluator, not the C compiler) and checks:

  [1] the region addresses of the product (splcopts.h / splc_opt.h): the fixed table of
      docs/SPLC_Flash_Layout_Design.md for a 256 KB chip with rule/payload/retain = 1/1/1,
      an INDEPENDENT Python derivation from the sector counts, and (if git has the commit)
      that Rule A, Rule B, Retain and the cert store did NOT move compared with the old
      header at --baseline-ref (default ae3b993);
  [2] Retain: one sector, 144-byte pages, 56 pages, 54 main + 2 PVD reserve; the macros of
      the former 208-byte / 3-sector format are gone;
  [3] the sector map: no overlap, no gap, ends exactly at the end of the data area, every
      region 8 KB aligned, and the linker script's FLASH LENGTH stays below the data area;
  [4] scenarios: several (kb, rule_num, payload_num, retain_num, DATA_ADDR) combinations.
      Good ones must pass every _Static_assert and match the Python derivation; bad ones
      (retain_num = 2, rule_num = 0, size not a multiple of 16, data area bigger than
      bank 2, misaligned or out-of-range SPLC_FLASH_DATA_ADDR) must trip at least one
      _Static_assert -- a check that cannot fail is not a check;
  [5] source scan: no .c/.h outside splc_flash_define.h still uses SPLC_FLASH_DATA_BASE_ADDR
      with the OLD meaning (lowest address). The name was kept on purpose, so the compiler
      would not warn about such a use: it would silently land in Rule A;
  [6] the Rule record EXT section constants (phase 2; removed in phase C of the layout design).

NOT a build: it does not run the C compiler. Prints PASS/FAIL per check and a total.
Exit code 0 = all PASS.

Run (from the simple_plc repo root):

    python3 test/check_flash_layout.py

With the Wi-Fi board repo (checks the cert/Wi-Fi store source lines and mesh_wf's linker):

    python3 test/check_flash_layout.py --meshwf-root <path to mesh_wf>

Other header / options / linker:

    python3 test/check_flash_layout.py --header <splc_flash_define.h> --opts <splcopts.h> --linker <x.ld>
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

try:
    sys.stdout.reconfigure(encoding="utf-8")
except Exception:
    pass

FLASH_BASE = 0x08000000
SECTOR = 0x2000
REL_HEADER = "simple_plc/platforms/stm32/stm32h5/flash_define/splc_flash_define.h"
REL_SPLC_OPT = "simple_plc/config/splc_opt.h"
NUM_NAMES = ("SPLC_FLASH_STORE_RULE_NUM", "SPLC_FLASH_STORE_PAYLOAD_NUM", "SPLC_FLASH_STORE_RETAIN_NUM")
FEATS = ("SPLC_MQTT_ENABLE", "SPLC_MBM_ENABLE", "SPLC_REAL_ENABLE", "SPLC_MQTT_SUB_ENABLE",
         "SPLC_MBW_ENABLE", "SPLC_ZIGBEE_ENABLE", "SPLC_PULSE_ENABLE")

# Fixed table (design doc, decision D4): 256 KB chip (END = 0x08040000), rule/payload/retain = 1/1/1.
EXPECT_256_111 = {
    "RULE_A":         0x0803E000,
    "RULE_B":         0x0803C000,
    "PAYLOAD":        0x0803A000,
    "PAYLOAD_BACKUP": 0x08038000,
    "RETAIN":         0x08036000,
    "CERT":           0x08034000,
}
UNUSED_SECTOR_256 = 0x08032000   # the former Wi-Fi store sector (D11): nobody owns it in the library

# Macros of the old retain format that must no longer exist.
REMOVED_MACROS = ("SPLC_RETAIN_RECORD_SIZE", "SPLC_RETAIN_RECORDS_PER_SECTOR", "SPLC_RETAIN_TOTAL_RECORDS",
                  "SPLC_FLASH_RETAIN_SECTOR_COUNT", "SPLC_RETAIN_ACTIVE_SECTORS")

HDR_NAMES = {
    "DATA_BASE":      "SPLC_FLASH_DATA_BASE_ADDR",
    "LOW":            "SPLC_FLASH_DATA_LOW_ADDR",
    "RULE_A":         "SPLC_FLASH_RULE_TABLE_A_ADDR",
    "RULE_B":         "SPLC_FLASH_RULE_TABLE_B_ADDR",
    "PAYLOAD":        "SPLC_FLASH_PAYLOAD_ADDR",
    "PAYLOAD_BACKUP": "SPLC_FLASH_PAYLOAD_BACKUP_ADDR",
    "RETAIN":         "SPLC_FLASH_RETAIN_BASE_ADDR",
    "CERT":           "SPLC_FLASH_CERT_ADDR",
}


# ----------------------------------------------------------------------------- mini C preprocessor
def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def parse_defines(text, predefined):
    """Object-like #define's, honouring #if/#ifdef/#ifndef/#else/#endif (minimal)."""
    text = strip_comments(text).replace("\\\n", " ")
    defs = dict(predefined)
    stack = []  # list of (active, taken)

    def active():
        return all(a for a, _ in stack)

    for line in text.split("\n"):
        m = re.match(r"\s*#\s*(\w+)\s*(.*)$", line)
        if not m:
            continue
        d, rest = m.group(1), m.group(2).strip()
        if d in ("ifdef", "ifndef", "if"):
            if d == "ifdef":
                cond = rest.split()[0] in defs
            elif d == "ifndef":
                cond = rest.split()[0] not in defs
            else:
                tok = re.match(r"\w+", rest)
                if rest.startswith("!") or "defined" in rest or tok is None:
                    cond = True
                else:
                    cond = (tok.group(0) not in ("0",)) and defs.get(tok.group(0), "1") not in ("0",)
            stack.append((cond, cond))
        elif d == "else" and stack:
            _, taken = stack.pop()
            stack.append((not taken, True))
        elif d == "endif" and stack:
            stack.pop()
        elif d == "define" and active():
            mm = re.match(r"(\w+)(\(?)", rest)
            if not mm or mm.group(2) == "(":
                continue  # function-like macro
            name = mm.group(1)
            defs[name] = rest[len(name):].strip()
    return defs


def evaluate(expr, defs, depth=0):
    if depth > 40:
        raise ValueError("macro recursion")
    expr = re.sub(r"\(\s*(?:u?int\d+_t|unsigned|int)\s*\)", " ", expr)

    def sub_ident(m):
        n = m.group(0)
        if n in defs:
            return "(" + str(evaluate(defs[n], defs, depth + 1)) + ")"
        raise ValueError("undefined macro " + n)

    expr = re.sub(r"\b0[xX][0-9a-fA-F]+[uUlL]*\b|\b\d+[uUlL]*\b", lambda m: re.sub(r"[uUlL]+$", "", m.group(0)), expr)
    expr = re.sub(r"\b[A-Za-z_]\w*\b", lambda m: m.group(0) if re.fullmatch(r"0[xX][0-9a-fA-F]+", m.group(0)) else sub_ident(m), expr)
    expr = expr.replace("/", "//").replace("&&", " and ").replace("||", " or ")
    if re.search(r"[^0-9a-fA-FxX+\-*/%&|^~()<>!=?: \tandor]", expr):
        raise ValueError("cannot evaluate: " + expr)
    expr = _ternary(expr)
    return int(eval(expr, {"__builtins__": {}}, {}))


def _ternary(expr):
    """C `cond ? a : b` -> Python `(a) if (cond) else (b)` (only what the header uses; parenthesised)."""
    if "?" not in expr:
        return expr
    e = expr.strip()
    while e.startswith("(") and e.endswith(")"):  # strip ONE balanced outer pair
        depth = 0
        for i, c in enumerate(e):
            depth += (c == "(") - (c == ")")
            if depth == 0 and i < len(e) - 1:
                break
        else:
            e = e[1:-1].strip()
            continue
        break
    depth = 0
    q = c_ = -1
    for i, c in enumerate(e):
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
        elif depth == 0 and c == "?" and q < 0:
            q = i
        elif depth == 0 and c == ":" and q >= 0:
            c_ = i
            break
    if q < 0 or c_ < 0:
        raise ValueError("cannot evaluate ternary: " + expr)
    return "((%s) if (%s) else (%s))" % (_ternary(e[q + 1:c_]), _ternary(e[:q]), _ternary(e[c_ + 1:]))


def static_asserts(text):
    """Conditions of every _Static_assert(cond, "msg") in the header (comments stripped)."""
    t = strip_comments(text)
    return [(m.group(1).strip(), m.group(2)) for m in
            re.finditer(r'_Static_assert\s*\((.*?),\s*"((?:[^"\\]|\\.)*)"\s*\)', t, flags=re.S)]


# ----------------------------------------------------------------------------- reporting
class R:
    def __init__(self):
        self.ok = 0
        self.bad = 0

    def check(self, cond, name, detail=""):
        if cond:
            self.ok += 1
            print("  PASS  " + name + ((" -- " + detail) if detail else ""))
        else:
            self.bad += 1
            print("  FAIL  " + name + ((" -- " + detail) if detail else ""))


# ----------------------------------------------------------------------------- layout model
def first_define(path, name):
    """Value of the first '#define name value' of a file (comments stripped), or None."""
    p = Path(path)
    if not p.exists():
        return None
    t = strip_comments(p.read_text(encoding="utf-8", errors="replace"))
    m = re.search(r"^\s*#\s*define\s+" + name + r"\s+(.+)$", t, flags=re.M)
    return m.group(1).strip() if m else None


def make_pre(kb, rule, pay, ret, data_addr=None, feats_on=True):
    pre = {"FLASH_BASE": str(FLASH_BASE), "STM32H5_PLATFORM": "1", "SPLC_FLASH_SIZE_KB": str(kb),
           "SPLC_FLASH_STORE_RULE_NUM": str(rule), "SPLC_FLASH_STORE_PAYLOAD_NUM": str(pay),
           "SPLC_FLASH_STORE_RETAIN_NUM": str(ret), "MAX_RULES": "100"}
    for f in FEATS:
        pre[f] = "1" if feats_on else "0"
    if data_addr is not None:
        pre["SPLC_FLASH_DATA_ADDR"] = str(data_addr)
    return pre


def expected_layout(end, rule, pay, ret):
    """Independent derivation of the design doc (D1..D4): downwards from END."""
    r, p, n = rule * SECTOR, pay * SECTOR, ret * SECTOR
    a = end - r
    b = a - r
    pa = b - p
    pb = pa - p
    rt = pb - n
    ce = rt - SECTOR
    return {"RULE_A": a, "RULE_B": b, "PAYLOAD": pa, "PAYLOAD_BACKUP": pb, "RETAIN": rt, "CERT": ce, "LOW": ce}


def header_layout(defs):
    return {k: evaluate(v, defs) for k, v in HDR_NAMES.items()}


def run_asserts(asserts, defs):
    """-> (n_evaluated, [failed messages], [skipped messages])"""
    failed, skipped, n = [], [], 0
    for cond, msg in asserts:
        try:
            v = evaluate(cond, defs)
        except ValueError as e:
            skipped.append("%s (%s)" % (msg, e))
            continue
        n += 1
        if not v:
            failed.append(msg)
    return n, failed, skipped


def region_list(L, rule, pay, ret):
    r, p, n = rule * SECTOR, pay * SECTOR, ret * SECTOR
    regs = [("Rule A", L["RULE_A"], r), ("Rule B", L["RULE_B"], r),
            ("Payload", L["PAYLOAD"], p), ("Payload backup", L["PAYLOAD_BACKUP"], p),
            ("Retain", L["RETAIN"], n), ("MQTT cert store", L["CERT"], SECTOR)]
    return sorted(regs, key=lambda x: x[1])


# ----------------------------------------------------------------------------- main
def main():
    here = Path(__file__).resolve().parent
    root = here.parent
    ap = argparse.ArgumentParser(description="Static Flash layout v2 check")
    ap.add_argument("--header", default=str(root / REL_HEADER))
    ap.add_argument("--opts", default=None, help="splcopts.h of the product (default: splc_config/splcopts.h of this repo)")
    ap.add_argument("--splc-opt", default=str(root / REL_SPLC_OPT), help="library defaults (config/splc_opt.h)")
    ap.add_argument("--flash-kb", type=int, default=256, help="used when no splcopts.h defines SPLC_FLASH_SIZE_KB")
    ap.add_argument("--linker", default=str(root / "STM32H523xx_FLASH.ld"), help="linker script of this repo's board")
    ap.add_argument("--baseline-ref", default="ae3b993", help="git commit with the OLD header, '' to skip")
    ap.add_argument("--meshwf-root", default=None, help="mesh_wf repo root: also check its cert/Wi-Fi store sources and linker")
    a = ap.parse_args()

    opts_path = a.opts if a.opts else str(root / "splc_config" / "splcopts.h")
    r = R()
    print("Header: " + a.header)
    print("Options: " + (opts_path if Path(opts_path).exists() else "(none found)") + " + defaults of " + a.splc_opt)

    def opt(name, default):
        v = first_define(opts_path, name)
        if v is None:
            v = first_define(a.splc_opt, name)
        return v if v is not None else str(default)

    kb = int(evaluate(opt("SPLC_FLASH_SIZE_KB", a.flash_kb), {}))
    nums = {n: int(evaluate(opt(n, 1), {})) for n in NUM_NAMES}
    rule_n, pay_n, ret_n = (nums[n] for n in NUM_NAMES)
    data_addr = first_define(opts_path, "SPLC_FLASH_DATA_ADDR")
    da = int(evaluate(data_addr, {})) if data_addr else None
    print("SPLC_FLASH_SIZE_KB = %d, rule/payload/retain num = %d/%d/%d, SPLC_FLASH_DATA_ADDR %s"
          % (kb, rule_n, pay_n, ret_n, data_addr if data_addr else "not set (default: end of the chip)"))

    hdr_text = Path(a.header).read_text(encoding="utf-8", errors="replace")
    pre = make_pre(kb, rule_n, pay_n, ret_n, da)
    defs = parse_defines(hdr_text, pre)
    g = lambda n: evaluate(n, defs)
    end = FLASH_BASE + kb * 1024 if da is None else da

    # ------------------------------------------------------------------ [1]
    print("\n[1] Region addresses of the product")
    try:
        L = header_layout(defs)
    except ValueError as e:
        r.check(False, "evaluate header", str(e))
        print("\nTOTAL: PASS=%d FAIL=%d" % (r.ok, r.bad))
        return 1
    for k in ("DATA_BASE", "RULE_A", "RULE_B", "PAYLOAD", "PAYLOAD_BACKUP", "RETAIN", "CERT", "LOW"):
        print("      %-15s 0x%08X" % (k, L[k]))
    r.check(L["DATA_BASE"] == end, "SPLC_FLASH_DATA_BASE_ADDR is the END of the data area (0x%08X)" % end,
            "now 0x%08X" % L["DATA_BASE"])
    exp = expected_layout(end, rule_n, pay_n, ret_n)
    for k, v in exp.items():
        r.check(L[k] == v, "%s == 0x%08X (derived from END and the sector counts)" % (k, v), "now 0x%08X" % L[k])
    if kb == 256 and da is None and (rule_n, pay_n, ret_n) == (1, 1, 1):
        for k, v in EXPECT_256_111.items():
            r.check(L[k] == v, "%s == 0x%08X (fixed table of the design doc, D4)" % (k, v), "now 0x%08X" % L[k])
        print("      (0x%08X: the former Wi-Fi store sector, left empty by the library, D11)" % UNUSED_SECTOR_256)
    else:
        print("  (fixed D4 table is for 256 KB, 1/1/1, no SPLC_FLASH_DATA_ADDR: skipped)")
    r.check(g("SPLC_FLASH_DATA_SECTORS") == 2 * rule_n + 2 * pay_n + ret_n + 1,
            "data sectors == 2*rule + 2*payload + retain + 1 cert == %d" % (2 * rule_n + 2 * pay_n + ret_n + 1))

    if a.baseline_ref:
        try:
            out = subprocess.run(["git", "-C", str(Path(a.header).resolve().parent), "show",
                                  "%s:%s" % (a.baseline_ref, REL_HEADER)], capture_output=True, text=True, timeout=30)
            if out.returncode != 0:
                raise RuntimeError(out.stderr.strip()[:120])
            od = parse_defines(out.stdout, {"FLASH_BASE": str(FLASH_BASE), "STM32H5_PLATFORM": "1",
                                            "SPLC_FLASH_SIZE_KB": str(kb), "MAX_RULES": "100"})
            old_base = evaluate("SPLC_FLASH_DATA_BASE_ADDR", od)
            old = {"RULE_A": evaluate("SPLC_FLASH_RULE_TABLE_A_ADDR", od), "RULE_B": evaluate("SPLC_FLASH_RULE_TABLE_B_ADDR", od),
                   "RETAIN": evaluate("SPLC_FLASH_RETAIN_BASE_ADDR", od), "CERT": old_base - SECTOR}
            if kb == 256 and da is None and (rule_n, pay_n, ret_n) == (1, 1, 1):
                for k, v in old.items():
                    r.check(L[k] == v, "%s did NOT move since %s" % (k, a.baseline_ref), "now 0x%08X, before 0x%08X" % (L[k], v))
            else:
                print("  (baseline compare is for 256 KB, 1/1/1: skipped)")
        except Exception as e:  # git missing, commit not in this clone, header at another path...
            print("  (git baseline %s not usable: %s -- only the fixed table was checked)" % (a.baseline_ref, e))

    # ------------------------------------------------------------------ [2]
    print("\n[2] Retain: ONE sector, 144-byte pages")
    try:
        page, pps = g("SPLC_RETAIN_PAGE_SIZE"), g("SPLC_RETAIN_PAGES_PER_SECTOR")
        main_pages, reserve = g("SPLC_RETAIN_MAIN_PAGES"), g("SPLC_RETAIN_PVD_RESERVE_PAGES")
        tags, hdr = g("SPLC_RETAIN_TAG_COUNT"), g("SPLC_RETAIN_PAGE_HEADER_SIZE")
        val, fmt = g("SPLC_RETAIN_PAGE_VALUE_SIZE"), g("SPLC_RETAIN_PAGE_FMT")
    except ValueError as e:
        r.check(False, "retain page constants present in the header", str(e))
        print("\nTOTAL: PASS=%d FAIL=%d" % (r.ok, r.bad))
        return 1
    r.check(g("SPLC_FLASH_RETAIN_SECTORS") == 1, "SPLC_FLASH_RETAIN_SECTORS == 1", "now %d" % g("SPLC_FLASH_RETAIN_SECTORS"))
    r.check(page == 144, "page size == 144", "now %d" % page)
    r.check(page % 16 == 0, "page size is a multiple of 16 (quad-word)")
    r.check(page >= hdr + val * tags, "page holds header %d + %d x %d bytes" % (hdr, tags, val))
    r.check(pps * page <= SECTOR, "%d pages x %d B = %d B fit in one %d B sector" % (pps, page, pps * page, SECTOR),
            "%d B left over" % (SECTOR - pps * page))
    r.check(pps == 56, "pages per sector == 56", "now %d" % pps)
    r.check(main_pages + reserve == pps, "main %d + PVD reserve %d == %d pages" % (main_pages, reserve, pps))
    r.check(main_pages == 54 and reserve == 2, "54 main pages, 2 PVD reserve pages")
    r.check(tags <= 255, "tag count fits the one count byte of fmt_count")
    r.check(fmt not in (0x00, 0xFF), "page format byte 0x%02X is neither blank (0xFF) nor 0x00" % fmt)
    gone = [m for m in REMOVED_MACROS if m in defs]
    r.check(not gone, "macros of the old 208-byte / 3-sector format are gone", ", ".join(gone))
    r.check(L["RETAIN"] + pps * page <= L["RETAIN"] + SECTOR and L["RETAIN"] + SECTOR == L["PAYLOAD_BACKUP"],
            "retain pages stay inside the retain sector, which ends where the payload backup begins")
    print("      Endurance (information, NOT a check): RETAIN_SNAPSHOT_PERIOD_MS = %s" %
          opt("RETAIN_SNAPSHOT_PERIOD_MS", "(library default)"))
    try:
        period_ms = evaluate(opt("RETAIN_SNAPSHOT_PERIOD_MS", "(5U*60U*1000U)"), {})
        per_day = (86400000.0 / period_ms) / main_pages
        print("      at most %.0f saves/day / %d pages = %.1f erases/day -> about %.1f years at an ASSUMED 10,000 erases"
              " (datasheet NOT checked)" % (86400000.0 / period_ms, main_pages, per_day, 10000 / per_day / 365))
    except ValueError:
        pass

    # ------------------------------------------------------------------ [3]
    print("\n[3] Sector map (lowest address first)")
    regs = region_list(L, rule_n, pay_n, ret_n)
    for n, s, sz in regs:
        print("      0x%08X..0x%08X  %s" % (s, s + sz - 1, n))
    ok_map = True
    for (n1, s1, z1), (n2, s2, z2) in zip(regs, regs[1:]):
        if s1 + z1 != s2:
            ok_map = False
            r.check(False, "%s ends where %s begins" % (n1, n2), "0x%08X vs 0x%08X" % (s1 + z1, s2))
    if ok_map:
        r.check(True, "regions are contiguous: no overlap, no gap")
    ln, ls, lz = regs[-1]
    r.check(ls + lz == L["DATA_BASE"], "last region ends exactly at the end of the data area (0x%08X)" % L["DATA_BASE"])
    r.check(regs[0][1] == L["LOW"], "lowest region starts at SPLC_FLASH_DATA_LOW_ADDR (0x%08X)" % L["LOW"])
    r.check(all(s % SECTOR == 0 and z % SECTOR == 0 for _, s, z in regs), "every region is sector (8 KB) aligned")
    r.check(L["LOW"] >= FLASH_BASE + kb * 1024 // 2, "the whole data area is inside bank 2")
    limit = L["LOW"] - FLASH_BASE

    def check_linker(path, what):
        p = Path(path)
        if not p.exists():
            r.check(False, "%s linker script found" % what, str(p))
            return
        t = strip_comments(p.read_text(encoding="utf-8", errors="replace"))
        m = re.search(r"\bFLASH\s*\([a-z]+\)\s*:\s*ORIGIN\s*=\s*(\w+)\s*,\s*LENGTH\s*=\s*(\d+)\s*([KkMm]?)", t)
        if not m:
            r.check(False, "%s linker: FLASH line found" % what)
            return
        length = int(m.group(2)) * {"": 1, "K": 1024, "k": 1024, "M": 1 << 20, "m": 1 << 20}[m.group(3)]
        r.check(int(m.group(1), 16) == FLASH_BASE, "%s linker: FLASH ORIGIN == 0x%08X" % (what, FLASH_BASE))
        r.check(length <= limit, "%s linker: FLASH LENGTH %d KB <= %d KB (data area starts at 0x%08X)"
                % (what, length // 1024, limit // 1024, L["LOW"]))

    check_linker(a.linker, "this repo's")

    if a.meshwf_root:
        mroot = Path(a.meshwf_root)
        check_linker(mroot / "STM32H523xx_FLASH.ld", "mesh_wf")
        # Source lines: the stores must follow the cert sector of the library, not DATA_BASE.
        stores = (("SynaptixSDK/components/st67/st67_cert_store.c", "SPLC_FLASH_CERT_ADDR", "cert store"),
                  ("SynaptixSDK/ports/splc_port/splc_wifi_store.c", "SPLC_FLASH_CERT_ADDR - SPLC_FLASH_SECTOR_SIZE", "Wi-Fi store"))
        for rel, expr, what in stores:
            p = mroot / rel
            if not p.exists():
                r.check(False, "%s source found" % what, str(p))
                continue
            t = strip_comments(p.read_text(encoding="utf-8", errors="replace"))
            squeeze = lambda s: re.sub(r"\s+", "", s)
            r.check(squeeze(expr) in squeeze(t), "%s is computed as %s" % (what, expr))
            r.check("SPLC_FLASH_DATA_BASE_ADDR" not in t, "%s does not use SPLC_FLASH_DATA_BASE_ADDR any more" % what)
        # The copy of the library inside mesh_wf must be the same layout header as this repo's.
        mh = mroot / "SynaptixSDK/libs/simple_plc" / REL_HEADER.replace("simple_plc/", "", 1)
        if mh.exists():
            same = mh.read_bytes().replace(b"\r\n", b"\n") == Path(a.header).read_bytes().replace(b"\r\n", b"\n")
            r.check(same, "mesh_wf's copy of splc_flash_define.h equals this repo's (run the splc -> mesh_wf sync first if not)")

    # ------------------------------------------------------------------ [4]
    print("\n[4] _Static_assert's and scenarios (evaluated here in Python)")
    asserts = static_asserts(hdr_text)
    n_ev, failed, skipped = run_asserts(asserts, defs)
    r.check(len(asserts) >= 10, "found %d _Static_assert's in the header" % len(asserts))
    r.check(not failed, "all %d evaluable _Static_assert's of THIS product hold" % n_ev, "; ".join(failed))
    if skipped:
        print("      (%d not evaluable here, skipped: %s)" % (len(skipped), "; ".join(s[:70] for s in skipped[:3])))
    r.check(any("retain" in m.lower() and "must be 1" in m for _, m in asserts), "an assert pins SPLC_FLASH_STORE_RETAIN_NUM to 1")
    r.check(g("SPLC_RULE_FLASH_RECORD_MAX_SIZE") <= g("SPLC_FLASH_RULE_TABLE_SIZE"),
            "worst-case rule record fits the rule region of this product",
            "%d B record, %d B region" % (g("SPLC_RULE_FLASH_RECORD_MAX_SIZE"), g("SPLC_FLASH_RULE_TABLE_SIZE")))

    GOOD = [  # (kb, rule, payload, retain, data_addr)
        (256, 1, 1, 1, None), (256, 2, 1, 1, None), (256, 2, 3, 1, None), (512, 1, 1, 1, None),
        (1024, 4, 2, 1, None), (256, 1, 1, 1, FLASH_BASE + 0x3E000),  # host owns the last sector: data area ends earlier
    ]
    BAD = [  # (name, kb, rule, payload, retain, data_addr)
        ("retain_num = 2 (plc_retain.c implements 1 sector only)", 256, 1, 1, 2, None),
        ("rule_num = 0", 256, 0, 1, 1, None),
        ("payload_num = 0", 256, 1, 0, 1, None),
        ("SPLC_FLASH_SIZE_KB = 100 (not a multiple of 16)", 100, 1, 1, 1, None),
        ("SPLC_FLASH_SIZE_KB = 4096 (above the H5 range)", 4096, 1, 1, 1, None),
        ("data area larger than bank 2 (128 KB chip, 8/8/1)", 128, 8, 8, 1, None),
        ("SPLC_FLASH_DATA_ADDR not sector aligned", 256, 1, 1, 1, FLASH_BASE + 0x3E100),
        ("SPLC_FLASH_DATA_ADDR beyond the end of the Flash", 256, 1, 1, 1, FLASH_BASE + 256 * 1024 + SECTOR),
        ("data area reaching down into bank 1 (DATA_ADDR too low)", 256, 1, 1, 1, FLASH_BASE + 0x20000 + 3 * SECTOR),
    ]
    for kb2, ru, pa, re_, da2 in GOOD:
        d2 = parse_defines(hdr_text, make_pre(kb2, ru, pa, re_, da2))
        end2 = FLASH_BASE + kb2 * 1024 if da2 is None else da2
        tag = "%d KB, %d/%d/%d%s" % (kb2, ru, pa, re_, "" if da2 is None else ", DATA_ADDR=0x%08X" % da2)
        try:
            L2 = header_layout(d2)
        except ValueError as e:
            r.check(False, "scenario good [%s]: header evaluates" % tag, str(e))
            continue
        _, f2, _ = run_asserts(asserts, d2)
        e2 = expected_layout(end2, ru, pa, re_)
        r.check(not f2, "good [%s]: no _Static_assert trips" % tag, "; ".join(f2))
        r.check(all(L2[k] == v for k, v in e2.items()), "good [%s]: addresses equal the Python derivation" % tag,
                "lowest 0x%08X" % L2["LOW"])
        rg = region_list(L2, ru, pa, re_)
        r.check(all(s1 + z1 == s2 for (_, s1, z1), (_, s2, _) in zip(rg, rg[1:])) and rg[-1][1] + rg[-1][2] == L2["DATA_BASE"],
                "good [%s]: regions contiguous up to the end of the data area" % tag)
        rec = evaluate("SPLC_RULE_FLASH_RECORD_MAX_SIZE", d2)
        r.check(rec <= ru * SECTOR, "good [%s]: worst-case rule record %d B fits %d rule sector(s)" % (tag, rec, ru), "of %d B" % (ru * SECTOR))
    for name, kb2, ru, pa, re_, da2 in BAD:
        d2 = parse_defines(hdr_text, make_pre(kb2, ru, pa, re_, da2))
        try:
            _, f2, _ = run_asserts(asserts, d2)
        except Exception as e:
            f2 = ["evaluation error: %s" % e]
        r.check(len(f2) > 0, "bad  [%s]: a _Static_assert trips" % name, ("tripped: " + f2[0]) if f2 else "NOTHING tripped")

    # worst-case rule record must NOT fit when the record is bigger than the region (sanity of the check itself)
    big = parse_defines(hdr_text, make_pre(256, 1, 1, 1))
    big["MAX_RULES"] = "1000"
    r.check(evaluate("SPLC_RULE_FLASH_RECORD_MAX_SIZE", big) > SECTOR,
            "sanity: MAX_RULES = 1000 would NOT fit one rule sector (the size check can fail)")

    # ------------------------------------------------------------------ [5]
    print("\n[5] Source scan: leftover uses of SPLC_FLASH_DATA_BASE_ADDR with the old meaning")
    roots = [("this repo", root)]
    if a.meshwf_root:
        roots.append(("mesh_wf", Path(a.meshwf_root)))
    for label, base in roots:
        hits = []
        for p in sorted(list(base.rglob("*.c")) + list(base.rglob("*.h"))):
            if ".git" in p.parts or p.name == "splc_flash_define.h":
                continue
            try:
                t = strip_comments(p.read_text(encoding="utf-8", errors="replace"))
            except OSError:
                continue
            for i, line in enumerate(t.split("\n"), 1):
                if "SPLC_FLASH_DATA_BASE_ADDR" in line:
                    hits.append("%s:%d" % (p.relative_to(base).as_posix(), i))
        r.check(not hits, "%s: no .c/.h outside splc_flash_define.h uses SPLC_FLASH_DATA_BASE_ADDR" % label,
                ", ".join(hits[:6]))

    # ------------------------------------------------------------------ [6]
    print("\n[6] Rule record EXT section (phase 2; goes away in phase C of the layout design)")
    try:
        d_all = parse_defines(hdr_text, make_pre(kb, rule_n, pay_n, ret_n, da))
        g5 = lambda n, d: evaluate(n, d)
        r.check(g5("SPLC_RULE_FLASH_EXT_HDR_SIZE", d_all) == 4, "EXT header is 4 bytes")
        r.check(g5("SPLC_RULE_FLASH_EXT_PULSE_SIZE", d_all) == 256, "PULSE segment 256 B (8 x 32 B)")
        r.check(g5("SPLC_RULE_FLASH_EXT_PUB_SIZE", d_all) == 768, "MQTT publish blocks 4..7 segment 768 B (4 x 192 B)")
        r.check(g5("SPLC_RULE_FLASH_EXT_SUB_SIZE", d_all) == 768, "MQTT subscribe blocks 2..7 segment 768 B (6 x 128 B)")
        r.check((g5("SPLC_RULE_FLASH_EXT_BIT_PULSE", d_all), g5("SPLC_RULE_FLASH_EXT_BIT_PUB", d_all),
                 g5("SPLC_RULE_FLASH_EXT_BIT_SUB", d_all)) == (1, 2, 4), "EXT header bits: PULSE 0x0001, PUB 0x0002, SUB 0x0004")
        fbf, fb2 = g5("SPLC_RULE_FLASH_FB_FLAG", d_all), g5("SPLC_RULE_FLASH_FB_V2_FLAG", d_all)
        r.check(g5("SPLC_RULE_FLASH_EXT_FLAG_VALUE", d_all) == 0x4000 and g5("SPLC_RULE_FLASH_EXT_FLAG_MASK", d_all) == 0xC000,
                "EXT announced by (bit15, bit14) = (0, 1): value 0x4000 under mask 0xC000")
        r.check(g5("SPLC_RULE_FLASH_EXT_FLAG_VALUE", d_all) == fb2 and g5("SPLC_RULE_FLASH_EXT_FLAG_MASK", d_all) == (fbf | fb2),
                "that combination is exactly (FB flag = 0, FB V2 flag = 1): never written before phase 2")
        r.check(g5("SPLC_RULE_FLASH_EXT_KNOWN_BITS", d_all) == 7, "known EXT bits == 0x0007")
        OLD_SECT = {"SPLC_MQTT_ENABLE": 960 + 64, "SPLC_MBM_ENABLE": 640, "SPLC_REAL_ENABLE": 128,
                    "SPLC_MQTT_SUB_ENABLE": 256, "SPLC_MBW_ENABLE": 512, "SPLC_ZIGBEE_ENABLE": 64}
        EXT_SEG = {"SPLC_MQTT_ENABLE": 768, "SPLC_MQTT_SUB_ENABLE": 768, "SPLC_PULSE_ENABLE": 256}
        base_fixed = 8 + 100 * 32 + 128   # header + MAX_RULES x 32 + FB V2
        scenarios = [
            ("everything on", {f: 1 for f in FEATS}),
            ("everything off", {f: 0 for f in FEATS}),
            ("phase-2 features off, old sections on", dict({f: 1 for f in FEATS}, SPLC_PULSE_ENABLE=0, SPLC_MQTT_ENABLE=0, SPLC_MQTT_SUB_ENABLE=0)),
            ("MQTT + SUB, no PULSE", dict({f: 0 for f in FEATS}, SPLC_MQTT_ENABLE=1, SPLC_MQTT_SUB_ENABLE=1)),
            ("PULSE only", dict({f: 0 for f in FEATS}, SPLC_PULSE_ENABLE=1)),
        ]
        for name, fs in scenarios:
            pp = make_pre(kb, rule_n, pay_n, ret_n, da)
            pp.update({k: str(v) for k, v in fs.items()})
            dd = parse_defines(hdr_text, pp)
            got = g5("SPLC_RULE_FLASH_RECORD_MAX_SIZE", dd)
            old = base_fixed + sum(OLD_SECT[k] for k in OLD_SECT if fs[k])
            segs = sum(EXT_SEG[k] for k in EXT_SEG if fs[k])
            expv = old + (4 + segs if segs else 0)
            r.check(got == expv, "worst-case record, %s: %d B" % (name, got), "expected %d" % expv)
            r.check(got <= g5("SPLC_FLASH_RULE_TABLE_SIZE", dd), "  ... fits the %d rule sector(s)" % rule_n,
                    "%d B left" % (g5("SPLC_FLASH_RULE_TABLE_SIZE", dd) - got))
        r.check(g5("SPLC_RULE_FLASH_RECORD_MAX_SIZE", d_all) == 7756,
                "worst case with every feature and PULSE == 7756 B (5960 + 4 + 768 + 768 + 256)",
                "now %d" % g5("SPLC_RULE_FLASH_RECORD_MAX_SIZE", d_all))
        pn = make_pre(kb, rule_n, pay_n, ret_n, da, feats_on=False)
        d_none = parse_defines(hdr_text, pn)
        r.check(g5("SPLC_RULE_FLASH_EXT_RESERVE", d_none) == 0, "no phase-2 feature compiled in: EXT reserve == 0")
    except ValueError as e:
        r.check(False, "phase-2 EXT constants present in the header", str(e))

    print("\nTOTAL: PASS=%d FAIL=%d" % (r.ok, r.bad))
    return 0 if r.bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main())