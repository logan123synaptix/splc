/* Danh sách khối do thuật toán sinh địa chỉ (SPLC_CONFIG_BLOCK_NEW.md, mục 2.1).
 * Chỉ NỐI THÊM CUỐI: không đổi chỗ, không xóa, không tái dùng kind_id, không đổi ALIGN.
 * Thêm loại mới thì tăng SPLC_BLOCK_MAPPING_VERSION. */
#ifndef SPLC_LOCATE_BLOCK_MAPPING_H
#define SPLC_LOCATE_BLOCK_MAPPING_H

#define SPLC_BLOCK_MAPPING_VERSION  1U

/*        tên          kind_id  ALIGN */
#define SPLC_BLOCK_MAPPING(X)          \
    X(RULE,            1,   0x100)     \
    X(TIMER,           2,   0x100)     \
    X(COUNTER,         3,   0x40)      \
    X(MB_READ,         4,   0x100)     \
    X(MB_WRITE,        5,   0x100)     \
    X(PULSE,           6,   0x100)     \
    X(WIFI,            7,   0x100)     \
    X(PORT_TABLE,      8,   0x100)     \
    X(ZIGBEE,          9,   0x100)     \
    X(PUB_HTTP,       10,   0x100)     \
    X(SUB,            11,   0x100)     \
    X(BROKER_CLUSTER, 12,   0x100)     \
    X(HEADERS,        13,   0x100)     \
    X(TCP_CLIENT,     14,   0x100)     \
    X(RULE_XFER,      15,   0x100)

#endif