#include "plc_secure_service.h"

#include <stddef.h>   /* NULL: also used by the SPLC_SECURE_ENABLE = 0 stubs below */

#if SPLC_SECURE_ENABLE

#include <string.h>

#include "plc_secure_block.h"
#include "plc_secure_link.h"
#include "splc_flash_define.h"   /* SPLC_FLASH_SECURITY_ADDR, UID_BASE (via the device header) */
#include "splc_log.h"
#include "sx_time.h"
#include "sx_os.h"

#if SX_OS_USE_FREERTOS
#include "FreeRTOS.h"
#include "task.h"
#endif

/* Vendor secret: from splc_dev_keys.h (outside git). A production build must supply its own file. */
#if !__has_include("splc_dev_keys.h")
#error "SPLC_SECURE_ENABLE = 1 needs splc_dev_keys.h: copy splc_dev_keys.example.h and fill in the DEV key"
#endif
#include "splc_dev_keys.h"
#if defined(SPLC_SECURE_PRODUCTION) && SPLC_SECURE_PRODUCTION && defined(SPLC_DEV_KEYS_IS_DEV)
#error "SPLC_SECURE_PRODUCTION build uses the DEV key file"
#endif

#ifndef PLC_SECURE_HS_TASK_STACK_WORDS
#define PLC_SECURE_HS_TASK_STACK_WORDS 1024U   /* 4 KB; handshake measured ~1.9 KB. Tune with the high-water mark */
#endif
#ifndef PLC_SECURE_HS_TASK_PRIORITY
#define PLC_SECURE_HS_TASK_PRIORITY    (tskIDLE_PRIORITY + 2U)   /* far below the "plc" task (idle + 25) */
#endif

static const char *TAG = "SEC_SVC";

static const uint8_t s_vendor_secret[PLC_SECURE_VENDOR_SECRET_SIZE] = SPLC_DEV_VENDOR_SECRET_INIT;

static plc_secure_hs_config_t s_hs_cfg;
static bool                   s_hs_cfg_valid;
static uint8_t                s_uid[SPLC_UID_SIZE];
static bool                   s_ready;

static plc_secure_link_t s_links[PLC_SECURE_SERVICE_MAX_LINKS];
static plc_secure_io_t   s_inner[PLC_SECURE_SERVICE_MAX_LINKS];
static uint8_t           s_used;

static uint32_t now_ms(void) { return sx_get_tick_ms(); }

#if SX_OS_USE_FREERTOS
static void hs_task(void *arg)
{
    (void)arg;
    for (;;) {
        if (!plc_secure_link_hs_service(sx_get_tick_ms())) {
            vTaskDelay(2);   /* nothing queued */
        }
    }
}
#endif

void plc_secure_service_init(void)
{
    if (s_ready) {
        return;
    }

    /* UID: bytes in the order they are in memory at UID_BASE (what plc_secure_block_check expects).
     * STM32H5 errata (also noted in libs/tinyusb/hw/bsp/stm32h5/family.c): reading UID_BASE with the
     * ICACHE enabled raises a precise BusFault -> HardFault. So the ICACHE is switched off for the three
     * word reads and put back as it was. Word reads, not bytes. */
    _Static_assert(SPLC_UID_SIZE == 12, "UID is read as three 32-bit words");
    uint32_t uid_w[3];
    const volatile uint32_t *uid = (const volatile uint32_t *)UID_BASE;
#if defined(ICACHE_CR_EN)
    const uint32_t icache_was_on = ICACHE->CR & ICACHE_CR_EN;
    ICACHE->CR &= ~ICACHE_CR_EN;
#endif
    uid_w[0] = uid[0];
    uid_w[1] = uid[1];
    uid_w[2] = uid[2];
#if defined(ICACHE_CR_EN)
    if (icache_was_on != 0U) {
        ICACHE->CR |= ICACHE_CR_EN;
    }
#endif
    memcpy(s_uid, uid_w, SPLC_UID_SIZE);

    /* The block is memory mapped. It is read, never copied: the private key stays in Flash. */
    const uint8_t *blk = (const uint8_t *)SPLC_FLASH_SECURITY_ADDR;
    const plc_secure_block_t b = plc_secure_block_check(blk, s_uid);

    plc_secure_link_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.now_ms = now_ms;

    switch (b.state) {
    case PLC_SECURE_BLOCK_VALID: {
        uint16_t hw = 0U;
        memcpy(&hw, b.device_cert + offsetof(SPLC_DeviceCert_t, hw_revision), sizeof hw);
        s_hs_cfg.vendor_secret  = s_vendor_secret;
        s_hs_cfg.device_privkey = b.device_privkey;
        s_hs_cfg.hw_revision    = (uint8_t)hw;
        s_hs_cfg_valid          = true;
        cfg.hs          = &s_hs_cfg;
        cfg.device_cert = b.device_cert;
        cfg.policy      = b.strict ? PLC_SECURE_POLICY_STRICT : PLC_SECURE_POLICY_OPEN;
        log_info(TAG, "security block valid, %s", b.strict ? "STRICT" : "OPEN");
        break;
    }
    case PLC_SECURE_BLOCK_UNPROVISIONED:
        cfg.policy = PLC_SECURE_POLICY_OPEN;      /* plain Modbus, secure frames dropped */
        log_info(TAG, "security block empty, plain Modbus");
        break;
    default:
        cfg.policy = PLC_SECURE_POLICY_REFUSE;    /* damaged or foreign block: answer nothing */
        log_error(TAG, "security block damaged: Modbus refused");
        break;
    }

    if (!plc_secure_link_init(&cfg)) {
        log_error(TAG, "plc_secure_link_init failed");
        return;   /* s_ready stays false: wrap() then hands out plain copies */
    }
    s_ready = true;

#if SX_OS_USE_FREERTOS
    if (s_hs_cfg_valid &&
        xTaskCreate(hs_task, "sechs", PLC_SECURE_HS_TASK_STACK_WORDS, NULL,
                    PLC_SECURE_HS_TASK_PRIORITY, NULL) != pdPASS) {
        log_error(TAG, "handshake task not created (heap?)");
    }
#endif
}

bool plc_secure_service_wrap(const modbus_transport_t *in, modbus_transport_t *out)
{
    if (in == NULL || out == NULL) {
        return false;
    }
    *out = *in;
    if (!s_ready) {
        return true;   /* init failed: plain, as before */
    }
    if (s_used >= PLC_SECURE_SERVICE_MAX_LINKS) {
        log_error(TAG, "no free secure link slot");
        return false;
    }

    const uint8_t i = s_used;
    s_inner[i].ctx     = in->ctx;
    s_inner[i].read    = in->read;
    s_inner[i].write   = in->write;
    s_inner[i].process = in->process;

    plc_secure_io_t outer;
    const plc_secure_framing_t fr = (in->kind == MODBUS_TRANSPORT_KIND_TCP) ? PLC_SECURE_FRAMING_TCP
                                                                            : PLC_SECURE_FRAMING_RTU;
    if (!plc_secure_link_attach(&s_links[i], &s_inner[i], fr, in->unit_id, &outer)) {
        log_error(TAG, "attach failed");
        return false;
    }
    s_used++;

    out->ctx     = outer.ctx;
    out->read    = outer.read;
    out->write   = outer.write;
    out->process = outer.process;
    /* kind, unit_id, frame_sync stay those of *in */
    return true;
}

void plc_secure_service_poll(void)
{
#if !SX_OS_USE_FREERTOS
    if (s_ready && s_hs_cfg_valid) {
        (void)plc_secure_link_hs_service(sx_get_tick_ms());   /* runs ~11 ms when a handshake is queued */
    }
#endif
}

#else /* !SPLC_SECURE_ENABLE */

void plc_secure_service_init(void) {}

bool plc_secure_service_wrap(const modbus_transport_t *in, modbus_transport_t *out)
{
    if (in == NULL || out == NULL) {
        return false;
    }
    *out = *in;
    return true;
}

void plc_secure_service_poll(void) {}

#endif