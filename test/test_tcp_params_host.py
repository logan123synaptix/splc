#!/usr/bin/env python3
"""TCP client theo tham số (M2): dịch plc_tcp_client.c + splc_mqtt_fmt.c THẬT với nhiều bộ tham số,
ghi cấu hình, commit, scan và so payload gửi đi.  python3 test/test_tcp_params_host.py"""
import pathlib, subprocess, sys, tempfile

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
#include <string.h>
#include "plc_tcp_client.h"
#include "plc_tagtype.h"
#include "plc_tag.h"
int32_t tag_read(uint16_t i) { return 2500 + i; }
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
plc_tagtype_t plc_tagtype_get(uint16_t i) { (void)i; return PLC_TAGTYPE_INT; }
bool plc_rtc_get_epoch(uint32_t *e) { *e = 1; return true; }
void plc_mqtt_device_name(char out[33]) { strcpy(out, "dev"); }
static char sent[600];
static int hook(const splc_tcp_send_t *r, void *c) { (void)c; memcpy(sent, r->data, r->len); sent[r->len] = 0; return 0; }
static void put(uint16_t *r, const char *s)
{
    for (size_t i = 0; s[i]; i++) r[i / 2] |= (uint16_t)((uint8_t)s[i] << ((i & 1) ? 0 : 8));
}
int main(int argc, char **argv)          /* argv: template, số tag, độ dài host */
{
    static uint16_t b[SPLC_TCP_BLOCK_REGS], rd[SPLC_TCP_BLOCK_REGS];
    int n, hl; char host[200] = {0};
    if (argc != 4 || sscanf(argv[2], "%d", &n) != 1 || sscanf(argv[3], "%d", &hl) != 1) return 2;
    memset(host, 'a', (size_t)hl);
    b[SPLC_TCP_OFF_CONTROL] = SPLC_TCP_CTRL_ENABLE_BIT | SPLC_TCP_CTRL_TRIGGER_BIT | (2 << SPLC_TCP_CTRL_PAYLOAD_SHIFT);
    b[SPLC_TCP_OFF_REMOTE_PORT] = 5000; b[SPLC_TCP_OFF_INTERVAL] = 1; b[SPLC_TCP_OFF_RECONNECT_DELAY] = 1;
    for (int i = SPLC_TCP_OFF_TRIG_TAG; i <= SPLC_TCP_OFF_ERROR_TAG; i++) b[i] = SPLC_TCP_TAG_NONE;
    b[SPLC_TCP_OFF_TAG_COUNT] = (uint16_t)n;
    for (int i = 0; i < SPLC_TCP_MAX_TAGS; i++) b[SPLC_TCP_OFF_TAG_INDICES + i] = (uint16_t)(i < n ? i + 1 : SPLC_TCP_TAG_NONE);
    put(&b[SPLC_TCP_OFF_REMOTE_HOST], host);
    put(&b[SPLC_TCP_OFF_TEMPLATE], argv[1]);
    plc_tcp_client_init();
    splc_tcp_register(hook, NULL);
    if (plc_tcp_client_write(0, SPLC_TCP_BLOCK_REGS, b) != PLC_TCP_WRITE_OK) return 3;
    if (!plc_tcp_client_validate_draft()) { printf("ERR %u\n", plc_tcp_client_last_error()); return 0; }
    plc_tcp_client_commit_draft();
    plc_tcp_client_read(0, SPLC_TCP_BLOCK_REGS, rd);
    if (memcmp(b, rd, sizeof(b)) != 0) return 4;
    splc_tcp_set_connected(0, true);
    plc_tcp_client_scan(1000); plc_tcp_client_scan(3000);
    printf("OK %d %d %s\n", SPLC_TCP_BLOCK_REGS, (int)PLC_TCP_FLASH_SIZE, sent);
    return 0;
}
"""
fails = 0

def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, cần {want!r}")

with tempfile.TemporaryDirectory() as tmp:
    d = pathlib.Path(tmp)
    for n, t in STUBS.items():
        (d / n).write_text(t)
    (d / "main.c").write_text(MAIN)

    def build(**cfg):
        r = subprocess.run(["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", f"-I{d}", *[f"-I{i}" for i in INC],
                            *[f"-DSPLC_CFG_{k}={v}" for k, v in cfg.items()], str(d / "main.c"), *map(str, SRC),
                            "-o", str(d / "t")], capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stderr[:2000])

    def run(tmpl, ntag, hostlen=4):
        return subprocess.run([str(d / "t"), tmpl, str(ntag), str(hostlen)], capture_output=True, text=True).stdout.strip()

    build()
    check("mặc định: 8 tag, stride 208, Flash 832", run("{val8}|{val8:2}", 8), "OK 208 832 2508|25.08")
    check("mặc định: {val9} bị từ chối (mã 3)", run("{val9}", 8), "ERR 3")
    check("mặc định: {val13} bị từ chối (mã 3)", run("{val13}", 8), "ERR 3")
    check("mặc định: 9 tag bị từ chối (mã 6)", run("{val1}", 9), "ERR 6")
    build(TCP_TAGS=13)
    check("13 tag: {val13} {val13:2} {tag13}", run("{val13}|{val13:2}|{tag13}", 13), "OK 213 852 2513|25.13|13")
    check("13 tag: {vals} đủ 13", run("{vals}", 13), "OK 213 852 " + ",".join(str(2500 + i) for i in range(1, 14)))
    check("13 tag: {val14} bị từ chối", run("{val14}", 13), "ERR 3")
    check("13 tag: {val01} bị từ chối", run("{val01}", 13), "ERR 3")
    check("13 tag, khối dùng 10: {val11} bị từ chối", run("{val11}", 10), "ERR 3")
    build(TCP_TAGS=4)
    check("Pub 8, TCP 4: stride 204, payload đúng", run("{val4}", 4), "OK 204 816 2504")
    check("Pub 8, TCP 4: 5 tag bị từ chối (mã 6)", run("{val1}", 5), "ERR 6")
    build(TCP_HOST_CHARS=64)
    check("host 64 ký tự chẵn: đủ 64 được", run("x", 0, 64).split()[0], "OK")
    check("host 64 ký tự chẵn: 65 bị từ chối (mã 6)", run("x", 0, 65), "ERR 6")

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)