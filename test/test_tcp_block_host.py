#!/usr/bin/env python3
"""TCP client theo SỐ KHỐI (D2): dịch plc_tcp_client.c THẬT với TCP_BLOCKS = 1, 2, 3, 8 (ASan/UBSan).
Địa chỉ/stride so với công thức Python độc lập (layout_formulas.tcp); ghi thanh ghi đầu và cuối của từng
khối rồi COMMIT, đọc lại, Flash export/import, ghi vượt cửa sổ bị từ chối.
python3 test/test_tcp_blocks_host.py"""
import pathlib, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from layout_formulas import tcp as tcp_formula          # công thức Python độc lập với code C

LIB = HERE.parent / "simple_plc"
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

#define N   PLC_TCP_BLOCKS
#define S   PLC_TCP_BLOCK_REGS
#define WIN (N * S)
static int bad;
static void res(const char *name, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", name); bad += !ok; }

static void put(uint16_t *r, const char *s)
{
    for (size_t i = 0; s[i]; i++) r[i / 2] |= (uint16_t)((uint8_t)s[i] << ((i & 1) ? 0 : 8));
}

/* One valid enabled block; every block differs (port, host). The template fills the field to its last char. */
static void make_block(uint16_t *b, unsigned k)
{
    char host[32], tmpl[SPLC_TCP_TEMPLATE_CHARS + 1];
    memset(b, 0, S * sizeof(uint16_t));
    b[SPLC_TCP_OFF_CONTROL] = SPLC_TCP_CTRL_ENABLE_BIT | (SPLC_TCP_PAYLOAD_CUSTOM << SPLC_TCP_CTRL_PAYLOAD_SHIFT);
    b[SPLC_TCP_OFF_REMOTE_PORT] = (uint16_t)(1000U + k);
    b[SPLC_TCP_OFF_RECONNECT_DELAY] = 1; b[SPLC_TCP_OFF_INTERVAL] = 1;
    for (int i = SPLC_TCP_OFF_TRIG_TAG; i <= SPLC_TCP_OFF_ERROR_TAG; i++) b[i] = SPLC_TCP_TAG_NONE;
    b[SPLC_TCP_OFF_TAG_COUNT] = 1;
    for (int i = 0; i < SPLC_TCP_MAX_TAGS; i++) b[SPLC_TCP_OFF_TAG_INDICES + i] = (uint16_t)(i == 0 ? 1 : SPLC_TCP_TAG_NONE);
    snprintf(host, sizeof host, "h%u.example", k);
    put(&b[SPLC_TCP_OFF_REMOTE_HOST], host);
    memset(tmpl, 'a' + (int)(k % 26), SPLC_TCP_TEMPLATE_CHARS); tmpl[SPLC_TCP_TEMPLATE_CHARS] = 0;
    put(&b[SPLC_TCP_OFF_TEMPLATE], tmpl);
}

int main(void)
{
    static uint16_t img[WIN], rd[WIN], tmp[WIN];
    uint8_t *flash = malloc(PLC_TCP_FLASH_SIZE + 32U);
    uint8_t *want_flash = malloc(PLC_TCP_FLASH_SIZE);
    if (!flash || !want_flash) return 2;

    printf("GEOM %u %u %u %u %u %u %u %u %u %u %u\n", N, S, (unsigned)PLC_TCP_BASE, (unsigned)PLC_TCP_FLASH_SIZE,
           (unsigned)SPLC_TCP_OFF_TAG_INDICES, (unsigned)SPLC_TCP_OFF_REMOTE_HOST, (unsigned)SPLC_TCP_OFF_HEARTBEAT,
           (unsigned)SPLC_TCP_OFF_REGISTRATION, (unsigned)SPLC_TCP_OFF_TEMPLATE, (unsigned)SPLC_TCP_TEMPLATE_REGS,
           (unsigned)SPLC_TCP_MAX_TAGS);

    for (unsigned k = 0; k < N; k++) make_block(&img[k * S], k);
    plc_tcp_client_init();
    res("boot: active count = 0", plc_tcp_client_active_count() == 0);

    /* Per block: first register alone, the middle, last register alone (FC06 style), so both ends are reached. */
    int wr_ok = 1;
    for (unsigned k = 0; k < N; k++) {
        const unsigned o = k * S;
        wr_ok &= plc_tcp_client_write((uint16_t)o, 1, &img[o]) == PLC_TCP_WRITE_OK;
        wr_ok &= plc_tcp_client_write((uint16_t)(o + 1U), (uint16_t)(S - 2U), &img[o + 1U]) == PLC_TCP_WRITE_OK;
        wr_ok &= plc_tcp_client_write((uint16_t)(o + S - 1U), 1, &img[o + S - 1U]) == PLC_TCP_WRITE_OK;
    }
    res("write: first, middle and last register of every block accepted", wr_ok);
    res("last register of the last block is non-zero (test reaches the window end)", img[WIN - 1U] != 0);

    plc_tcp_client_read(0, WIN, rd);
    res("draft does not touch the running blocks", plc_tcp_client_active_count() == 0);
    res("validate: every block ok", plc_tcp_client_validate_draft());
    plc_tcp_client_commit_draft();
    res("read-back: whole window equals what was written", plc_tcp_client_read(0, WIN, rd) && memcmp(rd, img, sizeof img) == 0);
    {
        uint16_t last = 0;
        res("read-back: last register alone", plc_tcp_client_read((uint16_t)(WIN - 1U), 1, &last) && last == img[WIN - 1U]);
    }
    res("active count = number of blocks", plc_tcp_client_active_count() == N);

    /* Outside the window: refused, nothing changes. */
    res("write at window end refused", plc_tcp_client_write((uint16_t)WIN, 1, img) == PLC_TCP_WRITE_BAD_ADDRESS);
    res("write straddling window end refused", plc_tcp_client_write((uint16_t)(WIN - 1U), 2, img) == PLC_TCP_WRITE_BAD_ADDRESS);
    res("write with offset+quantity overflow refused", plc_tcp_client_write(0xFFFFU, 2, img) == PLC_TCP_WRITE_BAD_ADDRESS);
    res("read at window end refused", !plc_tcp_client_read((uint16_t)WIN, 1, tmp));
    res("read straddling window end refused", !plc_tcp_client_read((uint16_t)(WIN - 1U), 2, tmp));
    res("after refused writes: validate ok, nothing drafted", plc_tcp_client_validate_draft());
    plc_tcp_client_commit_draft();
    res("after refused writes: window unchanged", plc_tcp_client_read(0, WIN, rd) && memcmp(rd, img, sizeof img) == 0);

    /* Flash image = N x stride x 2 bytes, big-endian, guard bytes intact. */
    memset(flash, 0xAA, PLC_TCP_FLASH_SIZE + 32U);
    plc_tcp_client_export(flash + 16);
    for (unsigned i = 0; i < WIN; i++) { want_flash[2U * i] = (uint8_t)(img[i] >> 8); want_flash[2U * i + 1U] = (uint8_t)img[i]; }
    res("flash size = blocks x stride x 2", PLC_TCP_FLASH_SIZE == N * S * 2U);
    res("flash export = big-endian image of the window", memcmp(flash + 16, want_flash, PLC_TCP_FLASH_SIZE) == 0);
    {
        int guard = 1;
        for (unsigned i = 0; i < 16; i++) guard &= flash[i] == 0xAA && flash[16U + PLC_TCP_FLASH_SIZE + i] == 0xAA;
        res("flash export writes no byte outside its size", guard);
    }
    plc_tcp_client_clear_all();
    res("clear_all: window all zero, active count 0",
        plc_tcp_client_read(0, WIN, rd) && plc_tcp_client_active_count() == 0 && ({ int z = 1; for (unsigned i = 0; i < WIN; i++) z &= rd[i] == 0; z; }));
    res("flash import accepted", plc_tcp_client_import(flash + 16));
    res("flash import: window equals the original", plc_tcp_client_read(0, WIN, rd) && memcmp(rd, img, sizeof img) == 0);
    res("flash import: active count = number of blocks", plc_tcp_client_active_count() == N);

    /* A bad register in the LAST block must refuse the whole import and apply nothing. */
    memcpy(want_flash, flash + 16, PLC_TCP_FLASH_SIZE);
    want_flash[2U * ((N - 1U) * S + SPLC_TCP_OFF_RESERVED0) + 1U] = 1;
    plc_tcp_client_clear_all();
    res("flash import with reserved register set in last block refused", !plc_tcp_client_import(want_flash));
    res("refused import applied nothing", plc_tcp_client_read(0, WIN, rd) && plc_tcp_client_active_count() == 0);

    free(flash); free(want_flash);
    printf("DONE %d\n", bad);
    return bad ? 1 : 0;
}
"""

fails = 0
def check(name, ok, extra=""):
    global fails
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else extra)

def run_case(d, label, blocks, **cfg):
    exe = d / f"t_{label}"
    flags = [f"-DSPLC_CFG_TCP_BLOCKS={blocks}"] + [f"-DSPLC_CFG_{k}={v}" for k, v in cfg.items()]
    r = subprocess.run(["gcc", "-std=gnu11", "-g", "-Wall", "-Wextra", "-Werror", "-Wno-pedantic",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=all", f"-I{d}", *[f"-I{i}" for i in INC],
                        *flags, str(d / "main.c"), *map(str, SRC), "-o", str(exe)], capture_output=True, text=True)
    if r.returncode:
        check(f"[{label}] dịch được", False, r.stderr[:1500]); return
    p = subprocess.run([str(exe)], capture_output=True, text=True)
    lines = p.stdout.splitlines()
    geom = next((l.split()[1:] for l in lines if l.startswith("GEOM")), None)
    if geom is None:
        check(f"[{label}] chạy được", False, (p.stdout + p.stderr)[:1500]); return
    n, stride, base, flash, o_tags, o_host, o_hb, o_reg, o_tmpl, tmpl_regs, tags = map(int, geom)
    # Công thức Python độc lập: stride/offset phải khớp code C.
    tags_cfg = cfg.get("TCP_TAGS", 8)
    host_c, hb_c = cfg.get("TCP_HOST_CHARS", 63), cfg.get("TCP_HB_CHARS", 15)
    reg_c, tmpl_c = cfg.get("TCP_REG_CHARS", 31), cfg.get("TCP_TMPL_CHARS", 255)
    py_stride, py_f = tcp_formula(tags_cfg, host_c, hb_c, reg_c, tmpl_c)
    check(f"[{label}] số khối = {blocks}", n == blocks, f"-> {n}")
    check(f"[{label}] stride = công thức ({py_stride})", stride == py_stride, f"-> {stride}")
    check(f"[{label}] offset tags/host/heartbeat/registration/template = công thức",
          (o_tags, o_host, o_hb, o_reg, o_tmpl) == tuple(py_f[k][0] for k in ("tags", "host", "heartbeat", "registration", "template")),
          f"-> {(o_tags, o_host, o_hb, o_reg, o_tmpl)}")
    check(f"[{label}] số thanh ghi template = công thức", tmpl_regs == py_f["template"][1], f"-> {tmpl_regs}")
    check(f"[{label}] Flash = số khối x stride x 2 = {blocks * py_stride * 2}", flash == blocks * py_stride * 2, f"-> {flash}")
    check(f"[{label}] khối k bắt đầu ở base + k x stride; cửa sổ kết thúc ở {base + blocks * py_stride - 1:#06x}",
          base == 0x3C00 and all(base + k * stride == 0x3C00 + k * py_stride for k in range(blocks)))
    for l in lines:
        if l.startswith(("PASS", "FAIL")):
            ok = l.startswith("PASS")
            check(f"[{label}] {l[5:]}", ok)
    check(f"[{label}] chương trình C thoát 0, ASan/UBSan sạch", p.returncode == 0 and "DONE 0" in lines, (p.stderr or p.stdout)[-1500:])

with tempfile.TemporaryDirectory() as tmp:
    d = pathlib.Path(tmp)
    for n, t in STUBS.items():
        (d / n).write_text(t)
    (d / "main.c").write_text(MAIN)
    for nb in (1, 2, 3, 8):
        run_case(d, f"{nb}-khối", nb)
    run_case(d, "3-khối-13tag", 3, TCP_TAGS=13)
    run_case(d, "3-khối-chuỗi-khác", 3, TCP_HOST_CHARS=31, TCP_HB_CHARS=16, TCP_REG_CHARS=32, TCP_TMPL_CHARS=127)

# Khóa tạm LT_NOW của TCP_BLOCKS phải đã được gỡ (nếu còn, board khai số khối khác 2 sẽ không build được).
src = (LIB / "services/plc_modbus_cfg/plc_modbus_cfg.c").read_text()
check("plc_modbus_cfg.c không còn LT_NOW(SPLC_CFG_TCP_BLOCKS", "LT_NOW(SPLC_CFG_TCP_BLOCKS" not in src)

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)