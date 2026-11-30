#!/usr/bin/env python3
"""
test_mqtt_map_host.py - host test of the MQTT Modbus map v2 in splc_mqtt_wire.h.

What it checks (all against an INDEPENDENT table typed in below from the App team's map,
not derived from the header):
  1. the two copies of splc_mqtt_wire.h are byte-identical
  2. every constant of the map and sizeof/offsetof of the two wire structs, read by compiling
     a tiny C program with gcc (so the header's own _Static_asserts run too)
  3. the last address of every window (0x28FF, 0x2CFF, 0x2D5F, 0x2D7F, 0x2DC6, 0x2DE5)
  4. windows do not overlap and the unmapped gap 0x2DC7..0x2DDF stays 25 registers
  5. the old windows (0x0C00.., 0x1800.., LEGACY/EXT telemetry) are gone from the header

Then it MUTATES the header (each mutation must make at least one check fail) to prove the
checks are not vacuous.

Run:  python3 test/test_mqtt_map_host.py
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
SVC = os.path.join(REPO, "simple_plc", "services", "plc_mqtt", "splc_mqtt_wire.h")
DOC = os.path.join(REPO, "simple_plc", "docs", "firmware", "splc_mqtt_wire.h")
TLS = os.path.join(REPO, "simple_plc", "services", "plc_mqtt_tls", "plc_mqtt_tls.h")

# ----------------------------------------------------------------------------
# Expected map (typed from the App team's table, NOT read from the header)
# ----------------------------------------------------------------------------
EXPECT = {
    "SPLC_MQTT_MAX_TELEMETRY_BLOCKS": 8,
    "SPLC_MODBUS_REG_MQTT_PUB_BASE": 0x2000,
    "SPLC_MQTT_PUB_HEADER_REGS": 32,
    "SPLC_MQTT_PUB_HEADER_BYTES": 64,
    "SPLC_MQTT_PUB_TEMPLATE_REGS": 256,
    "SPLC_MQTT_REGS_PER_BLOCK": 288,
    "SPLC_MQTT_BYTES_PER_BLOCK": 576,
    "SPLC_MQTT_PUB_REGS": 2304,
    "SPLC_MQTT_MAX_TOPIC_CHARS": 32,
    "SPLC_MQTT_MAX_TEMPLATE_CHARS": 512,
    "SPLC_MQTT_MAX_TAGS_PER_BLOCK": 8,
    "SPLC_MODBUS_REG_MQTT_SUB_BASE": 0x2900,
    "SPLC_MQTT_SUB_BLOCKS": 8,
    "SPLC_MQTT_SUB_BLOCK_REGS": 128,
    "SPLC_MQTT_SUB_USED_REGS": 88,
    "SPLC_MQTT_SUB_RESERVED_REGS": 40,
    "SPLC_MQTT_SUB_REGS": 1024,
    "SPLC_MQTT_SUB_TOPIC_REGS": 16,
    "SPLC_MQTT_SUB_PIN_REGS": 16,
    "SPLC_MQTT_SUB_KEY_REGS": 12,
    "SPLC_MQTT_SUB_KEY_CHARS": 24,
    "SPLC_MQTT_SUB_MAX_PINS": 4,
    "SPLC_MODBUS_REG_MQTT_BROKER_BASE": 0x2D00,
    "SPLC_MQTT_BROKER_CONFIG_REGS": 96,
    "SPLC_MQTT_BROKER_CONFIG_BYTES": 192,
    "SPLC_MQTT_BROKER_HOST_MAX_CHARS": 64,
    "SPLC_MQTT_BROKER_CRED_MAX_CHARS": 32,
    "SPLC_MODBUS_REG_MQTT_WILL_BASE": 0x2D60,
    "SPLC_MQTT_WILL_REGS": 32,
    "SPLC_MODBUS_REG_MQTT_TLS_BASE": 0x2D80,
    "SPLC_MQTT_TLS_STAGING_REGS": 64,
    "SPLC_MQTT_TLS_READ_REGS": 71,
    "SPLC_MODBUS_REG_MQTT_COMMIT_BASE": 0x2DE0,
    "SPLC_MQTT_COMMIT_REGS": 6,
    "SPLC_MQTT_COMMIT_REG_MAGIC": 0,
    "SPLC_MQTT_COMMIT_REG_STATUS": 1,
    "SPLC_MQTT_COMMIT_REG_ERROR": 2,
    "SPLC_MQTT_COMMIT_MAGIC": 0xA5A5,
    # struct layout
    "sizeof(SPLC_MqttTelemetryBlock_t)": 576,
    "offsetof(SPLC_MqttTelemetryBlock_t, topic)": 32,
    "offsetof(SPLC_MqttTelemetryBlock_t, payload_template)": 64,
    "sizeof(SPLC_MqttBrokerConfig_t)": 192,
    "offsetof(SPLC_MqttBrokerConfig_t, status_flags)": 168,
}

# plc_mqtt_tls.h: absolute register address = PLC_MQTT_TLS_BASE + offset, from the App table
TLS_EXPECT = {
    "PLC_MQTT_TLS_BASE": 0x2D80,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_ACK": 0x2DC0,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_STATUS": 0x2DC1,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_COMMIT": 0x2DC2,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_MASK": 0x2DC3,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_CRC_ROOT": 0x2DC4,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_CRC_CERT": 0x2DC5,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_CRC_KEY": 0x2DC6,
    "PLC_MQTT_TLS_STAGING_REGS": 64,
    "PLC_MQTT_TLS_REGS": 68,
    "PLC_MQTT_TLS_READ_REGS": 71,
    "PLC_MQTT_TLS_COMMIT_MAGIC": 0xA5A5,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_READ_REGS - 1": 0x2DC6,
}

# last register of every window, from the App table
LAST_ADDR = [
    ("pub",    "SPLC_MODBUS_REG_MQTT_PUB_BASE",    "SPLC_MQTT_PUB_REGS",          0x28FF),
    ("sub",    "SPLC_MODBUS_REG_MQTT_SUB_BASE",    "SPLC_MQTT_SUB_REGS",          0x2CFF),
    ("broker", "SPLC_MODBUS_REG_MQTT_BROKER_BASE", "SPLC_MQTT_BROKER_CONFIG_REGS", 0x2D5F),
    ("will",   "SPLC_MODBUS_REG_MQTT_WILL_BASE",   "SPLC_MQTT_WILL_REGS",         0x2D7F),
    ("tls",    "SPLC_MODBUS_REG_MQTT_TLS_BASE",    "SPLC_MQTT_TLS_READ_REGS",     0x2DC6),
    ("commit", "SPLC_MODBUS_REG_MQTT_COMMIT_BASE", "SPLC_MQTT_COMMIT_REGS",       0x2DE5),
]

FORBIDDEN_TOKENS = ["0x0C00", "0x0E00", "0x0D80", "0x1800", "0x1980", "0x0F00",
                    "LEGACY_TELEMETRY", "EXT_TELEMETRY", "TELEMETRY_BASE", "TELEMETRY_EXT_BASE"]


def read_consts(header_path, workdir, neutral=False):
    """Compile a C program that prints every name in EXPECT; returns (values, error).
    neutral=True removes the header's own _Static_asserts, so the table below is tested on its own."""
    names = list(EXPECT)
    src = ["#include <stddef.h>", "#include <stdio.h>",
           '#include "%s"' % os.path.basename(header_path), "int main(void){"]
    for n in names:
        src.append('printf("%s=%%ld\\n",(long)(%s));' % (n.replace('"', ''), n))
    src.append("return 0;}")
    c = os.path.join(workdir, "probe.c")
    exe = os.path.join(workdir, "probe")
    with open(c, "w") as f:
        f.write("\n".join(src))
    cmd = ["gcc", "-std=c11", "-Wall", "-I", os.path.dirname(header_path), c, "-o", exe]
    if neutral:
        cmd.insert(2, "-D_Static_assert(a,b)=")
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        return None, "compile failed: " + (r.stderr.strip().splitlines() or ["?"])[0]
    out = subprocess.run([exe], capture_output=True, text=True).stdout
    vals = {}
    for line in out.splitlines():
        k, v = line.rsplit("=", 1)
        vals[k] = int(v)
    return vals, None


def run_checks(svc, doc, workdir, neutral=False):
    """Returns the list of failure strings (empty = all checks passed) and the check count."""
    fails, n = [], 0

    def check(cond, msg):
        nonlocal n
        n += 1
        if not cond:
            fails.append(msg)

    a = open(svc, "rb").read()
    b = open(doc, "rb").read()
    check(a == b, "the two copies of splc_mqtt_wire.h differ")

    vals, err = read_consts(svc, workdir, neutral)
    check(err is None, err or "")
    if vals is None:
        return fails, n

    for name, want in EXPECT.items():
        got = vals.get(name)
        check(got == want, "%s = %s, expected %s" % (name, got, want))

    ends = {}
    for tag, base, regs, want_last in LAST_ADDR:
        last = vals[base] + vals[regs] - 1
        ends[tag] = (vals[base], last)
        check(last == want_last, "%s window ends at 0x%04X, expected 0x%04X" % (tag, last, want_last))

    # windows in address order must not overlap
    order = ["pub", "sub", "broker", "will", "tls", "commit"]
    for x, y in zip(order, order[1:]):
        check(ends[x][1] < ends[y][0], "%s overlaps %s" % (x, y))
    # contiguous up to the end of TLS, then exactly the 25-register gap before the commit block
    for x, y in zip(order[:4], order[1:5]):
        check(ends[x][1] + 1 == ends[y][0], "gap between %s and %s" % (x, y))
    check(ends["commit"][0] - (ends["tls"][1] + 1) == 25, "gap before the commit block is not 25 registers")

    text = open(svc, encoding="utf-8").read()
    # strip comments so a mention of an old address in an explanation does not count
    code = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    for tok in FORBIDDEN_TOKENS:
        check(tok not in code, "old window token still in the header code: " + tok)
    return fails, n


def run_tls_checks(tls_path, wire_dir, workdir, neutral=False):
    """Compile a probe that includes plc_mqtt_tls.h (with a stub splc_opt.h) and compare."""
    fails, n = [], 0
    stub = os.path.join(workdir, "stub")
    os.makedirs(stub, exist_ok=True)
    with open(os.path.join(stub, "splc_opt.h"), "w") as f:
        f.write("#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_TLS_CERT_ENABLE 1\n")
    names = list(TLS_EXPECT)
    src = ["#include <stdio.h>", '#include "plc_mqtt_tls.h"', "int main(void){"]
    for nm in names:
        src.append('printf("%%d:%%ld\\n",%d,(long)(%s));' % (names.index(nm), nm))
    src.append("return 0;}")
    c, exe = os.path.join(workdir, "tprobe.c"), os.path.join(workdir, "tprobe")
    open(c, "w").write("\n".join(src))
    cmd = ["gcc", "-std=c11", "-Wall", "-I", stub, "-I", wire_dir, "-I", os.path.dirname(tls_path), c, "-o", exe]
    if neutral:
        cmd.insert(2, "-D_Static_assert(a,b)=")
    r = subprocess.run(cmd, capture_output=True, text=True)
    n += 1
    if r.returncode != 0:
        fails.append("tls compile failed: " + (r.stderr.strip().splitlines() or ["?"])[0])
        return fails, n
    got = {}
    for line in subprocess.run([exe], capture_output=True, text=True).stdout.splitlines():
        i, v = line.split(":")
        got[names[int(i)]] = int(v)
    for nm, want in TLS_EXPECT.items():
        n += 1
        if got.get(nm) != want:
            fails.append("%s = %s, expected %s" % (nm, got.get(nm), want))
    return fails, n


# ----------------------------------------------------------------------------
# Mutations: (description, old text, new text, apply_to)  apply_to: "both" | "doc"
# ----------------------------------------------------------------------------
MUTATIONS = [
    ("template 256 -> 128 regs",        "#define SPLC_MQTT_PUB_TEMPLATE_REGS           256",
                                        "#define SPLC_MQTT_PUB_TEMPLATE_REGS           128", "both"),
    ("sub base 0x2900 -> 0x2901",       "#define SPLC_MODBUS_REG_MQTT_SUB_BASE         0x2900",
                                        "#define SPLC_MODBUS_REG_MQTT_SUB_BASE         0x2901", "both"),
    ("pin 16 -> 10 regs",               "#define SPLC_MQTT_SUB_PIN_REGS                16",
                                        "#define SPLC_MQTT_SUB_PIN_REGS                10", "both"),
    ("key 12 -> 6 regs",                "#define SPLC_MQTT_SUB_KEY_REGS                12",
                                        "#define SPLC_MQTT_SUB_KEY_REGS                6", "both"),
    ("struct template 512 -> 128",      "char     payload_template[SPLC_MQTT_MAX_TEMPLATE_CHARS];",
                                        "char     payload_template[128];", "both"),
    ("broker base 0x2D00 -> 0x2D10",    "#define SPLC_MODBUS_REG_MQTT_BROKER_BASE      0x2D00",
                                        "#define SPLC_MODBUS_REG_MQTT_BROKER_BASE      0x2D10", "both"),
    ("will 32 -> 16 regs",              "#define SPLC_MQTT_WILL_REGS                   32",
                                        "#define SPLC_MQTT_WILL_REGS                   16", "both"),
    ("commit base 0x2DE0 -> 0x2DC0",    "#define SPLC_MODBUS_REG_MQTT_COMMIT_BASE      0x2DE0",
                                        "#define SPLC_MODBUS_REG_MQTT_COMMIT_BASE      0x2DC0", "both"),
    ("commit magic 0xA5A5 -> 0x5A5A",   "#define SPLC_MQTT_COMMIT_MAGIC                0xA5A5",
                                        "#define SPLC_MQTT_COMMIT_MAGIC                0x5A5A", "both"),
    ("sub used 88 -> 87",               "#define SPLC_MQTT_SUB_USED_REGS               88",
                                        "#define SPLC_MQTT_SUB_USED_REGS               87", "both"),
    ("tls read 71 -> 70",               "#define SPLC_MQTT_TLS_READ_REGS               71",
                                        "#define SPLC_MQTT_TLS_READ_REGS               70", "both"),
    ("blocks 8 -> 4",                   "#define SPLC_MQTT_MAX_TELEMETRY_BLOCKS        8",
                                        "#define SPLC_MQTT_MAX_TELEMETRY_BLOCKS        4", "both"),
    ("sub blocks 8 -> 6",               "#define SPLC_MQTT_SUB_BLOCKS                  8",
                                        "#define SPLC_MQTT_SUB_BLOCKS                  6", "both"),
    ("topic 32 -> 16 chars",            "#define SPLC_MQTT_MAX_TOPIC_CHARS             32",
                                        "#define SPLC_MQTT_MAX_TOPIC_CHARS             16", "both"),
    ("old window token comes back",     "#define SPLC_MQTT_MAX_TAGS_PER_BLOCK          8",
                                        "#define SPLC_MQTT_MAX_TAGS_PER_BLOCK          8\n#define SPLC_MODBUS_REG_MQTT_TELEMETRY_BASE   0x0C00", "both"),
    ("docs copy drifts from services",  "#define SPLC_MQTT_SUB_MAX_PINS                4",
                                        "#define SPLC_MQTT_SUB_MAX_PINS                4 /* drift */", "doc"),
]

TLS_MUTATIONS = [
    ("tls base back to 0x0F00",        "#define PLC_MQTT_TLS_BASE             ((unsigned)SPLC_MODBUS_REG_MQTT_TLS_BASE)",
                                       "#define PLC_MQTT_TLS_BASE             0x0F00U"),
    ("tls base off by one",            "#define PLC_MQTT_TLS_BASE             ((unsigned)SPLC_MODBUS_REG_MQTT_TLS_BASE)",
                                       "#define PLC_MQTT_TLS_BASE             0x2D81U"),
    ("tls ACK offset 64 -> 65",        "#define PLC_MQTT_TLS_REG_ACK          64U",
                                       "#define PLC_MQTT_TLS_REG_ACK          65U"),
    ("tls STATUS offset 65 -> 66",     "#define PLC_MQTT_TLS_REG_STATUS       65U",
                                       "#define PLC_MQTT_TLS_REG_STATUS       66U"),
    ("tls COMMIT offset 66 -> 67",     "#define PLC_MQTT_TLS_REG_COMMIT       66U",
                                       "#define PLC_MQTT_TLS_REG_COMMIT       67U"),
    ("tls MASK offset 67 -> 66",       "#define PLC_MQTT_TLS_REG_MASK         67U",
                                       "#define PLC_MQTT_TLS_REG_MASK         66U"),
    ("tls CRC key offset 70 -> 71",    "#define PLC_MQTT_TLS_REG_CRC_KEY      70U",
                                       "#define PLC_MQTT_TLS_REG_CRC_KEY      71U"),
    ("tls writable regs 68 -> 64",     "#define PLC_MQTT_TLS_REGS             68U",
                                       "#define PLC_MQTT_TLS_REGS             64U"),
    ("tls magic 0xA5A5 -> 0x5A5A",     "#define PLC_MQTT_TLS_COMMIT_MAGIC     0xA5A5U",
                                       "#define PLC_MQTT_TLS_COMMIT_MAGIC     0x5A5AU"),
]


def main():
    ok = True
    tmp = tempfile.mkdtemp(prefix="mqttmap_")
    try:
        # --- the real headers must pass in both modes
        for mode, neutral in (("with _Static_asserts", False), ("table only (asserts off)", True)):
            base = os.path.join(tmp, "real_%d" % neutral)
            os.makedirs(base)
            fails, n = run_checks(SVC, DOC, base, neutral)
            print("real headers [%s]: %d checks, %d failed" % (mode, n, len(fails)))
            for f in fails:
                print("  FAIL:", f)
            if fails:
                ok = False

        # --- plc_mqtt_tls.h against the App table
        for mode, neutral in (("with _Static_asserts", False), ("table only (asserts off)", True)):
            d = os.path.join(tmp, "tls_real_%d" % neutral)
            os.makedirs(d)
            tf, tn = run_tls_checks(TLS, os.path.dirname(SVC), d, neutral)
            print("plc_mqtt_tls.h [%s]: %d checks, %d failed" % (mode, tn, len(tf)))
            for f in tf:
                print("  FAIL:", f)
            if tf:
                ok = False

        # --- every mutation must be caught by the TABLE alone (asserts off), and we also report
        #     whether the header's own _Static_asserts catch it.
        text = open(SVC, encoding="utf-8").read()
        caught_table = caught_assert = 0
        for i, (desc, old, new, where) in enumerate(MUTATIONS):
            if old not in text:
                print("  MUTATION %2d SKIPPED (pattern not found): %s" % (i, desc))
                ok = False
                continue
            res = {}
            for neutral in (False, True):
                d = os.path.join(tmp, "m%d_%d" % (i, neutral))
                os.makedirs(d)
                s_path = os.path.join(d, "splc_mqtt_wire.h")
                d_path = os.path.join(d, "doc_splc_mqtt_wire.h")
                mutated = text.replace(old, new, 1)
                open(s_path, "w", encoding="utf-8").write(mutated)
                open(d_path, "w", encoding="utf-8").write(mutated if where == "both" else text)
                f2, _ = run_checks(s_path, d_path, d, neutral)
                res[neutral] = f2
            t_ok, a_ok = bool(res[True]), bool(res[False])
            caught_table += t_ok
            caught_assert += a_ok
            if not t_ok:
                ok = False
            print("  MUTATION %2d table:%-3s static_assert:%-3s  %s" %
                  (i, "YES" if t_ok else "NO", "YES" if a_ok else "NO", desc))
        print("mutations caught by the table: %d/%d, by the header's _Static_asserts: %d/%d"
              % (caught_table, len(MUTATIONS), caught_assert, len(MUTATIONS)))

        # --- TLS mutations: copy the TLS header, change it, probe with the REAL wire header
        ttext = open(TLS, encoding="utf-8").read()
        tc_table = tc_assert = 0
        for i, (desc, old, new) in enumerate(TLS_MUTATIONS):
            if old not in ttext:
                print("  TLS MUTATION %2d SKIPPED (pattern not found): %s" % (i, desc))
                ok = False
                continue
            res = {}
            for neutral in (False, True):
                d = os.path.join(tmp, "tm%d_%d" % (i, neutral))
                os.makedirs(os.path.join(d, "tls"))
                tp = os.path.join(d, "tls", "plc_mqtt_tls.h")
                open(tp, "w", encoding="utf-8").write(ttext.replace(old, new, 1))
                f2, _ = run_tls_checks(tp, os.path.dirname(SVC), d, neutral)
                res[neutral] = f2
            t_ok, a_ok = bool(res[True]), bool(res[False])
            tc_table += t_ok
            tc_assert += a_ok
            if not t_ok:
                ok = False
            print("  TLS MUTATION %2d table:%-3s with-asserts:%-3s  %s" %
                  (i, "YES" if t_ok else "NO", "YES" if a_ok else "NO", desc))
        print("TLS mutations caught by the table: %d/%d, with asserts on: %d/%d"
              % (tc_table, len(TLS_MUTATIONS), tc_assert, len(TLS_MUTATIONS)))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print("ALL PASS" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())