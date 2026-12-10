# SPLC-SPEC-MQTT-003: MQTT TLS/SSL Certificate Staging & Wire Contract ICD

**Tài liệu:** `SPLC-SPEC-MQTT-003`  
**Phiên bản:** `1.1-draft` (bản đồ V3; thay bản `1.0`)  
**Ngày:** `2026-12-10`  
**Tiêu chuẩn liên quan:** `SPLC-SPEC-MQTT-001`, `SPLC-SPEC-MQTT-002`, `IEC 61131-3`  
**Đối tượng:** Kỹ sư Firmware Vi điều khiển (STM32, ESP32, FreeRTOS/Zephyr) & Kỹ sư Phần mềm Studio  
**Tệp Header C quy chuẩn:** [`src/SimplePLC.Protocol/Firmware/simpleplc_protocol_v2_0.h`](file:///g:/HoaNV/Projects/SimplePLC/src/SimplePLC.Protocol/Firmware/simpleplc_protocol_v2_0.h)  

> **Trạng thái (10/12/2026): bản đồ V3 đã CHỐT, firmware CHƯA có code V3.** Firmware hiện hành (mesh_wf `429d711`) đặt khối TLS ở `0x2E80..0x2EC6` (V2); đích V3 là `0x3880..0x38C6`. **Bố cục bên trong khối không đổi**, chỉ đổi địa chỉ gốc (`+0x0A00` so với V2). Bản `1.0` ghi `0x0F00..0x0F46` là địa chỉ của bản đồ rất cũ, không còn đúng với firmware V2 đang chạy.
> Nhãn: **[ĐỌC]** lấy từ code (`plc_mqtt_tls.h`); **[CHỜ XÁC NHẬN]**; **[ĐỀ XUẤT]**; **[CHƯA XÁC MINH]**.

---

## 1. Mục Đích & Nguyên Lý Kiến Trúc (Architectural Overview)

Trong các hệ thống tự động hóa công nghiệp và kho vận hiện đại, việc kết nối MQTTS qua cổng bảo mật `8883` đòi hỏi thiết bị Gateway phải sở hữu chứng chỉ gốc **CA Certificate** (hoặc chứng chỉ Client cho mTLS) để xác thực máy chủ Broker.

Do giới hạn khung truyền Modbus, một tệp chứng chỉ PEM 1.5 KB – 2.5 KB không thể nạp trong một khung đơn lẻ. Tiêu chuẩn **SPLC-SPEC-MQTT-003** xác lập cơ chế **truyền phân mảnh theo struct (Chunked Struct Transfer Protocol)**:
- Chia tệp chứng chỉ thành $N$ khối nhỏ ($N \le 32$).
- Mỗi khối là một struct cố định **128 bytes = đúng 64 thanh ghi Modbus** (`SPLC_CertChunk_t`): 8 byte Header và tối đa 120 byte Payload.
- Vùng đệm Staging tại **`0x3880`**, phản hồi xác nhận **ACK (`0x38C0`)** và lệnh chốt nguyên tử **COMMIT (`0x38C2`)**.

**Thư viện không giữ chứng chỉ [ĐỌC].** Thư viện kiểm từng khối rồi chuyển thẳng cho host qua `splc_mqtt_tls_ops_t`; host tự lưu byte (Flash hoặc RAM) và nạp vào mbedTLS khi nhận `commit()`. Chứng chỉ nằm ở sector Cert riêng (`SPLC_FLASH_CERT_ADDR`, 1 sector, `ST67_CERT_MAX_SIZE` = 3.840 B), không thuộc Rule/Config/Payload và không bị Deploy chạm tới.

---

## 2. Bản Đồ Thanh Ghi Modbus Phân Vùng Certificate (Register Map V3)

| Địa chỉ Holding Reg | V2 (cũ) | Tên Thanh Ghi | Chiều | Kiểu Dữ Liệu | Kích Thước | Chức Năng Kỹ Thuật |
| :--- | :--- | :--- | :---: | :---: | :---: | :--- |
| `0x3880..0x38BF` | `0x2E80..0x2EBF` | `CERT_STAGING_BUFFER` | W | `SPLC_CertChunk_t` | 64 regs (128 B) | Vùng đệm nhận một khối chứng chỉ (FC16). |
| `0x38C0` | `0x2EC0` | `CERT_ACK_CHUNK_INDEX` | R | UINT16 | 1 reg | Chỉ số `chunk_index` của khối cuối cùng đã nhận và chấp nhận (`0xFFFF` = chưa có khối nào). |
| `0x38C1` | `0x2EC1` | `CERT_STATUS_ERROR` | R | UINT16 | 1 reg | `0` = OK / Ready, `1` = Lỗi CRC khối, `2` = Tràn bộ nhớ, `3` = Lỗi ghi Flash. |
| `0x38C2` | `0x2EC2` | `CERT_COMMIT_COMMAND` | W | UINT16 | 1 reg | Ghi `0xA5A5` để lưu vĩnh viễn và nạp vào mbedTLS (đọc ra 0). |
| `0x38C3` | `0x2EC3` | `CERT_ACTIVE_TYPE_MASK` | R | UINT16 | 1 reg | Bit 0: Root CA, bit 1: Client Cert, bit 2: Client Key đang active. |
| `0x38C4` | `0x2EC4` | `CERT_CRC16_ROOT_CA` | R | UINT16 | 1 reg | CRC-16/MODBUS (poly `0xA001`, init `0xFFFF`) của Root CA đang lưu; `0` = không có hoặc chưa biết. |
| `0x38C5` | `0x2EC5` | `CERT_CRC16_CLIENT_CERT` | R | UINT16 | 1 reg | Tương tự, Client Certificate. |
| `0x38C6` | `0x2EC6` | `CERT_CRC16_CLIENT_KEY` | R | UINT16 | 1 reg | Tương tự, Client Private Key. |
| `0x38C7..0x38DF` | `0x2EC7..0x2EDF` | (không ánh xạ) | - | - | 25 regs | FC03/FC16 trả exception `0x02`. |

Vùng ghi/trạng thái là `0x3880..0x38C3` (68 reg); vùng đọc được là `0x3880..0x38C6` (71 reg) **[ĐỌC]**. CRC-16 do thư viện tính trên đúng `total_cert_size` byte nhận được (không NUL, không đệm) và đưa cho host cùng `commit()`; host phải lưu nó cùng chứng chỉ (một bản ghi nguyên tử) hoặc tính lại từ byte đã lưu rồi trả qua `crc16_get()`. Thư viện không giữ bản sao, nên giá trị App đọc không thể lệch với kho của host.

### 2.1. Cờ Điều Khiển Bảo Mật Tại BROKER_CONTROL (`0x3800`)
TLS/mTLS được điều khiển qua bitmask của thanh ghi điều khiển Broker `0x3800` (V2: `0x2E00`):
* **Bit 1 (`0x0002`): `MqttBrokerControlBitUseTls`**: bật TLS/SSL (cổng mặc định 8883).
* **Bit 5 (`0x0020`): `MqttBrokerControlBitUseMtls`**: bật xác thực hai chiều (mTLS); cần bit 1; bắt buộc nạp cả Client Certificate và Client Key khi bắt tay.
* **Bit 6 (`0x0040`): `MqttBrokerControlBitIgnoreHostname`**: bỏ qua kiểm tra khớp tên SAN/CN (kết nối qua IP nội bộ). Host quyết định có làm được không.
* **Bit 7 (`0x0080`): `MqttBrokerControlBitAllowSelfSigned`**: cho phép chứng chỉ tự ký (thử nghiệm LAN). Host quyết định có làm được không.

COMMIT MQTT chỉ chấp nhận `use_tls = 1` sau khi host đã đăng ký các hàm TLS **[ĐỌC]**. Cờ năng lực `0x0A08` bit 7 (`0x0080`, `MQTT_TLS_CERT`) được khai cùng lúc.

---

## 3. Cấu Trúc Nhị Phân Byte-Exact Của Struct (`SPLC_CertChunk_t`)

```c
#pragma pack(push, 1)

typedef struct SPLC_PACKED {
    /* --- HEADER: 8 Bytes = 4 Thanh Ghi Modbus (0x3880..0x3883) --- */
    uint8_t  cert_type;        /* 0x01: Root CA, 0x02: Client Cert, 0x03: Client Key */
    uint8_t  chunk_index;      /* Chỉ số khối: 0, 1, 2, ... (total_chunks - 1) */
    uint8_t  total_chunks;     /* Tổng số khối cần nạp (1 <= N <= 32) */
    uint8_t  chunk_len;        /* Số byte dữ liệu thực trong payload (1..120) */
    uint16_t total_cert_size;  /* Tổng kích thước toàn bộ tệp Certificate (bytes) */
    uint16_t chunk_crc16;      /* CRC-16/MODBUS (poly 0xA001) của đúng chunk_len byte payload */

    /* --- PAYLOAD: 120 Bytes = 60 Thanh Ghi Modbus (0x3884..0x38BF) --- */
    uint8_t  payload[120];     /* Dữ liệu byte chuỗi ASCII PEM hoặc nhị phân DER */
} SPLC_CertChunk_t;

#pragma pack(pop)
```

Trên dây (mỗi thanh ghi big-endian, payload 2 byte mỗi thanh ghi, byte cao trước): `reg 0 = cert_type << 8 | chunk_index`, `reg 1 = total_chunks << 8 | chunk_len`, `reg 2 = total_cert_size`, `reg 3 = chunk_crc16`, `reg 4..63 = payload` **[ĐỌC]**.

---

## 4. Quy Trình Vận Hành Bắt Tay Nạp Chứng Chỉ (Handshake Sequence)

Cơ chế nạp phân đoạn được tích hợp vào quy trình **Deploy** của SynaptiX IDE. Smart Sync dựa trên CRC-16 chỉ truyền tệp khi có thay đổi thực tế, giữ tuổi thọ Flash và tốc độ Deploy trong các lần nạp logic thường nhật:

```text
Host (Studio Deploy Pipeline)                                      MCU Gateway
     │                                                                  │
     │ 1. Đọc HardwareCapabilities (0x0A08)                             │
     ├─────────────────────────────────────────────────────────────────>│
     │<─────────────────────────────────────────────────────────────────┤ (Có cờ 0x0080: MQTT_TLS_CERT)
     │                                                                  │
     │ 2. Đọc ActiveMask & Checksum (FC03 Read 4 regs 0x38C3..0x38C6)   │
     ├─────────────────────────────────────────────────────────────────>│
     │<─────────────────────────────────────────────────────────────────┤ Trả về ActiveMask, CrcRootCa,
     │                                                                  │ CrcClientCert, CrcClientKey
     │                                                                  │
     ├─► [ĐỐI SOÁT CHECKSUM]: So sánh với CRC-16 của file trên Host:    │
     │   * Nếu ActiveMask đủ VÀ tất cả CRC-16 trùng khớp 100%:          │
     │     ==> BỎ QUA truyền chunks, tiến hành Deploy Logic ngay        │
     │                                                                  │
     │   * Nếu thiếu ActiveMask HOẶC CRC-16 lệch (chứng chỉ mới):       │
     │     ==> TRUYỀN PHÂN ĐOẠN CHO TỆP BỊ LỆCH:                        │
     │                                                                  │
     │ 3. Gửi Chunk 0: FC16 Write 64 regs vào 0x3880                    │
     ├─────────────────────────────────────────────────────────────────>│
     │                                                                  │ Kiểm tra chunk_crc16 (poly 0xA001)
     │                                                                  │ Chuyển khối cho host lưu
     │                                                                  │ Set CERT_ACK = 0 (0x38C0), Status = 0
     │ 4. Đọc CERT_ACK (0x38C0) & Status (0x38C1)                       │
     ├─────────────────────────────────────────────────────────────────>│
     │<─────────────────────────────────────────────────────────────────┤ ACK = 0, Status = 0 (OK)
     │                                                                  │
     │ ... Lặp lại các Chunk 1 .. (N - 1) ...                           │
     │                                                                  │
     │ 5. Ghi COMMIT_COMMAND: FC16 Write 0xA5A5 vào 0x38C2              │
     ├─────────────────────────────────────────────────────────────────>│
     │                                                                  │ Đối soát đủ khối và đúng số byte
     │                                                                  │ Tính CRC-16 toàn tệp -> 0x38C4..0x38C6
     │                                                                  │ Host chốt lưu vĩnh viễn
     │                                                                  │ Host nạp vào mbedTLS
     │                                                                  │ Cập nhật CERT_ACTIVE_MASK (0x38C3)
     │ 6. Đọc xác nhận hoàn tất (FC03 Read 0x38C3..0x38C6)              │
     ├─────────────────────────────────────────────────────────────────>│
     │<─────────────────────────────────────────────────────────────────┤ Mask đã bật bit, CRC cập nhật
     │                                                                  │
     │ (Nếu là Mutual TLS, lặp lại bước 3-6 cho Client Cert & Key)      │
     │                                                                  │
     │ 7. Hoàn tất nạp chứng chỉ -> Tiếp tục Staging & Commit Rules     │
```

COMMIT của chứng chỉ (`0x38C2`) **độc lập** với COMMIT MQTT (`0x38E0`). Thứ tự khuyến nghị: nạp chứng chỉ trước, rồi mới ghi Broker có `use_tls = 1` và COMMIT MQTT.

---

## 5. Xử Lý Ngoại Lệ & Cơ Chế Fail-Safe

**Phía thư viện [ĐỌC `plc_mqtt_tls.h`]**: sai điều gì dưới đây thì Modbus trả exception `0x03` và không đổi gì:
- Header: `cert_type` 1..3, `total_chunks` 1..32, `chunk_index < total_chunks`, `chunk_len` 1..120 và `<= total_cert_size`, `total_chunks <= total_cert_size <= total_chunks × 120`.
- Thứ tự: khối 0 mở (hoặc mở lại) một lần truyền; mọi khối khác phải thuộc lần truyền đang mở (cùng type, `total_chunks`, `total_cert_size`) và đúng là khối kế tiếp; số byte không vượt `total_cert_size`.
- Gửi lại: khối vừa được ACK mà gửi lại với cùng CRC và độ dài (mất ACK) thì được ACK lại và **không** chuyển cho host lần thứ hai; cùng chỉ số mà khác CRC hoặc độ dài thì bị từ chối.
- COMMIT: chỉ nhận `0xA5A5`; phải có lần truyền đang mở và đủ khối, đủ byte; nếu không thì `0x03` và lần truyền vẫn mở.

1. **Lỗi CRC khối (`CERT_STATUS_ERROR = 1`):** không có exception; ACK giữ nguyên, Status = 1, lần truyền vẫn mở. App gửi lại khối đó (App thử tối đa 3 lần).
2. **Lỗi từ host:** host trả `begin/chunk/commit` khác 0 thì Status = 2 (nếu giá trị trả về là 2, tràn bộ nhớ) hoặc 3 (mọi giá trị khác), ACK không đổi, lần truyền bị hủy (host `abort`), chứng chỉ cũ được giữ. Status về 0 ở khối đúng hoặc COMMIT đúng kế tiếp.
3. **Hết thời gian chờ:** mỗi lệnh ghi khối có timeout 1.500 ms phía App; sau 3 lần thử không có ACK, App hủy việc nạp và giữ chứng chỉ cũ trên MCU **[phía App, CHƯA XÁC MINH]**. Phía firmware: lần truyền im lặng 30 giây thì bị hủy (host `abort`).
4. **Rollback an toàn:** chứng chỉ mới chỉ thay chứng chỉ cũ sau khi COMMIT `0xA5A5` thành công; lỗi ở commit của host thì chứng chỉ trước đó vẫn hợp lệ.
5. **FACTORY_RESET** hủy lần truyền đang mở và gọi `clear()` của host (xóa mọi chứng chỉ); `CLEAR_RULES` thì không.

---

## 6. KIỂM THỬ

Chưa có code V3 nên **chưa có kết quả kiểm thử** cho bản đồ mới.

| Mã | Nội dung | Trạng thái |
|---|---|---|
| TLS-V3-TC01 | Nạp Root CA 2 khối qua `0x3880`, ACK `0x38C0` tăng đúng, COMMIT `0x38C2`, mask `0x38C3` bit 0 bật | CHƯA CHẠY |
| TLS-V3-TC02 | CRC-16 đọc ở `0x38C4..0x38C6` khớp CRC-16 tính trên Host | CHƯA CHẠY |
| TLS-V3-TC03 | Ghi vào `0x38C7..0x38DF` trả exception `0x02` | CHƯA CHẠY |
| TLS-V3-TC04 | Chunk sai CRC: Status = 1, ACK giữ nguyên, gửi lại khối thì qua | CHƯA CHẠY |
| TLS-V3-TC05 | Gửi lại khối vừa ACK (mất ACK): ACK lại, host chỉ nhận một lần | CHƯA CHẠY |
| TLS-V3-TC06 | Im lặng 30 s giữa chừng: lần truyền bị hủy, chứng chỉ cũ giữ nguyên | CHƯA CHẠY |
| TLS-V3-TC07 | `use_tls = 1` ở `0x3800` bị từ chối COMMIT khi host chưa đăng ký hàm TLS | CHƯA CHẠY |