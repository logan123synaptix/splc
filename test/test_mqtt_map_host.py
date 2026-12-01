#!/usr/bin/env python3
"""
test_mqtt_map_host.py - host test of the MQTT Modbus map v2 in splc_mqtt_wire.h.

What it checks (all against an INDEPENDENT table typed in below from the App team's map,
not derived from the header):
  1. the two copies of splc_mqtt_wire.h are byte-identical
  2. every constant of the map and sizeof/offsetof of the two wire structs, read by compiling
     a tiny C program with gcc (so the header's own _Static_asserts run too)
  3. the last address of every window (0x297F, 0x2D7F, 0x2DDF, 0x2DFF, 0x2E46, 0x2E65)
  4. windows do not overlap and the unmapped gap 0x2E47..0x2E5F stays 25 registers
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
SUB = os.path.join(REPO, "simple_plc", "services", "plc_mqtt_sub", "plc_mqtt_sub.h")

# ----------------------------------------------------------------------------
# Expected map (typed from the App team's table, NOT read from the header)
# ----------------------------------------------------------------------------
EXPECT = {
    "SPLC_MQTT_MAX_TELEMETRY_BLOCKS": 8,
    "SPLC_MODBUS_REG_MQTT_PUB_BASE": 0x2000,
    "SPLC_MQTT_PUB_HEADER_REGS": 48,
    "SPLC_MQTT_PUB_HEADER_BYTES": 96,
    "SPLC_MQTT_PUB_TEMPLATE_REGS": 256,
    "SPLC_MQTT_REGS_PER_BLOCK": 304,
    "SPLC_MQTT_BYTES_PER_BLOCK": 608,
    "SPLC_MQTT_PUB_REGS": 2432,
    "SPLC_MQTT_MAX_TOPIC_CHARS": 64,
    "SPLC_MQTT_MAX_TEMPLATE_CHARS": 512,
    "SPLC_MQTT_MAX_TAGS_PER_BLOCK": 8,
    "SPLC_MODBUS_REG_MQTT_SUB_BASE": 0x2980,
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
    "SPLC_MODBUS_REG_MQTT_BROKER_BASE": 0x2D80,
    "SPLC_MQTT_BROKER_CONFIG_REGS": 96,
    "SPLC_MQTT_BROKER_CONFIG_BYTES": 192,
    "SPLC_MQTT_BROKER_HOST_MAX_CHARS": 64,
    "SPLC_MQTT_BROKER_CRED_MAX_CHARS": 32,
    "SPLC_MODBUS_REG_MQTT_WILL_BASE": 0x2DE0,
    "SPLC_MQTT_WILL_REGS": 32,
    "SPLC_MODBUS_REG_MQTT_TLS_BASE": 0x2E00,
    "SPLC_MQTT_TLS_STAGING_REGS": 64,
    "SPLC_MQTT_TLS_READ_REGS": 71,
    "SPLC_MODBUS_REG_MQTT_COMMIT_BASE": 0x2E60,
    "SPLC_MQTT_COMMIT_REGS": 6,
    "SPLC_MQTT_COMMIT_REG_MAGIC": 0,
    "SPLC_MQTT_COMMIT_REG_STATUS": 1,
    "SPLC_MQTT_COMMIT_REG_ERROR": 2,
    "SPLC_MQTT_COMMIT_REG_ACTIVE_PUB": 3,
    "SPLC_MQTT_COMMIT_REG_ACTIVE_SUB": 4,
    "SPLC_MQTT_COMMIT_MAGIC": 0xA5A5,
    # struct layout
    "sizeof(SPLC_MqttTelemetryBlock_t)": 608,
    "offsetof(SPLC_MqttTelemetryBlock_t, topic)": 32,
    "offsetof(SPLC_MqttTelemetryBlock_t, payload_template)": 96,
    "sizeof(SPLC_MqttBrokerConfig_t)": 192,
    "offsetof(SPLC_MqttBrokerConfig_t, status_flags)": 168,
}

# plc_mqtt_tls.h: absolute register address = PLC_MQTT_TLS_BASE + offset, from the App table
TLS_EXPECT = {
    "PLC_MQTT_TLS_BASE": 0x2E00,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_ACK": 0x2E40,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_STATUS": 0x2E41,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_COMMIT": 0x2E42,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_MASK": 0x2E43,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_CRC_ROOT": 0x2E44,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_CRC_CERT": 0x2E45,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_REG_CRC_KEY": 0x2E46,
    "PLC_MQTT_TLS_STAGING_REGS": 64,
    "PLC_MQTT_TLS_REGS": 68,
    "PLC_MQTT_TLS_READ_REGS": 71,
    "PLC_MQTT_TLS_COMMIT_MAGIC": 0xA5A5,
    "PLC_MQTT_TLS_BASE + PLC_MQTT_TLS_READ_REGS - 1": 0x2E46,
}

# plc_mqtt_sub.h: from the App table (block i = 0x2980 + 0x80 * i, pin = 16 registers, key 24 chars)
SUB_EXPECT = {
    "PLC_MQTT_SUB_BASE": 0x2980,
    "PLC_MQTT_SUB_BLOCKS": 8,
    "PLC_MQTT_SUB_BLOCK_REGS": 128,
    "PLC_MQTT_SUB_USED_REGS": 88,
    "PLC_MQTT_SUB_RESERVED_REGS": 40,
    "PLC_MQTT_SUB_REGS": 1024,
    "PLC_MQTT_SUB_BASE + PLC_MQTT_SUB_REGS - 1": 0x2D7F,
    "PLC_MQTT_SUB_BASE + 7 * PLC_MQTT_SUB_BLOCK_REGS": 0x2D00,
    "PLC_MQTT_SUB_FLASH_SIZE": 1408,
    "PLC_MQTT_SUB_OFF_FLAGS": 0,
    "PLC_MQTT_SUB_OFF_TIMEOUT": 2,
    "PLC_MQTT_SUB_OFF_PIN_COUNT": 4,
    "PLC_MQTT_SUB_OFF_TOPIC": 8,
    "PLC_MQTT_SUB_TOPIC_REGS": 16,
    "PLC_MQTT_SUB_OFF_PINS": 24,
    "PLC_MQTT_SUB_PIN_REGS": 16,
    "PLC_MQTT_SUB_PIN_OFF_TAG": 0,
    "PLC_MQTT_SUB_PIN_OFF_TYPE": 1,
    "PLC_MQTT_SUB_PIN_OFF_DEFAULT": 2,
    "PLC_MQTT_SUB_PIN_OFF_KEY": 4,
    "PLC_MQTT_SUB_KEY_REGS": 12,
    "PLC_MQTT_SUB_KEY_CHARS": 24,
    "PLC_MQTT_SUB_MAX_PINS": 4,
    "PLC_MQTT_SUB_PAYLOAD_MAX": 480,
    "PLC_MQTT_SUB_TOPIC_MAX": 32,
    "PLC_MQTT_SUB_OFF_PINS + 3 * PLC_MQTT_SUB_PIN_REGS + PLC_MQTT_SUB_PIN_REGS - 1": 87,   # last used register
    "PLC_MQTT_SUB_CAP_MQTT_SUB": 0x20,
}

# last register of every window, from the App table
LAST_ADDR = [
    ("pub",    "SPLC_MODBUS_REG_MQTT_PUB_BASE",    "SPLC_MQTT_PUB_REGS",          0x297F),
    ("sub",    "SPLC_MODBUS_REG_MQTT_SUB_BASE",    "SPLC_MQTT_SUB_REGS",          0x2D7F),
    ("broker", "SPLC_MODBUS_REG_MQTT_BROKER_BASE", "SPLC_MQTT_BROKER_CONFIG_REGS", 0x2DDF),
    ("will",   "SPLC_MODBUS_REG_MQTT_WILL_BASE",   "SPLC_MQTT_WILL_REGS",         0x2DFF),
    ("tls",    "SPLC_MODBUS_REG_MQTT_TLS_BASE",    "SPLC_MQTT_TLS_READ_REGS",     0x2E46),
    ("commit", "SPLC_MODBUS_REG_MQTT_COMMIT_BASE", "SPLC_MQTT_COMMIT_REGS",       0x2E65),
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


def run_probe_checks(header_path, header_name, expect, stub_defs, wire_dir, workdir, neutral=False):
    """Compile a probe that includes `header_name` (with a stub splc_opt.h) and compare every
    expression of `expect` with the value the C compiler computes."""
    fails, n = [], 0
    stub = os.path.join(workdir, "stub")
    os.makedirs(stub, exist_ok=True)
    with open(os.path.join(stub, "splc_opt.h"), "w") as f:
        f.write(stub_defs)
    names = list(expect)
    src = ["#include <stdio.h>", '#include "%s"' % header_name, "int main(void){"]
    for i, nm in enumerate(names):
        src.append('printf("%%d:%%ld\\n",%d,(long)(%s));' % (i, nm))
    src.append("return 0;}")
    c, exe = os.path.join(workdir, "pprobe.c"), os.path.join(workdir, "pprobe")
    open(c, "w").write("\n".join(src))
    cmd = ["gcc", "-std=c11", "-Wall", "-I", stub, "-I", wire_dir, "-I", os.path.dirname(header_path), c, "-o", exe]
    if neutral:
        cmd.insert(2, "-D_Static_assert(a,b)=")
    r = subprocess.run(cmd, capture_output=True, text=True)
    n += 1
    if r.returncode != 0:
        fails.append("%s compile failed: %s" % (header_name, (r.stderr.strip().splitlines() or ["?"])[0]))
        return fails, n
    got = {}
    for line in subprocess.run([exe], capture_output=True, text=True).stdout.splitlines():
        i, v = line.split(":")
        got[names[int(i)]] = int(v)
    for nm, want in expect.items():
        n += 1
        if got.get(nm) != want:
            fails.append("%s = %s, expected %s" % (nm, got.get(nm), want))
    return fails, n


TLS_STUB = "#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_TLS_CERT_ENABLE 1\n"
SUB_STUB = "#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_SUB_ENABLE 1\n#define SPLC_MQTT_SUB_FIFO_DEPTH 1\n"


def run_tls_checks(path, wire_dir, workdir, neutral=False):
    return run_probe_checks(path, "plc_mqtt_tls.h", TLS_EXPECT, TLS_STUB, wire_dir, workdir, neutral)


def run_sub_checks(path, wire_dir, workdir, neutral=False):
    return run_probe_checks(path, "plc_mqtt_sub.h", SUB_EXPECT, SUB_STUB, wire_dir, workdir, neutral)


# ----------------------------------------------------------------------------
# Mutations: (description, old text, new text, apply_to)  apply_to: "both" | "doc"
# ----------------------------------------------------------------------------
MUTATIONS = [
    ("commit ACTIVE_PUB reg 3 -> 2",   "#define SPLC_MQTT_COMMIT_REG_ACTIVE_PUB       3", "#define SPLC_MQTT_COMMIT_REG_ACTIVE_PUB       2", "both"),
    ("commit ACTIVE_SUB reg 4 -> 5",   "#define SPLC_MQTT_COMMIT_REG_ACTIVE_SUB       4", "#define SPLC_MQTT_COMMIT_REG_ACTIVE_SUB       5", "both"),
    ("pub header 48 -> 32 regs",        "#define SPLC_MQTT_PUB_HEADER_REGS             48",
                                        "#define SPLC_MQTT_PUB_HEADER_REGS             32", "both"),
    ("template 256 -> 128 regs",        "#define SPLC_MQTT_PUB_TEMPLATE_REGS           256",
                                        "#define SPLC_MQTT_PUB_TEMPLATE_REGS           128", "both"),
    ("sub base 0x2980 -> 0x2981",       "#define SPLC_MODBUS_REG_MQTT_SUB_BASE         0x2980",
                                        "#define SPLC_MODBUS_REG_MQTT_SUB_BASE         0x2981", "both"),
    ("pin 16 -> 10 regs",               "#define SPLC_MQTT_SUB_PIN_REGS                16",
                                        "#define SPLC_MQTT_SUB_PIN_REGS                10", "both"),
    ("key 12 -> 6 regs",                "#define SPLC_MQTT_SUB_KEY_REGS                12",
                                        "#define SPLC_MQTT_SUB_KEY_REGS                6", "both"),
    ("struct template 512 -> 128",      "char     payload_template[SPLC_MQTT_MAX_TEMPLATE_CHARS];",
                                        "char     payload_template[128];", "both"),
    ("broker base 0x2D80 -> 0x2D90",    "#define SPLC_MODBUS_REG_MQTT_BROKER_BASE      0x2D80",
                                        "#define SPLC_MODBUS_REG_MQTT_BROKER_BASE      0x2D90", "both"),
    ("will 32 -> 16 regs",              "#define SPLC_MQTT_WILL_REGS                   32",
                                        "#define SPLC_MQTT_WILL_REGS                   16", "both"),
    ("commit base 0x2E60 -> 0x2E40",    "#define SPLC_MODBUS_REG_MQTT_COMMIT_BASE      0x2E60",
                                        "#define SPLC_MODBUS_REG_MQTT_COMMIT_BASE      0x2E40", "both"),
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
    ("topic 64 -> 16 chars",            "#define SPLC_MQTT_MAX_TOPIC_CHARS             64",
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
                                       "#define PLC_MQTT_TLS_BASE             0x2E01U"),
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


SUB_MUTATIONS = [
    ('sub base back to 0x0D80',
     '#define PLC_MQTT_SUB_BASE          ((unsigned)SPLC_MODBUS_REG_MQTT_SUB_BASE)',
     '#define PLC_MQTT_SUB_BASE          0x0D80U'),
    ('sub payload 480 -> 128',
     '#define PLC_MQTT_SUB_PAYLOAD_MAX   480U',
     '#define PLC_MQTT_SUB_PAYLOAD_MAX   128U'),
    ('sub flash 8x88 -> 8x128 regs',
     '(PLC_MQTT_SUB_BLOCKS * PLC_MQTT_SUB_USED_REGS * 2U)',
     '(PLC_MQTT_SUB_BLOCKS * PLC_MQTT_SUB_BLOCK_REGS * 2U)'),
    ('sub pins start at 22',
     '#define PLC_MQTT_SUB_OFF_PINS       24U',
     '#define PLC_MQTT_SUB_OFF_PINS       22U'),
    ('sub topic at 6',
     '#define PLC_MQTT_SUB_OFF_TOPIC      8U',
     '#define PLC_MQTT_SUB_OFF_TOPIC      6U'),
    ('sub timeout at 3',
     '#define PLC_MQTT_SUB_OFF_TIMEOUT    2U',
     '#define PLC_MQTT_SUB_OFF_TIMEOUT    3U'),
    ('sub pin count at 5',
     '#define PLC_MQTT_SUB_OFF_PIN_COUNT  4U',
     '#define PLC_MQTT_SUB_OFF_PIN_COUNT  5U'),
    ('sub pin key at 6',
     '#define PLC_MQTT_SUB_PIN_OFF_KEY     4U',
     '#define PLC_MQTT_SUB_PIN_OFF_KEY     6U'),
    ('sub pin type at 2',
     '#define PLC_MQTT_SUB_PIN_OFF_TYPE    1U',
     '#define PLC_MQTT_SUB_PIN_OFF_TYPE    2U'),
    ('sub default at 3',
     '#define PLC_MQTT_SUB_PIN_OFF_DEFAULT 2U',
     '#define PLC_MQTT_SUB_PIN_OFF_DEFAULT 3U'),
    ('sub topic chars 32 -> 24',
     '#define PLC_MQTT_SUB_TOPIC_MAX     32U',
     '#define PLC_MQTT_SUB_TOPIC_MAX     24U'),
    ('sub cap bit 0x20 -> 0x40',
     '#define PLC_MQTT_SUB_CAP_MQTT_SUB  0x00000020UL',
     '#define PLC_MQTT_SUB_CAP_MQTT_SUB  0x00000040UL'),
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

        # --- plc_mqtt_sub.h against the App table
        for mode, neutral in (("with _Static_asserts", False), ("table only (asserts off)", True)):
            d = os.path.join(tmp, "sub_real_%d" % neutral)
            os.makedirs(d)
            sf, sn = run_sub_checks(SUB, os.path.dirname(SVC), d, neutral)
            print("plc_mqtt_sub.h [%s]: %d checks, %d failed" % (mode, sn, len(sf)))
            for f in sf:
                print("  FAIL:", f)
            if sf:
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

        # --- Sub mutations: copy the Sub header, change it, probe with the REAL wire header
        stext = open(SUB, encoding="utf-8").read()
        sc_table = sc_assert = 0
        for i, (desc, old, new) in enumerate(SUB_MUTATIONS):
            if stext.count(old) != 1:
                print("  SUB MUTATION %2d SKIPPED (pattern found %d times): %s" % (i, stext.count(old), desc))
                ok = False
                continue
            res = {}
            for neutral in (False, True):
                d = os.path.join(tmp, "sm%d_%d" % (i, neutral))
                os.makedirs(os.path.join(d, "sub"))
                sp = os.path.join(d, "sub", "plc_mqtt_sub.h")
                open(sp, "w", encoding="utf-8").write(stext.replace(old, new, 1))
                f2, _ = run_sub_checks(sp, os.path.dirname(SVC), d, neutral)
                res[neutral] = f2
            t_ok, a_ok = bool(res[True]), bool(res[False])
            sc_table += t_ok
            sc_assert += a_ok
            if not t_ok:
                ok = False
            print("  SUB MUTATION %2d table:%-3s with-asserts:%-3s  %s" %
                  (i, "YES" if t_ok else "NO", "YES" if a_ok else "NO", desc))
        print("SUB mutations caught by the table: %d/%d, with asserts on: %d/%d"
              % (sc_table, len(SUB_MUTATIONS), sc_assert, len(SUB_MUTATIONS)))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print("ALL PASS" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())