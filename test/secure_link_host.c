/* PC TEST ONLY. Fake byte transport + fake Modbus library around plc_secure_link.
 * Driven by test_secure_link_host.py through stdin (one command per line, one "ok" line after each):
 *   rx NOW HEX   bytes arrive at NOW ms, then the engine runs
 *   at NOW       time passes, the engine runs
 *   stats        prints: plain secure hs dropped lost active
 *   end          plc_secure_session_end()
 * Every write to the transport is printed as "out HEX".
 * argv: rtu|tcp unit open|strict|refuse vendor_hex privkey_hex cert_hex */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_secure_link.h"
#include "sx_trng.h"

bool sx_trng_read(uint8_t *out, size_t len)   /* NOT random: only has to differ between calls */
{
    for (size_t i = 0; i < len; i++) out[i] = (uint8_t)(rand() >> 4);
    return true;
}

static uint32_t g_now;
static uint32_t now_ms(void) { return g_now; }

static uint8_t q[8192]; static size_t qh, qt;
static int32_t t_read(uint8_t *b, uint16_t c, int32_t to, void *x)
{
    (void)to; (void)x;
    size_t a = qt - qh; if (a > c) a = c;
    memcpy(b, q + qh, a); qh += a;
    return (int32_t)a;
}
static void hex(const uint8_t *p, size_t n) { for (size_t i = 0; i < n; i++) printf("%02x", p[i]); }
static int32_t t_write(const uint8_t *b, uint16_t c, int32_t to, void *x)
{
    (void)to; (void)x;
    printf("out "); hex(b, c); printf("\n");
    return c;
}

static uint16_t crc16(const uint8_t *p, size_t n)
{
    uint16_t c = 0xFFFF;
    while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (c & 1) ? (uint16_t)((c >> 1) ^ 0xA001) : (uint16_t)(c >> 1); }
    return c;
}

static plc_secure_io_t outer;
static plc_secure_link_t link0;
static int is_tcp; static uint8_t unit;
static uint16_t regs[256];

/* Fake Modbus library: FC3 and FC16 on regs[]; answers through outer.write like nanoMODBUS does. */
static void lib_frame(const uint8_t *f, int n)
{
    uint8_t pdu[260], r[270]; const uint8_t *req; int rl; uint16_t tid = 0;
    if (is_tcp) {
        if (n < 8) return;
        tid = (uint16_t)((f[0] << 8) | f[1]); if (f[6] != unit) return; req = f + 7; rl = n - 7;
    } else {
        if (n < 4 || f[0] != unit || crc16(f, n - 2) != (uint16_t)(f[n - 2] | (f[n - 1] << 8))) return;
        req = f + 1; rl = n - 3;
    }
    int pl = 0;
    if (req[0] == 3 && rl == 5) {
        unsigned a = (unsigned)((req[1] << 8) | req[2]), c = (unsigned)((req[3] << 8) | req[4]);
        if (c < 1 || c > 125 || a + c > 256) return;
        pdu[pl++] = 3; pdu[pl++] = (uint8_t)(2 * c);
        for (unsigned i = 0; i < c; i++) { pdu[pl++] = (uint8_t)(regs[a + i] >> 8); pdu[pl++] = (uint8_t)regs[a + i]; }
    } else if (req[0] == 16 && rl >= 6) {
        unsigned a = (unsigned)((req[1] << 8) | req[2]), c = (unsigned)((req[3] << 8) | req[4]);
        if (c < 1 || c > 123 || a + c > 256 || req[5] != 2 * c || rl != 6 + (int)(2 * c)) return;
        for (unsigned i = 0; i < c; i++) regs[a + i] = (uint16_t)((req[6 + 2 * i] << 8) | req[7 + 2 * i]);
        memcpy(pdu, req, 5); pl = 5;
    } else return;
    int t = 0;
    if (is_tcp) {
        r[0] = (uint8_t)(tid >> 8); r[1] = (uint8_t)tid; r[2] = r[3] = 0;
        r[4] = (uint8_t)((pl + 1) >> 8); r[5] = (uint8_t)(pl + 1); r[6] = unit; t = 7;
        memcpy(r + t, pdu, (size_t)pl); t += pl;
    } else {
        r[0] = unit; memcpy(r + 1, pdu, (size_t)pl); t = pl + 1;
        uint16_t c = crc16(r, (size_t)t); r[t++] = (uint8_t)c; r[t++] = (uint8_t)(c >> 8);
    }
    outer.write(r, (uint16_t)t, 100, outer.ctx);
}

static void engine(void)   /* what the Modbus task does on one pass, then the low priority task */
{
    uint8_t b[300]; int32_t n;
    for (int round = 0; round < 3; round++) {
        outer.process(outer.ctx);
        while ((n = outer.read(b, sizeof b, 0, outer.ctx)) > 0) lib_frame(b, n);
        if (!plc_secure_link_hs_service(g_now)) break;
    }
}

static size_t unhex(const char *s, uint8_t *out, size_t cap)
{
    size_t n = 0; unsigned v;
    while (n < cap && sscanf(s + 2 * n, "%2x", &v) == 1) out[n++] = (uint8_t)v;
    return n;
}

int main(int argc, char **argv)
{
    static uint8_t vendor[32], priv[32], cert[144], line[1];
    static char buf[2048], arg[2048];
    unsigned long now; (void)line;
    if (argc != 7 || unhex(argv[4], vendor, 32) != 32 || unhex(argv[5], priv, 32) != 32 ||
        unhex(argv[6], cert, 144) != 144) return 2;
    is_tcp = !strcmp(argv[1], "tcp"); unit = (uint8_t)atoi(argv[2]);
    plc_secure_policy_t pol = !strcmp(argv[3], "strict") ? PLC_SECURE_POLICY_STRICT :
                              !strcmp(argv[3], "refuse") ? PLC_SECURE_POLICY_REFUSE : PLC_SECURE_POLICY_OPEN;
    static plc_secure_hs_config_t hs; hs.vendor_secret = vendor; hs.device_privkey = priv; hs.hw_revision = 0x20;
    plc_secure_link_config_t cfg = { &hs, cert, pol, now_ms };
    for (unsigned i = 0; i < 256; i++) regs[i] = (uint16_t)(i * 3);
    plc_secure_io_t inner = { 0, t_read, t_write, 0 };
    if (!plc_secure_link_init(&cfg) ||
        !plc_secure_link_attach(&link0, &inner, is_tcp ? PLC_SECURE_FRAMING_TCP : PLC_SECURE_FRAMING_RTU, unit, &outer)) return 3;

    while (fgets(buf, sizeof buf, stdin)) {
        if (sscanf(buf, "rx %lu %2047s", &now, arg) == 2) {
            g_now = (uint32_t)now; size_t n = unhex(arg, q + qt, sizeof q - qt); qt += n; engine();
        } else if (sscanf(buf, "at %lu", &now) == 1) {
            g_now = (uint32_t)now; engine();
        } else if (!strncmp(buf, "stats", 5)) {
            plc_secure_link_stats_t s; plc_secure_link_get_stats(&s);
            printf("stats %u %u %u %u %u %d\n", s.plain_frames, s.secure_frames, s.handshakes_ok, s.dropped,
                   s.reply_lost, plc_secure_link_session_active());
        } else if (!strncmp(buf, "end", 3)) {
            plc_secure_link_session_end();
        }
        printf("ok\n"); fflush(stdout);
    }
    return 0;
}