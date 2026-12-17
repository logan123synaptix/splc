#!/usr/bin/env python3
"""MB_READ và MB_WRITE theo tham số (M2, lượt 4): dịch plc_mbm.c và plc_mbw.c THẬT, ghi khối qua draft,
COMMIT, đọc lại từng thanh ghi, Flash export/import, rồi so với công thức độc lập.
    python3 test/test_mb_params_host.py"""
import glob, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")

MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_mbm.h"
#include "plc_mbw.h"
#include "plc_tag.h"
#include "plc_tagtype.h"
#include "modbus_serial.h"
int32_t tag_read(uint16_t i) { (void)i; return 0; }
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
SPLC_TagKind tag_get_kind(uint16_t i) { return i < 256 ? TAG_VREG : TAG_NONE; }
bool plc_tagtype_is_real(uint16_t t) { (void)t; return false; }
bool modbus_rtu_master_init(modbus_rtu_master_t *m, const modbus_serial_port_t *p) { (void)m; (void)p; return true; }
bool modbus_rtu_master_read_fc(modbus_rtu_master_t *m, uint8_t u, uint8_t fc, uint16_t a, uint16_t n, uint32_t t) { (void)m; (void)u; (void)fc; (void)a; (void)n; (void)t; return false; }
bool modbus_rtu_master_write_fc(modbus_rtu_master_t *m, uint8_t u, uint8_t fc, uint16_t a, const uint16_t *v, uint16_t n, uint32_t t) { (void)m; (void)u; (void)fc; (void)a; (void)v; (void)n; (void)t; return false; }
modbus_master_state_t modbus_rtu_master_poll(modbus_rtu_master_t *m) { (void)m; return (modbus_master_state_t)0; }
void modbus_rtu_master_set_min_gap_ms(modbus_rtu_master_t *m, uint16_t g) { (void)m; (void)g; }
bool modbus_rtu_master_is_busy(const modbus_rtu_master_t *m) { (void)m; return false; }
const uint16_t *modbus_rtu_master_regs(const modbus_rtu_master_t *m) { (void)m; return NULL; }
modbus_master_error_t modbus_rtu_master_error(const modbus_rtu_master_t *m) { (void)m; return (modbus_master_error_t)0; }

#define HDR 16u
#define PINR 12u
static void mput(unsigned off, uint16_t v) { plc_mbm_write((uint16_t)off, 1, &v); }
static void wput(unsigned off, uint16_t v) { plc_mbw_write((uint16_t)off, 1, &v); }

int main(void) {
    plc_mbm_init(); plc_mbw_init();
    printf("LAYR %u %u %u %u %u %u\n", PLC_MBM_BLOCKS, PLC_MBM_BLOCK_REGS, PLC_MBM_REGS, PLC_MBM_FLASH_SIZE, PLC_MBM_MAX_PINS, (unsigned)PLC_MBM_BASE);
    printf("LAYW %u %u %u %u %u %u\n", PLC_MBW_BLOCKS, PLC_MBW_BLOCK_REGS, PLC_MBW_REGS, PLC_MBW_FLASH_SIZE, PLC_MBW_MAX_PINS, (unsigned)PLC_MBW_BASE);

    /* ---------- MB_READ: khối cuối, mọi pin ---------- */
    unsigned b = (PLC_MBM_BLOCKS - 1) * PLC_MBM_BLOCK_REGS;
    mput(b + 0, 1);
    mput(b + 1, (3u << 8) | 1u);
    mput(b + 2, 0); mput(b + 3, 16);
    mput(b + 4, 0); mput(b + 5, 1000);
    mput(b + 6, 0); mput(b + 7, 500);
    mput(b + 8, 0xFFFF); mput(b + 9, 0xFFFF); mput(b + 10, 0xFFFF);
    mput(b + 11, PLC_MBM_MAX_PINS); mput(b + 12, 0); mput(b + 13, 0xFFFF);
    for (unsigned i = 0; i < PLC_MBM_MAX_PINS; i++) {
        unsigned p = b + HDR + i * PINR;
        mput(p + 0, (uint16_t)(20 + i)); mput(p + 1, (uint16_t)i); mput(p + 2, 3 /*UINT16*/);
        mput(p + 3, 0); mput(p + 4, 0x3F80); mput(p + 5, 0);
    }
    int vr = plc_mbm_validate_draft();
    printf("VALIDR %d\n", vr);
    plc_mbm_commit_draft();
    uint16_t v[4];
    unsigned last = b + HDR + (PLC_MBM_MAX_PINS - 1) * PINR;
    plc_mbm_read((uint16_t)last, 3, v);
    printf("READR %u %u %u\n", v[0], v[1], v[2]);
    plc_mbm_read((uint16_t)PLC_MBM_REGS, 1, v);
    printf("PASTR_READ %u\n", v[0]);
    printf("PASTR_WRITE %d\n", (int)plc_mbm_write((uint16_t)PLC_MBM_REGS, 1, v));
    uint8_t *img = malloc(PLC_MBM_FLASH_SIZE);
    plc_mbm_export(img); plc_mbm_clear_all();
    int imp = plc_mbm_import(img);
    plc_mbm_read((uint16_t)last, 3, v);
    printf("IMPORTR %d %u %u %u\n", imp, v[0], v[1], v[2]);
    mput(b + 0, 1); mput(last + 2, 9);              /* pin cuối sai kiểu */
    int bad = plc_mbm_validate_draft(); plc_mbm_discard_draft();
    printf("BADPINR %d\n", bad);
    mput(b + 11, PLC_MBM_MAX_PINS + 1);             /* nhiều pin hơn số khai */
    int over = plc_mbm_validate_draft(); plc_mbm_discard_draft();
    printf("OVERPINR %d\n", over);

    /* ---------- MB_WRITE Direct: khối cuối, mọi pin ---------- */
    b = (PLC_MBW_BLOCKS - 1) * PLC_MBW_BLOCK_REGS;
    wput(b + 0, 1);
    wput(b + 1, (16u << 8) | 1u);
    wput(b + 2, 100); wput(b + 3, PLC_MBW_MAX_PINS);
    wput(b + 4, 0); wput(b + 5, 0); wput(b + 6, 0); wput(b + 7, 1000);
    wput(b + 8, 0); wput(b + 9, 500);
    wput(b + 10, 2);
    wput(b + 11, 0xFFFF); wput(b + 12, 0xFFFF); wput(b + 13, 0xFFFF); wput(b + 14, 0xFFFF); wput(b + 15, 0xFFFF);
    for (unsigned i = 0; i < PLC_MBW_MAX_PINS; i++) {
        unsigned p = b + HDR + i * PINR;
        wput(p + 0, (uint16_t)(20 + i)); wput(p + 1, (uint16_t)i); wput(p + 2, 2 /*INT16*/);
        wput(p + 3, 0); wput(p + 4, 0x3F80); wput(p + 5, 0);
    }
    int vw = plc_mbw_validate_draft();
    printf("VALIDW %d\n", vw);
    plc_mbw_commit_draft();
    last = b + HDR + (PLC_MBW_MAX_PINS - 1) * PINR;
    plc_mbw_read((uint16_t)last, 3, v);
    printf("READW %u %u %u\n", v[0], v[1], v[2]);
    plc_mbw_read((uint16_t)PLC_MBW_REGS, 1, v);
    printf("PASTW_READ %u\n", v[0]);
    printf("PASTW_WRITE %d\n", (int)plc_mbw_write((uint16_t)PLC_MBW_REGS, 1, v));
    img = realloc(img, PLC_MBW_FLASH_SIZE);
    plc_mbw_export(img); plc_mbw_clear_all();
    imp = plc_mbw_import(img);
    plc_mbw_read((uint16_t)last, 3, v);
    printf("IMPORTW %d %u %u %u\n", imp, v[0], v[1], v[2]);
    wput(b + 0, 1); wput(last + 0, 300);            /* pin cuối trỏ tag không tồn tại */
    bad = plc_mbw_validate_draft(); plc_mbw_discard_draft();
    printf("BADPINW %d\n", bad);

    /* ---------- MB_WRITE ChannelIndexed: dùng offset 16..18 ---------- */
    wput(b + 0, 1 | (1u << 2)); wput(b + 3, 8);
    wput(b + 4, 0); wput(b + 5, 200);
    wput(b + 10, 1);
    wput(b + 16, 30); wput(b + 17, 31); wput(b + 18, 32);
    int ch = plc_mbw_validate_draft(); plc_mbw_discard_draft();
    printf("CHAN %d\n", ch);
    return 0;
}
"""

fails = 0
def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, cần {want!r}")

def stride(p): return 16 + 12 * p   # công thức độc lập (mục 4.7): header 16, mỗi pin 12, không làm tròn

inc = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components", "app")
              for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})

CASES = [  # tên, (R blocks, R pins, W blocks, W pins), dùng profile?
    ("mặc định", (4, 4, 4, 4), False),
    ("wifi-io", (4, 4, 4, 4), True),
    ("MB_READ 2 khối/6 pin, MB_WRITE 8 khối/1 pin", (2, 6, 8, 1), True),
    ("MB_READ 8 khối/1 pin, MB_WRITE 3 khối/2 pin", (8, 1, 3, 2), True),
    ("MB_READ 5 khối/3 pin, MB_WRITE 6 khối/8 pin", (5, 3, 6, 8), True),
]

with tempfile.TemporaryDirectory() as tmp:
    def put_file(n, t): open(os.path.join(tmp, n), "w").write(t)
    put_file("main.c", MAIN)
    put_file("splcopts.h", "#define SPLC_MQTT_ENABLE 0\n#define SPLC_MBM_ENABLE 1\n#define SPLC_MBW_ENABLE 1\n")
    put_file("board_tag_define.h", "#define MAX_TAGS 256\n")
    put_file("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))
    for name, (rb, rp, wb, wp), profile in CASES:
        defs = [f"-DSPLC_CFG_MB_READ_BLOCKS={rb}", f"-DSPLC_CFG_MB_READ_PINS={rp}",
                f"-DSPLC_CFG_MB_WRITE_BLOCKS={wb}", f"-DSPLC_CFG_MB_WRITE_PINS={wp}"]
        if profile: defs.append('-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"')
        r = subprocess.run(["gcc", "-std=gnu11", "-w", "-I" + tmp, *["-I" + d for d in inc], *defs,
                            os.path.join(tmp, "main.c"), os.path.join(LIB, "services/plc_mbm/plc_mbm.c"),
                            os.path.join(LIB, "services/plc_mbw/plc_mbw.c"), "-lm", "-o", os.path.join(tmp, "t")],
                           capture_output=True, text=True)
        if r.returncode:
            check(name + ": dịch được", r.stderr[:1800], ""); continue
        out = subprocess.run([os.path.join(tmp, "t")], capture_output=True, text=True).stdout.split("\n")
        d = {l.split()[0]: [int(x) for x in l.split()[1:]] for l in out if l}
        rs, ws = stride(rp), stride(wp)
        check(name + ": MB_READ khối/stride/thanh ghi/Flash/pin", d["LAYR"][:5], [rb, rs, rb * rs, (rb * rs + 64) * 2, rp])
        check(name + ": MB_WRITE khối/stride/thanh ghi/Flash/pin", d["LAYW"][:5], [wb, ws, wb * ws, wb * ws * 2, wp])
        if profile:
            check(name + ": địa chỉ MB_READ", d["LAYR"][5], 0x1000)
            check(name + ": địa chỉ MB_WRITE", d["LAYW"][5], (0x1000 + rb * rs + 0xFF) // 0x100 * 0x100)
        else:
            check(name + ": địa chỉ cố định", (d["LAYR"][5], d["LAYW"][5]), (0x1000, 0x1100))
        check(name + ": MB_READ khối cuối COMMIT chấp nhận", d["VALIDR"], [1])
        check(name + ": MB_READ đọc lại pin cuối (tag, offset, type)", d["READR"], [20 + rp - 1, rp - 1, 3])
        check(name + ": MB_READ đọc quá cửa sổ ra 0, ghi quá bị từ chối", (d["PASTR_READ"], d["PASTR_WRITE"]), ([0], [1]))
        check(name + ": MB_READ Flash export/import vòng", d["IMPORTR"], [1, 20 + rp - 1, rp - 1, 3])
        check(name + ": MB_READ pin cuối sai kiểu bị từ chối", d["BADPINR"], [0])
        check(name + ": MB_READ khai nhiều pin hơn số pin bị từ chối", d["OVERPINR"], [0])
        check(name + ": MB_WRITE khối cuối COMMIT chấp nhận", d["VALIDW"], [1])
        check(name + ": MB_WRITE đọc lại pin cuối (tag, offset, type)", d["READW"], [20 + wp - 1, wp - 1, 2])
        check(name + ": MB_WRITE đọc quá cửa sổ ra 0, ghi quá bị từ chối", (d["PASTW_READ"], d["PASTW_WRITE"]), ([0], [1]))
        check(name + ": MB_WRITE Flash export/import vòng", d["IMPORTW"], [1, 20 + wp - 1, wp - 1, 2])
        check(name + ": MB_WRITE pin cuối trỏ tag không có bị từ chối", d["BADPINW"], [0])
        check(name + ": MB_WRITE ChannelIndexed hợp lệ", d["CHAN"], [1])

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)