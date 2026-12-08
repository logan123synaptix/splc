#!/usr/bin/env python3
"""Host test of simple_plc/platforms/stm32/stm32h5/flash_define/splc_flash_define.h.
Compiles test/flash_layout_host.c with gcc (a fake stm32h5xx_hal.h gives FLASH_BASE) and checks
the addresses and the _Static_asserts. No ARM toolchain. Replaces the stale check_flash_layout.py."""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = [os.path.join(ROOT, p) for p in (
    "splc_config", "simple_plc/app", "simple_plc/config",
    "simple_plc/platforms/stm32/stm32h5/flash_define", "simple_plc/docs/firmware")]
FAIL = 0

def build(tmp, defs):
    """Two steps (compile, then link) so a failure says which one. On failure gcc is re-run with its
    output going straight to the console, in case capturing it hides the message."""
    obj = os.path.join(tmp, "t.o")
    exe = os.path.join(tmp, "t.exe")
    src = os.path.join(ROOT, "test", "flash_layout_host.c")
    if not os.path.isfile(src):
        return None, "missing file: %s" % src
    # Put gcc's own directory first on PATH for the gcc child processes only. On Windows (MSYS2) cc1.exe
    # can load a same-named DLL from another tool's folder and die silently (exit 0xC0000139).
    env = os.environ.copy()
    gcc_path = shutil.which("gcc")
    if gcc_path:
        env["PATH"] = os.path.dirname(gcc_path) + os.pathsep + env.get("PATH", "")
    base = ["gcc", "-std=c11", "-I" + tmp] + ["-I" + i for i in INC] + ["-D" + d for d in defs]
    steps = (("compile", base + ["-c", src, "-o", obj]), ("link", ["gcc", obj, "-o", exe]))
    for what, cmd in steps:
        try:
            r = subprocess.run(cmd, capture_output=True, encoding="utf-8", errors="replace", env=env)
        except FileNotFoundError:
            return None, "gcc not found in PATH (install MinGW/MSYS2 gcc or run in WSL)"
        if r.returncode != 0:
            msg = (r.stderr or r.stdout or "").strip() or "(gcc printed nothing; re-running it on the console:)"
            if r.returncode >= 0xC0000000 or r.returncode < 0:
                msg += "\n(exit code looks like a Windows crash: a DLL problem in gcc itself, not in the code under test)"
            if not (r.stderr or r.stdout).strip():
                print("        [%s step failed, exit code %d] %s" % (what, r.returncode, msg))
                print("        command: " + " ".join(cmd))
                sys.stdout.flush()
                subprocess.run(cmd, env=env)
                msg = "(see the console output above)"
            return None, "%s step failed, gcc exit code %d\n%s" % (what, r.returncode, msg)
    return exe, ""

def check(name, ok, extra=""):
    global FAIL
    print(("  PASS  " if ok else "  FAIL  ") + name)
    if extra and not ok:
        print("        " + extra.strip().replace("\n", "\n        "))
    FAIL += 0 if ok else 1

with tempfile.TemporaryDirectory() as tmp:
    open(os.path.join(tmp, "stm32h5xx_hal.h"), "w").write("#define FLASH_BASE 0x08000000UL\n")

    print("[1] 256 KB chip, every NUM = 1")
    exe, err = build(tmp, [])
    check("compiles (all _Static_assert pass)", exe is not None, err)
    if exe:
        got = dict(l.split() for l in subprocess.run([exe], capture_output=True, text=True).stdout.splitlines())
        exp = {"RULE": "0803E000", "PAYLOAD": "0803C000", "RETAIN": "0803A000", "RETAIN_BK": "08038000",
               "CERT": "08036000", "CONFIG": "08034000", "DATA_LOW": "08034000",
               "SECURITY": "08032000", "FW_LIMIT": "08032000"}
        for k, v in exp.items():
            check("%-9s = 0x%s" % (k, v), got.get(k) == v, "got %s" % got.get(k))

    print("[2] Config NUM = 2 moves Security down with it")
    exe, err = build(tmp, ["SPLC_FLASH_STORE_CONFIG_NUM=2"])
    check("compiles", exe is not None, err)
    if exe:
        got = dict(l.split() for l in subprocess.run([exe], capture_output=True, text=True).stdout.splitlines())
        check("CONFIG = 0x08032000", got.get("CONFIG") == "08032000")
        check("SECURITY = 0x08030000", got.get("SECURITY") == "08030000")

    print("[3] must be REJECTED at compile time")
    # 16 data sectors fill bank 2 exactly: the old asserts pass, the Security sector would leave bank 2.
    exe, err = build(tmp, ["SPLC_FLASH_STORE_CONFIG_NUM=11"])
    check("data area + Security sector > bank 2", exe is None and "plus the Security sector" in err)

print("\nTOTAL FAIL = %d" % FAIL)
sys.exit(1 if FAIL else 0)