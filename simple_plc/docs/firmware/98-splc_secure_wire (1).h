/**
 * @file splc_secure_wire.h
 * @brief SynaptiX Secure Transport Protocol Wire Contract ICD
 * @standard SPLC-SPEC-SECURITY-001
 * 
 * Copyright (c) SynaptiX Automation. All rights reserved.
 */

#ifndef SPLC_SECURE_WIRE_H
#define SPLC_SECURE_WIRE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* --- Magic Start of Frame (SOF) Markers --- */
#define SPLC_SOF_HANDSHAKE_REQ   0x4853  /**< 'S', 'H' (Little-Endian in memory: 0x53, 0x48) */
#define SPLC_SOF_HANDSHAKE_RESP  0x5353  /**< 'S', 'S' (Little-Endian in memory: 0x53, 0x53) */
#define SPLC_SOF_SECURE_DATA     0x5853  /**< 'S', 'X' (Little-Endian in memory: 0x53, 0x58) */

/* --- Protocol Constants --- */
#define SPLC_SECURE_PROTO_V1     0x01
#define SPLC_SECURE_PROTO_V2     0x02
#define SPLC_MODBUS_FC_SECURE    0x64
#define SPLC_SUBFC_HANDSHAKE_REQ 0x01
#define SPLC_SUBFC_HANDSHAKE_RSP 0x02
#define SPLC_SUBFC_SECURE_DATA   0x03
#define SPLC_SUBFC_GET_CERT      0x04

#define SPLC_MAX_PAYLOAD_SIZE     216   /**< Giới hạn Ciphertext thống nhất (RS-485 & TCP non_os, M <= 248B) */
#define SPLC_MAX_RTU_PAYLOAD_SIZE 216   /**< Giới hạn Ciphertext thống nhất (RS-485 <= 253B/256B; TCP MBAP <= 257B/260B; max 105 reg FC 0x03) */
#define SPLC_MAX_TCP_ADU_SIZE     260   /**< Giới hạn tổng khung Modbus TCP MBAP trên firmware non_os (bytes) */
#define SPLC_AUTH_TAG_SIZE       16
#define SPLC_NONCE_SIZE          12
#define SPLC_PUBKEY_COORD_SIZE   32
#define SPLC_PUBKEY_XY_SIZE      64
#define SPLC_SIG_RS_SIZE         64
#define SPLC_SALT_SIZE            16
#define SPLC_UID_SIZE             12
#define SPLC_VENDOR_TOKEN_SIZE    8
#define SPLC_HKDF_OKM_SIZE        68    /**< K_app_to_mcu(32) || K_mcu_to_app(32) || SessionID(4) */
#define SPLC_CHALLENGE_INPUT_SIZE 162   /**< app_salt(16) || mcu_salt(16) || mcu_pub(64) || app_pub(64) || status(1) || ver(1) */

/* --- Status Codes --- */
#define SPLC_STATUS_OK                 0x00
#define SPLC_STATUS_ERR_INVALID_TOKEN  0x01  /**< Dành riêng, MCU phiên bản này không gửi (sai token -> Silent Drop) */
#define SPLC_STATUS_ERR_CRYPTO_BUSY    0x02  /**< Dành riêng, MCU phiên bản này không gửi (non_os tính đồng bộ) */
#define SPLC_STATUS_PASSWORD_REQUIRED  0x03
#define SPLC_STATUS_ERR_BAD_LENGTH     0x04
#define SPLC_STATUS_ERR_LOCKED_OUT     0x05
#define SPLC_STATUS_ERR_NOT_SUPPORTED  0x06

/* --- Inner PLC Password Sub-Commands (Phase 2, inside Secure Tunnel) --- */
#define SPLC_SUBCMD_AUTH_UNLOCK        0x10
#define SPLC_SUBCMD_AUTH_SET_PWD       0x11
#define SPLC_SUBCMD_AUTH_CLEAR_PWD     0x12

/* --- Flash Security Partition Constants --- */
#define SPLC_FLASH_PART_MAGIC          0x53504C43UL  /**< "SPLC" */
#define SPLC_FLASH_PART_SIZE           256
#define SPLC_PRIVKEY_SIZE              32
#define SPLC_HASH_SIZE                 32

#pragma pack(push, 1)

/**
 * @brief Chứng chỉ thiết bị xuất xưởng ký bởi Offline Factory Root CA (144 Bytes)
 */
typedef struct {
    uint8_t  uid_96bit[SPLC_UID_SIZE];         /**< 96-bit STM32 Unique ID */
    uint16_t hw_revision;                      /**< Phiên bản phần cứng */
    uint16_t cert_flags;                       /**< Cờ model / tính năng */
    uint8_t  device_pubkey_xy[SPLC_PUBKEY_XY_SIZE]; /**< ECDSA P-256 Public Key của MCU */
    uint8_t  factory_ca_sig_rs[SPLC_SIG_RS_SIZE];   /**< Chữ ký Root CA trên SHA256(bytes[0..79]) */
} SPLC_DeviceCert_t;

/**
 * @brief Gói tin yêu cầu bắt tay từ SynaptiX IDE (Đúng chuẩn 92 Bytes = 2+1+1+64+16+8)
 */
typedef struct {
    uint16_t magic_sof;                        /**< 0x4853 ('S', 'H') */
    uint8_t  protocol_version;                 /**< 0x02 (PKI v2.0) */
    uint8_t  reserved;                         /**< 0x00 */
    uint8_t  app_pubkey_xy[SPLC_PUBKEY_XY_SIZE];/**< NIST P-256 Ephemeral Public Key (X: 32B, Y: 32B) */
    uint8_t  app_salt[SPLC_SALT_SIZE];         /**< Random Salt do App sinh chống Replay */
    uint8_t  vendor_token[SPLC_VENDOR_TOKEN_SIZE]; /**< HMAC xác thực App chính hãng SynaptiX */
} SPLC_HandshakeReq_t;

/**
 * @brief Gói tin phản hồi bắt tay từ STM32 MCU (Đúng chuẩn 148 Bytes = 2+1+1+64+16+64, vừa 1 khung Modbus RTU)
 */
typedef struct {
    uint16_t magic_sof;                        /**< 0x5353 ('S', 'S') */
    uint8_t  status_code;                      /**< 0x00: OK, 0x03: Password Required */
    uint8_t  mcu_hw_revision;                  /**< Phiên bản bo mạch phần cứng */
    uint8_t  mcu_pubkey_xy[SPLC_PUBKEY_XY_SIZE];/**< NIST P-256 Ephemeral Public Key của MCU */
    uint8_t  mcu_salt[SPLC_SALT_SIZE];         /**< Random Salt do TRNG của STM32 sinh ra */
    uint8_t  mcu_challenge_sig_rs[SPLC_SIG_RS_SIZE]; /**< Chữ ký ECDSA chứng minh sở hữu PrivKey */
} SPLC_HandshakeResp_t;

/**
 * @brief Tiêu đề Khung vận chuyển dữ liệu mã hóa (16 Bytes Header)
 */
typedef struct {
    uint16_t magic_sof;          /**< 0x5853 ('S', 'X') */
    uint16_t payload_len;        /**< Số byte của ciphertext (1..216) */
    uint32_t session_id;         /**< ID phiên làm việc ngẫu nhiên */
    uint64_t packet_counter;     /**< Bộ đếm gói tin tăng dần đơn điệu */
} SPLC_SecureHeader_t;

/**
 * @brief Cấu trúc phong bì mã hóa hoàn chỉnh trên đường truyền (Envelope)
 */
typedef struct {
    SPLC_SecureHeader_t header;
    uint8_t             ciphertext_and_tag[SPLC_MAX_PAYLOAD_SIZE + SPLC_AUTH_TAG_SIZE];
} SPLC_SecureFrame_t;

/**
 * @brief Phân vùng Flash bảo mật 256 Bytes nạp 1 lần tại xưởng (Mục 6.2 ICD)
 */
typedef struct {
    uint32_t          magic_provisioned;                 /**< 0x00..0x03: 0x53504C43 ("SPLC") */
    uint8_t           strict_security_enforced;          /**< 0x04: 0x01 = Bật Silent Drop */
    uint8_t           reserved[3];                       /**< 0x05..0x07: 0x00 */
    uint8_t           device_privkey[SPLC_PRIVKEY_SIZE]; /**< 0x08..0x27: ECDSA P-256 Private Key */
    SPLC_DeviceCert_t device_cert;                       /**< 0x28..0xB7: Chứng chỉ 144 Bytes */
    uint8_t           reserved_tail[68];                 /**< 0xB8..0xFB: Đệm dự phòng (0xFF) */
    uint32_t          crc32;                             /**< 0xFC..0xFF: CRC-32 IEEE 802.3 trên bytes[0x00..0xFB] */
} SPLC_FlashSecurityPartition_t;

#pragma pack(pop)

/* --- Static Assertions for Wire Contract Integrity (C11 / C++11) --- */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(SPLC_DeviceCert_t) == 144, "SPLC_DeviceCert_t must be exactly 144 bytes");
_Static_assert(sizeof(SPLC_HandshakeReq_t) == 92, "SPLC_HandshakeReq_t must be exactly 92 bytes");
_Static_assert(sizeof(SPLC_HandshakeResp_t) == 148, "SPLC_HandshakeResp_t must be exactly 148 bytes");
_Static_assert(sizeof(SPLC_SecureHeader_t) == 16, "SPLC_SecureHeader_t must be exactly 16 bytes");
_Static_assert(sizeof(SPLC_FlashSecurityPartition_t) == 256, "SPLC_FlashSecurityPartition_t must be exactly 256 bytes");
#elif defined(__cplusplus) && __cplusplus >= 201103L
static_assert(sizeof(SPLC_DeviceCert_t) == 144, "SPLC_DeviceCert_t must be exactly 144 bytes");
static_assert(sizeof(SPLC_HandshakeReq_t) == 92, "SPLC_HandshakeReq_t must be exactly 92 bytes");
static_assert(sizeof(SPLC_HandshakeResp_t) == 148, "SPLC_HandshakeResp_t must be exactly 148 bytes");
static_assert(sizeof(SPLC_SecureHeader_t) == 16, "SPLC_SecureHeader_t must be exactly 16 bytes");
static_assert(sizeof(SPLC_FlashSecurityPartition_t) == 256, "SPLC_FlashSecurityPartition_t must be exactly 256 bytes");
#endif

#ifdef __cplusplus
}
#endif

#endif /* SPLC_SECURE_WIRE_H */
