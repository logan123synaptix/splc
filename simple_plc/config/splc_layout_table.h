/* Bảng mô tả khối 0x0A40 (SPLC_CONFIG_BLOCK_NEW.md, mục 7). Thuần logic, không phụ thuộc phần cứng.
 * Sinh dữ liệu bảng từ splc_config_block.h, đọc theo địa chỉ, xử lý ghi thanh ghi chọn, CRC-32.
 * plc_modbus_cfg.c include file này khi build khai SPLC_BOARD_PROFILE_H. File phải được include
 * SAU splc_opt.h để cờ khối suy đúng từ SPLC_*_ENABLE.
 * Board phải khai SPLC_CFG_WIRE_PROFILE (cùng giá trị với wire_profile trong resource info). */
#ifndef SPLC_LAYOUT_TABLE_H
#define SPLC_LAYOUT_TABLE_H

#include <stdint.h>
#include <stdbool.h>
#include "splc_config_block.h"

#ifndef SPLC_CFG_WIRE_PROFILE
#error "Board phai khai SPLC_CFG_WIRE_PROFILE"
#endif

/* Bit 18 của HARDWARE_CAPABILITIES (0x0A08): board có bảng mô tả khối 0x0A40.
 * [ĐỀ XUẤT mục 5.7, chờ App xác nhận]. */
#define SPLC_CAP_LAYOUT_TABLE   0x00040000UL
_Static_assert(SPLC_CAP_LAYOUT_TABLE == (1UL << 18), "SPLC_CAP_LAYOUT_TABLE phai la bit 18");

/* ---- vị trí ---- */
#define SPLC_LT_TABLE_VERSION   1U
#define SPLC_LT_HDR_ADDR        0x0A40   /* header 12 thanh ghi, 0x0A4C..0x0A4F dự trữ (đọc ra 0) */
#define SPLC_LT_HDR_REGS        12
#define SPLC_LT_SEL_ADDR        0x0A50   /* thanh ghi chọn: ghi chỉ số mục, đọc lại (echo) */
#define SPLC_LT_WIN_REGS        13       /* chọn + 12 trường */
#define SPLC_LT_LAST_ADDR       (SPLC_LT_SEL_ADDR + SPLC_LT_WIN_REGS - 1)   /* 0x0A5C */
#define SPLC_LT_FIELDS          12

/* chỉ số trong header */
enum { SPLC_LT_H_TABLE_VER, SPLC_LT_H_MAPPING_VER, SPLC_LT_H_WIRE_PROFILE, SPLC_LT_H_ENTRIES,
       SPLC_LT_H_WIN_REGS, SPLC_LT_H_CHAIN_START, SPLC_LT_H_SIG_HI, SPLC_LT_H_SIG_LO };
/* thứ tự 12 trường của một mục (thanh ghi +1..+12 của cửa sổ) */
enum { SPLC_LT_F_KIND, SPLC_LT_F_FLAGS, SPLC_LT_F_BASE, SPLC_LT_F_COUNT, SPLC_LT_F_STRIDE,
       SPLC_LT_F_MAX_PINS, SPLC_LT_F_P0, SPLC_LT_F_P1, SPLC_LT_F_P2, SPLC_LT_F_P3, SPLC_LT_F_P4,
       SPLC_LT_F_RSV };

/* ---- flags: bit 0 = khối được build (tắt vẫn giữ chỗ), suy từ SPLC_*_ENABLE; macro ENABLE không
 *      khai (test host thuần thư viện) thì tính là 1. Các bit khác bằng 0. ---- */
#ifndef SPLC_LT_FLAGS_RULE
#define SPLC_LT_FLAGS_RULE 1
#endif
#ifndef SPLC_LT_FLAGS_TIMER
#define SPLC_LT_FLAGS_TIMER 1
#endif
#ifndef SPLC_LT_FLAGS_COUNTER
#define SPLC_LT_FLAGS_COUNTER 1
#endif
#ifndef SPLC_LT_FLAGS_MB_READ
#if (defined(SPLC_MBM_ENABLE) && !SPLC_MBM_ENABLE)
#define SPLC_LT_FLAGS_MB_READ 0
#else
#define SPLC_LT_FLAGS_MB_READ 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_MB_WRITE
#if (defined(SPLC_MBM_ENABLE) && !SPLC_MBM_ENABLE) || (defined(SPLC_MBW_ENABLE) && !SPLC_MBW_ENABLE)
#define SPLC_LT_FLAGS_MB_WRITE 0
#else
#define SPLC_LT_FLAGS_MB_WRITE 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_PULSE
#if (defined(SPLC_PULSE_ENABLE) && !SPLC_PULSE_ENABLE)
#define SPLC_LT_FLAGS_PULSE 0
#else
#define SPLC_LT_FLAGS_PULSE 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_WIFI
#if (defined(SPLC_WIFI_ENABLE) && !SPLC_WIFI_ENABLE)
#define SPLC_LT_FLAGS_WIFI 0
#else
#define SPLC_LT_FLAGS_WIFI 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_PORT_TABLE
#if (defined(SPLC_MBM_ENABLE) && !SPLC_MBM_ENABLE)
#define SPLC_LT_FLAGS_PORT_TABLE 0
#else
#define SPLC_LT_FLAGS_PORT_TABLE 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_ZIGBEE
#if (defined(SPLC_ZIGBEE_ENABLE) && !SPLC_ZIGBEE_ENABLE)
#define SPLC_LT_FLAGS_ZIGBEE 0
#else
#define SPLC_LT_FLAGS_ZIGBEE 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_PUB_HTTP
#if (defined(SPLC_MQTT_ENABLE) && !SPLC_MQTT_ENABLE)
#define SPLC_LT_FLAGS_PUB_HTTP 0
#else
#define SPLC_LT_FLAGS_PUB_HTTP 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_SUB
#if (defined(SPLC_MQTT_ENABLE) && !SPLC_MQTT_ENABLE) || (defined(SPLC_MQTT_SUB_ENABLE) && !SPLC_MQTT_SUB_ENABLE)
#define SPLC_LT_FLAGS_SUB 0
#else
#define SPLC_LT_FLAGS_SUB 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_BROKER_CLUSTER
#if (defined(SPLC_MQTT_ENABLE) && !SPLC_MQTT_ENABLE)
#define SPLC_LT_FLAGS_BROKER_CLUSTER 0
#else
#define SPLC_LT_FLAGS_BROKER_CLUSTER 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_HEADERS
#if (defined(SPLC_MQTT_ENABLE) && !SPLC_MQTT_ENABLE)
#define SPLC_LT_FLAGS_HEADERS 0
#else
#define SPLC_LT_FLAGS_HEADERS 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_TCP_CLIENT
#if (defined(SPLC_TCP_ENABLE) && !SPLC_TCP_ENABLE)
#define SPLC_LT_FLAGS_TCP_CLIENT 0
#else
#define SPLC_LT_FLAGS_TCP_CLIENT 1
#endif
#endif
#ifndef SPLC_LT_FLAGS_RULE_XFER
#define SPLC_LT_FLAGS_RULE_XFER 1
#endif

/* ---- max_pins, p0..p4 của từng loại (mục 7); loại khác bằng 0 ---- */
#define SPLC_LT_PARAMS_RULE            0, 0, 0, 0, 0, 0
#define SPLC_LT_PARAMS_TIMER           0, 0, 0, 0, 0, 0
#define SPLC_LT_PARAMS_COUNTER         0, 0, 0, 0, 0, 0
#define SPLC_LT_PARAMS_MB_READ         SPLC_CFG_MB_READ_PINS, 0, 0, 0, 0, 0
#define SPLC_LT_PARAMS_MB_WRITE        SPLC_CFG_MB_WRITE_PINS, 0, 0, 0, 0, 0
#define SPLC_LT_PARAMS_PULSE           0, 0, 0, 0, 0, 0
/* Wi-Fi p0 / p1 follow the temporary "0 = default" convention (docs/SPLC_CONFIG_BLOCK_NEW.md section 7):
 * 0 when the value is the default (32 / 64), the real number otherwise. */
#define SPLC_LT_WIFI_P0 ((SPLC_CFG_WIFI_SSID_CHARS) == 32 ? 0 : (SPLC_CFG_WIFI_SSID_CHARS))
#define SPLC_LT_WIFI_P1 ((SPLC_CFG_WIFI_PASS_CHARS) == 64 ? 0 : (SPLC_CFG_WIFI_PASS_CHARS))
#define SPLC_LT_PARAMS_WIFI            0, SPLC_LT_WIFI_P0, SPLC_LT_WIFI_P1, 0, 0, 0
#define SPLC_LT_PARAMS_PORT_TABLE      0, 0, 0, 0, 0, 0
#define SPLC_LT_PARAMS_ZIGBEE          0, 0, 0, 0, 0, 0
#define SPLC_LT_PARAMS_PUB_HTTP        0, SPLC_CFG_PUB_TAGS, SPLC_CFG_PUB_TOPIC_CHARS, \
                                       SPLC_CFG_HTTP_URL_CHARS, SPLC_CFG_TMPL_BYTES, 0
#define SPLC_LT_PARAMS_SUB             SPLC_CFG_SUB_PINS, SPLC_CFG_SUB_TOPIC_CHARS, \
                                       SPLC_CFG_SUB_KEY_CHARS, 0, 0, 0
#define SPLC_LT_PARAMS_BROKER_CLUSTER  0, SPLC_CFG_BROKER_HOST_CHARS, SPLC_CFG_BROKER_CRED_CHARS, \
                                       SPLC_CFG_WILL_TOPIC_CHARS, SPLC_CFG_WILL_PAYLOAD_CHARS, 0
#define SPLC_LT_PARAMS_HEADERS         0, SPLC_CFG_HDR_CHARS, 0, 0, 0, 0
#define SPLC_LT_PARAMS_TCP_CLIENT      0, SPLC_CFG_TCP_TAGS, SPLC_CFG_TCP_HOST_CHARS, \
                                       SPLC_CFG_TCP_HB_CHARS, SPLC_CFG_TCP_REG_CHARS, \
                                       SPLC_CFG_TCP_TMPL_CHARS
#define SPLC_LT_PARAMS_RULE_XFER       0, 0, 0, 0, 0, 0

/* ---- kiểm: mọi trường vừa 16 bit ---- */
#define SPLC_LT_FITS(v)  ((v) >= 0 && (v) <= 0xFFFF)
#define SPLC_LT_FIT6(a, b, c, d, e, f) \
    (SPLC_LT_FITS(a) && SPLC_LT_FITS(b) && SPLC_LT_FITS(c) && \
     SPLC_LT_FITS(d) && SPLC_LT_FITS(e) && SPLC_LT_FITS(f))
#define SPLC_LT_CALL(m, args)  m args

#define SPLC_LT_X_CHECK(n, id, al)                                                   \
    _Static_assert(SPLC_LT_FITS(SPLC_BASE_##n) && SPLC_LT_FITS(SPLC_COUNT_##n)       \
                   && SPLC_LT_FITS(SPLC_STRIDE_##n) && SPLC_LT_FITS(SPLC_RSV_##n),   \
                   "truong bang mo ta vuot 16 bit: " #n);                            \
    _Static_assert(SPLC_LT_CALL(SPLC_LT_FIT6, (SPLC_LT_PARAMS_##n)),                 \
                   "tham so bang mo ta vuot 16 bit: " #n);                           \
    _Static_assert((SPLC_LT_FLAGS_##n) == 0 || (SPLC_LT_FLAGS_##n) == 1,             \
                   "flags chi dung bit 0: " #n);
SPLC_BLOCK_MAPPING(SPLC_LT_X_CHECK)

_Static_assert(SPLC_BLOCK_KIND_COUNT >= 1 && SPLC_BLOCK_KIND_COUNT <= 0xFFFF, "so muc bang");
_Static_assert(SPLC_CFG_WIRE_PROFILE >= 0 && SPLC_CFG_WIRE_PROFILE <= 0xFFFF, "WireProfile 16 bit");
_Static_assert(SPLC_CFG_CHAIN_START <= 0xFFFF, "CHAIN_START 16 bit");
_Static_assert(SPLC_LT_LAST_ADDR < 0x0B00, "bang mo ta de len vung sau 0x0AFF");

/* ---- dữ liệu bảng: sinh lúc biên dịch ---- */
#define SPLC_LT_X_ENTRY(n, id, al)                                                   \
    { (id), (SPLC_LT_FLAGS_##n), SPLC_BASE_##n, SPLC_COUNT_##n, SPLC_STRIDE_##n,     \
      SPLC_LT_PARAMS_##n, SPLC_RSV_##n },

static const uint16_t splc_lt_entry[SPLC_BLOCK_KIND_COUNT][SPLC_LT_FIELDS] = {
    SPLC_BLOCK_MAPPING(SPLC_LT_X_ENTRY)
};

/* ---- CRC-32/ISO-HDLC (đa thức 0xEDB88320, khởi tạo và xor cuối 0xFFFFFFFF), mỗi thanh ghi
 *      2 byte big-endian ---- */
static inline uint32_t splc_lt_crc_byte(uint32_t crc, uint8_t b)
{
    crc ^= b;
    for (int k = 0; k < 8; k++) {
        crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
    return crc;
}

static inline uint32_t splc_lt_crc_reg(uint32_t crc, uint16_t reg)
{
    crc = splc_lt_crc_byte(crc, (uint8_t)(reg >> 8));
    return splc_lt_crc_byte(crc, (uint8_t)(reg & 0xFFU));
}

/* Giá trị header (chỉ số 0..11), trừ chữ ký +6..+7. */
static inline uint16_t splc_lt_hdr_raw(unsigned i)
{
    switch (i) {
    case SPLC_LT_H_TABLE_VER:     return (uint16_t)SPLC_LT_TABLE_VERSION;
    case SPLC_LT_H_MAPPING_VER:   return (uint16_t)SPLC_BLOCK_MAPPING_VERSION;
    case SPLC_LT_H_WIRE_PROFILE:  return (uint16_t)SPLC_CFG_WIRE_PROFILE;
    case SPLC_LT_H_ENTRIES:       return (uint16_t)SPLC_BLOCK_KIND_COUNT;
    case SPLC_LT_H_WIN_REGS:      return (uint16_t)SPLC_LT_WIN_REGS;
    case SPLC_LT_H_CHAIN_START:   return (uint16_t)SPLC_CFG_CHAIN_START;
    default:                      return 0;
    }
}

/* Chữ ký: header +0..+5 và +8..+11, rồi 12 trường của mọi mục theo chỉ số (không gồm thanh ghi chọn). */
static inline uint32_t splc_lt_crc32(void)
{
    uint32_t crc = 0xFFFFFFFFU;
    for (unsigned i = 0; i < SPLC_LT_HDR_REGS; i++) {
        if (i == SPLC_LT_H_SIG_HI || i == SPLC_LT_H_SIG_LO) {
            continue;
        }
        crc = splc_lt_crc_reg(crc, splc_lt_hdr_raw(i));
    }
    for (unsigned e = 0; e < SPLC_BLOCK_KIND_COUNT; e++) {
        for (unsigned f = 0; f < SPLC_LT_FIELDS; f++) {
            crc = splc_lt_crc_reg(crc, splc_lt_entry[e][f]);
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

/* ---- trạng thái và truy cập thanh ghi ---- */
typedef struct {
    uint16_t sel;                 /* chỉ số mục đang chọn; chưa ghi lần nào thì 0 */
} splc_lt_t;

static inline void splc_lt_init(splc_lt_t *t)
{
    t->sel = 0;
}

/* Đọc một thanh ghi. false = địa chỉ không thuộc bảng (0x0A40..0x0A5C); caller xử lý theo vùng khác.
 * Chữ ký tính lại mỗi lần đọc +6/+7 (thuần logic, không bộ nhớ đệm). */
static inline bool splc_lt_read(const splc_lt_t *t, uint16_t addr, uint16_t *out)
{
    if (addr < SPLC_LT_HDR_ADDR || addr > SPLC_LT_LAST_ADDR) {
        return false;
    }
    unsigned off = (unsigned)(addr - SPLC_LT_HDR_ADDR);
    if (off < SPLC_LT_HDR_REGS) {
        if (off == SPLC_LT_H_SIG_HI) {
            *out = (uint16_t)(splc_lt_crc32() >> 16);
        } else if (off == SPLC_LT_H_SIG_LO) {
            *out = (uint16_t)(splc_lt_crc32() & 0xFFFFU);
        } else {
            *out = splc_lt_hdr_raw(off);
        }
    } else if (addr < SPLC_LT_SEL_ADDR) {
        *out = 0;                                  /* 0x0A4C..0x0A4F dự trữ */
    } else if (addr == SPLC_LT_SEL_ADDR) {
        *out = t->sel;
    } else {
        *out = splc_lt_entry[t->sel][addr - SPLC_LT_SEL_ADDR - 1];
    }
    return true;
}

typedef enum {
    SPLC_LT_WR_OK = 0,
    SPLC_LT_WR_NOT_TABLE,         /* địa chỉ ngoài bảng: không phải việc của thư viện này */
    SPLC_LT_WR_ILLEGAL_ADDR,      /* trong bảng nhưng chỉ đọc */
    SPLC_LT_WR_ILLEGAL_VALUE      /* chỉ số >= số mục: Modbus exception "giá trị sai", sel giữ nguyên */
} splc_lt_wr_t;

/* Chỉ 0x0A50 ghi được. */
static inline splc_lt_wr_t splc_lt_write(splc_lt_t *t, uint16_t addr, uint16_t value)
{
    if (addr < SPLC_LT_HDR_ADDR || addr > SPLC_LT_LAST_ADDR) {
        return SPLC_LT_WR_NOT_TABLE;
    }
    if (addr != SPLC_LT_SEL_ADDR) {
        return SPLC_LT_WR_ILLEGAL_ADDR;
    }
    if (value >= SPLC_BLOCK_KIND_COUNT) {
        return SPLC_LT_WR_ILLEGAL_VALUE;
    }
    t->sel = value;
    return SPLC_LT_WR_OK;
}

#endif