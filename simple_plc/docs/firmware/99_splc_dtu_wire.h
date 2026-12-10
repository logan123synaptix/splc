/**
 * @file splc_dtu_wire.h
 * @brief SynaptiX DTU Gateway Subsystem Wire Contract (0x1600 - 0x16BF)
 * @standard SPLC-SPEC-DTU-001
 *
 * Copyright (c) SynaptiX Automation. All rights reserved.
 */

#ifndef SPLC_DTU_WIRE_H
#define SPLC_DTU_WIRE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 1)

/**
 * @brief 0x1600 - 0x163F: Cấu hình HTTP REST Client của DTU (Đúng chuẩn 128 Bytes / 64 Regs)
 */
typedef struct {
    uint8_t  enabled;           /**< 0 = Tắt, 1 = Bật */
    uint8_t  method;            /**< 0 = POST, 1 = PUT */
    uint16_t timeout_sec;       /**< Thời gian chờ phản hồi HTTP (mặc định 10s) */
    uint16_t interval_sec;      /**< Chu kỳ gửi định kỳ khi trigger_mode = 1 (s) */
    uint8_t  trigger_mode;      /**< 0 = OnDataReceived (Sự kiện), 1 = Periodic (Chu kỳ) */
    uint8_t  reserved0;         /**< Đệm căn lề */
    char     url[64];           /**< Endpoint URL kết thúc bằng ký tự NULL */
    char     headers[56];       /**< Custom HTTP Headers (VD: Authorization: Bearer ...) */
} splc_dtu_http_config_t;

/**
 * @brief 0x1640 - 0x167F: Cấu hình TCP Socket Client / Server (Đúng chuẩn 128 Bytes / 64 Regs)
 */
typedef struct {
    uint8_t  enabled;                 /**< 0 = Tắt, 1 = Bật */
    uint8_t  socket_mode;             /**< 0 = Client, 1 = Server */
    uint16_t remote_port;             /**< Cổng máy chủ từ xa khi Mode = Client */
    uint16_t local_port;              /**< Cổng lắng nghe cục bộ khi Mode = Server */
    uint16_t reconnect_delay_sec;     /**< Thời gian thử lại kết nối khi đứt socket (s) */
    uint16_t heartbeat_interval_sec;  /**< Chu kỳ gửi gói tin giữ phiên PING (s) */
    uint8_t  registration_type;       /**< 0 = None, 1 = OnConnect, 2 = PrependToEveryPacket */
    uint8_t  reserved0;               /**< Đệm căn lề */
    char     remote_host[48];         /**< IP hoặc Domain máy chủ từ xa */
    char     heartbeat_payload[16];   /**< Chuỗi ký tự Heartbeat (mặc định "PING") */
    char     registration_payload[52];/**< Chuỗi định danh báo danh trạm (VD: "ID:STATION_01") */
} splc_dtu_tcp_config_t;

/**
 * @brief 0x1680 - 0x16BF: Cấu hình Định Tuyến & Ngắt Khung RS-485 (Đúng chuẩn 128 Bytes / 64 Regs)
 */
typedef struct {
    uint16_t routing_control;   /**< +0: Bit 0=Enabled, Bit 1..3=SerialMode, Bit 4..7=UplinkMode, Bit 8..15=PortIndex */
    uint16_t frame_timeout_ms;  /**< +1: Delimiter Timeout t3.5 (mặc định 20ms) */
    uint16_t max_packet_size;   /**< +2: Kích thước tối đa bộ đệm gói tin (512..2048) */
    uint16_t payload_meta;      /**< +3: Low Byte = payload_mode, High Byte = payload_flags */
    uint16_t http_busy_tag;     /**< +4: Chỉ số Tag Busy của HTTP Client (0xFFFF = không dùng) */
    uint16_t http_done_tag;     /**< +5: Chỉ số Tag Done của HTTP Client (0xFFFF = không dùng) */
    uint16_t http_error_tag;    /**< +6: Chỉ số Tag Error của HTTP Client (0xFFFF = không dùng) */
    uint16_t tcp_done_tag;      /**< +7: Chỉ số Tag Done của TCP Client (0xFFFF = không dùng) */
    uint16_t tcp_error_tag;     /**< +8: Chỉ số Tag Error của TCP Client (0xFFFF = không dùng) */
    uint16_t http_trig_tag;     /**< +9: Chỉ số Tag kích hoạt Event HTTP Client (0xFFFF = không dùng) */
    uint16_t http_status_tag;   /**< +10: Chỉ số Tag mã trạng thái HTTP StatusCode (0xFFFF = không dùng) */
    uint16_t tcp_send_tag;      /**< +11: Chỉ số Tag kích hoạt gửi gói TCP Client (0xFFFF = không dùng) */
    uint16_t tcp_connected_tag; /**< +12: Chỉ số Tag trạng thái kết nối TCP Conn (0xFFFF = không dùng) */
    uint16_t reserved[51];      /**< +13..+63: Đệm căn chỉnh 128 bytes */
} splc_dtu_routing_config_t;

#pragma pack(pop)

/* --- Static Assertions for Wire Contract Integrity (C11 / C++11) --- */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(splc_dtu_http_config_t) == 128, "splc_dtu_http_config_t must be exactly 128 bytes");
_Static_assert(sizeof(splc_dtu_tcp_config_t) == 128, "splc_dtu_tcp_config_t must be exactly 128 bytes");
_Static_assert(sizeof(splc_dtu_routing_config_t) == 128, "splc_dtu_routing_config_t must be exactly 128 bytes");
#elif defined(__cplusplus) && __cplusplus >= 201103L
static_assert(sizeof(splc_dtu_http_config_t) == 128, "splc_dtu_http_config_t must be exactly 128 bytes");
static_assert(sizeof(splc_dtu_tcp_config_t) == 128, "splc_dtu_tcp_config_t must be exactly 128 bytes");
static_assert(sizeof(splc_dtu_routing_config_t) == 128, "splc_dtu_routing_config_t must be exactly 128 bytes");
#endif

#ifdef __cplusplus
}
#endif

#endif /* SPLC_DTU_WIRE_H */