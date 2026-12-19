/*
 * plc_wifi.c - Wi-Fi block 0x1300..0x13FF (see plc_wifi.h for the design).
 *
 * Wire layout (ICD SPLC-SPEC-WIFI-004, registers relative to 0x1300, Big-Endian,
 * ASCII packed two characters per register, high byte first):
 *    0        control_flags
 *    1..16    ssid[32]
 *    17..48   password[64]
 *    49..56   static ip / subnet / gateway / dns (2 regs each, High Word first)
 *    57       conn_status        RO
 *    58       rssi_dbm           RO
 *    59..60   current_ip         RO
 *    61..63   mac[6]             RO
 *    64       command            (writes act, reads 0)
 *    65       scan_state         RO
 *    66       ap_found_count     RO
 *    67       error_code         RO
 *    68..79   reserved           RO, reads 0
 *    80..255  8 x 22 regs scan results RO: ssid[32] (16), rssi (1), auth<<8|channel (1),
 *             bssid[6] (3), reserved (1)
 *
 * The offsets above are the defaults (SSID 32 / password 64 characters, 57 R/W registers). With other
 * SPLC_CFG_WIFI_SSID_CHARS / _PASS_CHARS the regions after the SSID shift (see plc_wifi.h).
 * The R/W registers are kept as the wire image itself, so a read returns
 * exactly what the App wrote (password included) and a write needs no parsing.
 */

#include "plc_wifi.h"

#if SPLC_WIFI_ENABLE

#include <string.h>
#include "splc_log.h"

static const char *TAG = "PLC_WIFI";

#define OFF_CTRL            0U
#define OFF_SSID            1U
#define SSID_REGS           ((unsigned)SPLC_WIFI_SSID_REGS)
#define OFF_PASS            (OFF_SSID + SSID_REGS)
#define PASS_REGS           ((unsigned)SPLC_WIFI_PASS_REGS)
#define OFF_IP              (OFF_PASS + PASS_REGS)
#define OFF_SUBNET          (OFF_IP + 2U)
#define OFF_GATEWAY         (OFF_SUBNET + 2U)
#define OFF_DNS             (OFF_GATEWAY + 2U)
#define CFG_RW_REGS         (OFF_DNS + 2U)    /* registers 0..CFG_RW_REGS-1 are R/W, the next 7 are the live status */
#define OFF_CONN            CFG_RW_REGS
#define OFF_RSSI            (OFF_CONN + 1U)
#define OFF_CUR_IP          (OFF_CONN + 2U)
#define OFF_MAC             (OFF_CONN + 4U)
#define OFF_CMD             PLC_WIFI_OFF_CMD  /* CFG_RW_REGS + 7: right after the status registers */
#define OFF_SCAN_STATE      (OFF_CMD + 1U)
#define OFF_AP_COUNT        (OFF_CMD + 2U)
#define OFF_ERROR           (OFF_CMD + 3U)
#define OFF_TABLE           PLC_WIFI_OFF_TABLE
#define AP_REGS             PLC_WIFI_AP_REGS

#define APPLY_DELAY_MS      2000U     /* after a Deploy's COMMIT: let the App read CONFIG_STATUS first */
#define BOOT_RETRY_MS       2000U
#define BOOT_MAX_TRIES      30U       /* ~60 s for the host's Wi-Fi to come up */

_Static_assert(CFG_RW_REGS == (unsigned)SPLC_WIFI_CFG_RW_REGS, "WIFI R/W register count out of sync with splc_config_block.h");
_Static_assert(PLC_WIFI_FLASH_SIZE == CFG_RW_REGS * 2U, "PLC_WIFI_FLASH_SIZE must be the R/W registers (2 bytes each)");
_Static_assert(OFF_MAC + 3U == OFF_CMD, "WIFI status registers must end right before the command register");
_Static_assert(OFF_TABLE + PLC_WIFI_MAX_APS * AP_REGS == PLC_WIFI_REGS, "WIFI window size out of sync");

typedef enum { BOOT_DONE = 0, BOOT_CONNECT } boot_state_t;

static splc_wifi_ops_t s_ops;
static bool            s_registered;
static uint16_t        s_cfg[CFG_RW_REGS];
static uint16_t        s_cmd_error;
static boot_state_t    s_boot;
static uint8_t         s_boot_tries;
static uint32_t        s_boot_next_ms;
/* Deploy: plc_wifi_commit() sets PENDING, the next service() tick starts the delay (WAIT), when it
 * is over the configuration is applied (apply_deployed). */
typedef enum { APPLY_NONE = 0, APPLY_PENDING, APPLY_WAIT } apply_state_t;
static apply_state_t   s_apply;
static uint32_t        s_apply_due_ms;
/* The configuration the last accepted connect used, to tell "same network, keep the link" from "changed,
 * join again" at the next Deploy. Invalid after a disconnect / Enable = 0 / FORGET / factory reset. */
static uint16_t        s_applied[CFG_RW_REGS];
static bool            s_applied_valid;

/* ---- packing helpers ------------------------------------------------------ */

/* out must hold nregs*2 + 1 bytes; the text ends at the first NUL (or the field end). */
static void unpack_ascii(const uint16_t *regs, uint16_t nregs, char *out)
{
    uint16_t n = 0U;
    for (uint16_t r = 0U; r < nregs; r++) {
        const char hi = (char)(regs[r] >> 8);
        const char lo = (char)(regs[r] & 0xFFU);
        if (hi == '\0') { break; }
        out[n++] = hi;
        if (lo == '\0') { break; }
        out[n++] = lo;
    }
    out[n] = '\0';
}

static uint32_t reg_u32(const uint16_t *regs) { return ((uint32_t)regs[0] << 16) | regs[1]; }

static void regs_to_config(splc_wifi_config_t *c)
{
    memset(c, 0, sizeof(*c));
    c->control_flags  = s_cfg[OFF_CTRL];
    unpack_ascii(&s_cfg[OFF_SSID], SSID_REGS, c->ssid);
    unpack_ascii(&s_cfg[OFF_PASS], PASS_REGS, c->password);
    c->static_ip      = reg_u32(&s_cfg[OFF_IP]);
    c->static_subnet  = reg_u32(&s_cfg[OFF_SUBNET]);
    c->static_gateway = reg_u32(&s_cfg[OFF_GATEWAY]);
    c->static_dns     = reg_u32(&s_cfg[OFF_DNS]);
}

static void applied_remember(void)
{
    memcpy(s_applied, s_cfg, sizeof(s_applied));
    s_applied_valid = true;
}

static uint16_t sanitize_err(int err)
{
    if (err == PLC_WIFI_ERR_NONE) { return 0U; }
    if (err >= PLC_WIFI_ERR_BUSY && err <= PLC_WIFI_ERR_HW_NOT_READY) { return (uint16_t)err; }
    return (uint16_t)PLC_WIFI_ERR_DRIVER;
}

/* ---- registration --------------------------------------------------------- */

/* Arms the boot auto-connect from the RAM config: only when registered, Enable and Auto-reconnect are
 * set and the SSID is not empty (its first character is the high byte of its first register). */
static void boot_arm(void)
{
    const uint16_t f = s_cfg[OFF_CTRL];
    s_boot_tries   = 0U;
    s_boot_next_ms = 0U;
    if (s_registered && (f & PLC_WIFI_CTRL_ENABLE) != 0U && (f & PLC_WIFI_CTRL_AUTO_RECONNECT) != 0U &&
        (s_cfg[OFF_SSID] >> 8) != 0U) {
        s_boot = BOOT_CONNECT;
    } else {
        s_boot = BOOT_DONE;
    }
}

bool splc_wifi_register(const splc_wifi_ops_t *ops)
{
    if (ops == NULL || ops->connect == NULL || ops->disconnect == NULL || ops->status == NULL) {
        log_error(TAG, "register: connect, disconnect and status are required");
        return false;
    }
    s_ops = *ops;
    /* s_cfg is NOT cleared: plc_engine_init() may already have imported the Config record's Wi-Fi section. */
    s_cmd_error  = 0U;
    s_registered = true;
    boot_arm();
    log_info(TAG, "registered (scan=%s, boot auto-connect %s)",
             (s_ops.scan_start && s_ops.scan_ap) ? "yes" : "no", (s_boot == BOOT_CONNECT) ? "armed" : "off");
    return true;
}

void splc_wifi_unregister(void)
{
    s_registered = false;
    memset(&s_ops, 0, sizeof(s_ops));
    memset(s_cfg, 0, sizeof(s_cfg));      /* full teardown (host tests): the RAM config goes too */
    s_boot = BOOT_DONE;
    s_apply = APPLY_NONE;
    s_applied_valid = false;
}

/* ---- persisted image (the Wi-Fi section of the Config record) --------------- */

void plc_wifi_export(uint8_t *out)
{
    for (uint16_t i = 0U; i < CFG_RW_REGS; i++) {
        out[2U * i]      = (uint8_t)(s_cfg[i] >> 8);
        out[2U * i + 1U] = (uint8_t)(s_cfg[i] & 0xFFU);
    }
}

bool plc_wifi_import(const uint8_t *in)
{
    if (in == NULL) { return false; }
    for (uint16_t i = 0U; i < CFG_RW_REGS; i++) {
        s_cfg[i] = (uint16_t)(((uint16_t)in[2U * i] << 8) | in[2U * i + 1U]);
    }
    log_info(TAG, "config restored from the Config record (flags=0x%04X)", (unsigned)s_cfg[OFF_CTRL]);
    boot_arm();                               /* a no-op until the host registers: register arms it then */
    return true;
}

uint32_t plc_wifi_capabilities(void) { return s_registered ? PLC_WIFI_CAP_WIFI : 0UL; }

/* ---- reads ---------------------------------------------------------------- */

static bool conn_is_up(uint16_t conn)
{
    return conn == PLC_WIFI_CONN_CONNECTED || conn == PLC_WIFI_CONN_GOT_IP ||
           conn == PLC_WIFI_CONN_AP_MODE_ACTIVE;
}

typedef struct {
    splc_wifi_status_t st;
    bool               st_valid;
    splc_wifi_ap_t     ap;
    int                ap_index;     /* index the cached `ap` belongs to, -1 none */
    bool               ap_valid;
} read_ctx_t;

static uint16_t ap_reg(read_ctx_t *rc, uint16_t table_reg)
{
    const uint16_t idx = (uint16_t)(table_reg / AP_REGS);
    const uint16_t f   = (uint16_t)(table_reg % AP_REGS);
    if (idx >= PLC_WIFI_MAX_APS || s_ops.scan_ap == NULL) { return 0U; }
    if (rc->ap_index != (int)idx) {
        memset(&rc->ap, 0, sizeof(rc->ap));
        rc->ap_valid = s_ops.scan_ap(s_ops.ctx, (uint8_t)idx, &rc->ap);
        rc->ap_index = (int)idx;
        rc->ap.ssid[sizeof(rc->ap.ssid) - 1U] = '\0';
    }
    if (!rc->ap_valid) { return 0U; }
    if (f < 16U) {                               /* ssid[32] */
        const uint16_t i = (uint16_t)(f * 2U);
        uint16_t len = 0U;
        while (len < 32U && rc->ap.ssid[len] != '\0') { len++; }
        const uint8_t hi = (i < len)      ? (uint8_t)rc->ap.ssid[i]     : 0U;
        const uint8_t lo = (i + 1U < len) ? (uint8_t)rc->ap.ssid[i + 1] : 0U;
        return (uint16_t)(((uint16_t)hi << 8) | lo);
    }
    switch (f) {
    case 16U: return (uint16_t)rc->ap.rssi_dbm;
    case 17U: return (uint16_t)(((uint16_t)rc->ap.auth_mode << 8) | rc->ap.channel);
    case 18U: return (uint16_t)(((uint16_t)rc->ap.bssid[0] << 8) | rc->ap.bssid[1]);
    case 19U: return (uint16_t)(((uint16_t)rc->ap.bssid[2] << 8) | rc->ap.bssid[3]);
    case 20U: return (uint16_t)(((uint16_t)rc->ap.bssid[4] << 8) | rc->ap.bssid[5]);
    default:  return 0U;                         /* 21 reserved */
    }
}

static uint16_t reg_value(read_ctx_t *rc, uint16_t r)
{
    if (r < CFG_RW_REGS) { return s_cfg[r]; }
    if (r >= OFF_TABLE)  { return ap_reg(rc, (uint16_t)(r - OFF_TABLE)); }
    const splc_wifi_status_t *st = rc->st_valid ? &rc->st : NULL;
    switch (r) {
    case OFF_CONN:       return st ? st->conn_status : 0U;
    case OFF_RSSI:       return (st && conn_is_up(st->conn_status)) ? (uint16_t)st->rssi_dbm
                                                                    : (uint16_t)(int16_t)-100;
    case OFF_CUR_IP:     return st ? (uint16_t)(st->ip >> 16) : 0U;
    case OFF_CUR_IP + 1: return st ? (uint16_t)(st->ip & 0xFFFFU) : 0U;
    case OFF_MAC:        return st ? (uint16_t)(((uint16_t)st->mac[0] << 8) | st->mac[1]) : 0U;
    case OFF_MAC + 1:    return st ? (uint16_t)(((uint16_t)st->mac[2] << 8) | st->mac[3]) : 0U;
    case OFF_MAC + 2:    return st ? (uint16_t)(((uint16_t)st->mac[4] << 8) | st->mac[5]) : 0U;
    case OFF_SCAN_STATE: return st ? st->scan_state : 0U;
    case OFF_AP_COUNT:   return st ? (uint16_t)((st->ap_count > PLC_WIFI_MAX_APS) ? PLC_WIFI_MAX_APS
                                                                                  : st->ap_count) : 0U;
    case OFF_ERROR:      return (st && st->error_code != 0U) ? st->error_code : s_cmd_error;
    default:             return 0U;              /* command (reads IDLE) and the reserved registers before OFF_TABLE */
    }
}

void plc_wifi_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out)
{
    if (!s_registered) {
        for (uint16_t i = 0U; i < quantity; i++) { registers_out[i] = 0U; }
        return;
    }
    read_ctx_t rc;
    rc.st_valid = false;
    rc.ap_index = -1;
    rc.ap_valid = false;

    /* The host is asked for its live state once per request, and only when a register
     * that needs it is part of the request. */
    const uint32_t end = (uint32_t)offset + quantity;
    const bool need_status = (offset < OFF_CMD && end > OFF_CONN) ||
                             (offset < OFF_TABLE && end > OFF_SCAN_STATE);
    if (need_status) {
        memset(&rc.st, 0, sizeof(rc.st));
        rc.st_valid = s_ops.status(s_ops.ctx, &rc.st);
    }
    for (uint16_t i = 0U; i < quantity; i++) {
        registers_out[i] = reg_value(&rc, (uint16_t)(offset + i));
    }
}

/* ---- commands and writes -------------------------------------------------- */

static void run_command(uint16_t cmd)
{
    int err = PLC_WIFI_ERR_NONE;
    switch (cmd) {
    case PLC_WIFI_CMD_START_SCAN:
        err = (s_ops.scan_start != NULL) ? s_ops.scan_start(s_ops.ctx) : PLC_WIFI_ERR_HW_NOT_READY;
        log_info(TAG, "command START_SCAN -> %d", err);
        break;
    case PLC_WIFI_CMD_CONNECT: {
        splc_wifi_config_t c;
        regs_to_config(&c);
        if (c.ssid[0] == '\0') {
            /* Not in the ICD: an empty SSID cannot be joined. Driver error (3). */
            err = PLC_WIFI_ERR_DRIVER;
            log_warn(TAG, "command CONNECT rejected: empty SSID");
        } else {
            err = s_ops.connect(s_ops.ctx, &c);
            log_info(TAG, "command CONNECT ssid_len=%u -> %d", (unsigned)strlen(c.ssid), err);
            if (err == PLC_WIFI_ERR_NONE) { applied_remember(); }
            s_boot = BOOT_DONE;                  /* the App took over: no automatic connect any more */
            s_apply = APPLY_NONE;                /* ... and no pending Deploy action either */
        }
        memset(&c, 0, sizeof(c));                /* the password does not stay on the stack */
        break;
    }
    case PLC_WIFI_CMD_DISCONNECT:
        err = s_ops.disconnect(s_ops.ctx);
        log_info(TAG, "command DISCONNECT -> %d", err);
        s_applied_valid = false;
        s_boot = BOOT_DONE;
        s_apply = APPLY_NONE;
        break;
    case PLC_WIFI_CMD_FORGET:
        (void)s_ops.disconnect(s_ops.ctx);
        memset(s_cfg, 0, sizeof(s_cfg));
        s_boot = BOOT_DONE;
        s_apply = APPLY_NONE;
        s_applied_valid = false;
        /* RAM only: the Flash record changes at the next Deploy. The App does not use FORGET. */
        log_info(TAG, "command FORGET: RAM config cleared");
        break;
    default:
        return;
    }
    s_cmd_error = sanitize_err(err);
}

plc_wifi_write_result_t plc_wifi_write(uint16_t offset, uint16_t quantity, const uint16_t *registers)
{
    if (!s_registered || quantity == 0U || offset >= OFF_TABLE ||
        (uint32_t)offset + quantity > OFF_TABLE) {
        return PLC_WIFI_WRITE_ADDR;              /* includes the read-only scan table */
    }
    const bool     has_cmd = (offset <= OFF_CMD) && (OFF_CMD < (uint32_t)offset + quantity);
    const uint16_t cmd     = has_cmd ? registers[OFF_CMD - offset] : 0U;
    if (cmd > PLC_WIFI_CMD_FORGET) {
        log_warn(TAG, "write rejected: unknown command 0x%04X", (unsigned)cmd);
        return PLC_WIFI_WRITE_VALUE;             /* nothing has been changed yet */
    }
    for (uint16_t i = 0U; i < quantity; i++) {
        const uint16_t r = (uint16_t)(offset + i);
        if (r < CFG_RW_REGS) { s_cfg[r] = registers[i]; }   /* live-status registers are ignored */
    }
    if (cmd != PLC_WIFI_CMD_IDLE) { run_command(cmd); }
    return PLC_WIFI_WRITE_OK;
}

/* ---- service: boot auto-connect ------------------------------------------- */

static void boot_step(uint32_t now_ms)
{
    /* First attempt at once; later ones every BOOT_RETRY_MS (the first one has s_boot_tries == 0). */
    if (s_boot_tries != 0U && (int32_t)(now_ms - s_boot_next_ms) < 0) {
        return;
    }
    splc_wifi_config_t c;
    regs_to_config(&c);
    if (c.ssid[0] == '\0') {
        memset(&c, 0, sizeof(c));
        s_boot = BOOT_DONE;
        return;
    }
    const int err = s_ops.connect(s_ops.ctx, &c);
    memset(&c, 0, sizeof(c));
    if (err == PLC_WIFI_ERR_NONE) {
        log_info(TAG, "auto-connect started");
        applied_remember();
        s_boot = BOOT_DONE;
    } else if ((err == PLC_WIFI_ERR_BUSY || err == PLC_WIFI_ERR_HW_NOT_READY) &&
               ++s_boot_tries < BOOT_MAX_TRIES) {
        s_boot_next_ms = now_ms + BOOT_RETRY_MS;         /* the host's Wi-Fi is not up yet */
    } else {
        log_warn(TAG, "auto-reconnect given up (host answered %d)", err);
        s_cmd_error = sanitize_err(err);
        s_boot = BOOT_DONE;
    }
}

/* The Deploy's COMMIT succeeded: the App wrote the Wi-Fi block BEFORE it (Staging + COMMIT), always.
 * What the App asked for is the Enable bit of that block (the Connect / Disconnect buttons only exist
 * when Enable is set, so the App sends no command with a Deploy):
 *   Enable = 0  -> drop the link;
 *   Enable = 1  -> join the network of the block, UNLESS the link is up or joining with exactly the
 *                  configuration the last connect used (a Deploy that only carries new rules must not
 *                  drop Wi-Fi). A refused / not-yet-possible connect is retried like the boot one.
 * Not done inside the COMMIT: an App talking Modbus TCP over this very link would lose it before it
 * read CONFIG_STATUS. plc_wifi_service() does it APPLY_DELAY_MS later. Without a registered host there
 * is nothing to drive: splc_wifi_register() then arms the boot auto-connect from the same config. */
void plc_wifi_commit(void)
{
    if (!s_registered) { return; }
    s_apply = APPLY_PENDING;
}

static void apply_deployed(void)
{
    const uint16_t f = s_cfg[OFF_CTRL];
    if ((f & PLC_WIFI_CTRL_ENABLE) == 0U) {
        const int err = s_ops.disconnect(s_ops.ctx);
        s_boot = BOOT_DONE;
        s_applied_valid = false;
        log_info(TAG, "Deploy: Wi-Fi disabled -> disconnect (%d)", err);
        return;
    }
    if ((s_cfg[OFF_SSID] >> 8) == 0U) {
        s_boot = BOOT_DONE;
        log_warn(TAG, "Deploy: Wi-Fi enabled but the SSID is empty -> nothing to join");
        return;
    }
    if (s_applied_valid && memcmp(s_applied, s_cfg, sizeof(s_applied)) == 0) {
        splc_wifi_status_t st;
        memset(&st, 0, sizeof(st));
        if (s_ops.status(s_ops.ctx, &st) && (st.conn_status == PLC_WIFI_CONN_CONNECTING ||
                                              st.conn_status == PLC_WIFI_CONN_CONNECTED ||
                                              st.conn_status == PLC_WIFI_CONN_GOT_IP)) {
            log_info(TAG, "Deploy: same Wi-Fi configuration and the link is up -> kept");
            return;
        }
    }
    log_info(TAG, "Deploy: Wi-Fi enabled -> connecting");
    s_boot_tries   = 0U;                      /* the boot connect does the work, retries included */
    s_boot_next_ms = 0U;
    s_boot         = BOOT_CONNECT;
}

void plc_wifi_service(uint32_t now_ms)
{
    if (!s_registered) { return; }
    if (s_apply == APPLY_PENDING) {
        s_apply_due_ms = now_ms + APPLY_DELAY_MS;
        s_apply = APPLY_WAIT;
    } else if (s_apply == APPLY_WAIT && (int32_t)(now_ms - s_apply_due_ms) >= 0) {
        s_apply = APPLY_NONE;
        apply_deployed();
    }
    if (s_boot == BOOT_DONE) { return; }
    boot_step(now_ms);
}

void plc_wifi_factory_reset(void)
{
    /* Works unregistered too: the config may have been imported before the host registered. */
    memset(s_cfg, 0, sizeof(s_cfg));
    s_boot = BOOT_DONE;                          /* nothing to reconnect to */
    s_apply = APPLY_NONE;
    s_applied_valid = false;
    log_info(TAG, "FACTORY_RESET: Wi-Fi RAM config cleared");
}

#endif /* SPLC_WIFI_ENABLE */