# TÀI LIỆU ĐẶC TẢ GIAO DIỆN TRUYỀN THÔNG (ICD)
## PHÂN HỆ MQTT LAST WILL & TESTAMENT (LWT) CHO FIRMWARE MCU
**Mã tài liệu:** `SPLC-SPEC-MQTT-004`  
**Phiên bản:** `3.0.0-draft`  
**Ngày ban hành:** `2026-12-10` (thay bản `2.0.0` ngày `2026-11-12`)  
**Đơn vị ban hành:** Ban Công Nghệ & Tự Động Hóa SynaptiX  
**Tiêu chuẩn liên quan:** IEC 61131-3, Modbus Application Protocol V1.1b3, OASIS MQTT V3.1.1/V5.0 RFC  

> **Trạng thái (10/12/2026): bản đồ thanh ghi V3 đã CHỐT, firmware CHƯA có code V3.** Firmware hiện hành (mesh_wf `429d711`) đặt Last Will ở `0x2E60..0x2E7F` (V2); đích V3 là `0x3860..0x387F`. **Bố cục 32 thanh ghi không đổi.** Bản `2.0.0` ghi `0x0E60` và commit bằng `0xA000`; cả hai đã lỗi thời. Hiện nay LWT được chốt bằng **MQTT Global Commit** (V3: `0x38E0`), cùng lúc với Outbound, Subscribe và Broker **[ĐỌC `plc_mqtt.h`]**.
> Nhãn: **[ĐỌC]** lấy từ code (`plc_mqtt.h`, `splc_mqtt_wire.h`); **[CHỜ XÁC NHẬN]**; **[ĐỀ XUẤT]**; **[CHƯA XÁC MINH]**.

---

## 1. TỔNG QUAN PHÂN HỆ (SYSTEM OVERVIEW)

### 1.1. Mục đích & Vai trò Công nghiệp của LWT
Trong các hệ thống tự động hóa công nghiệp và giám sát trạm biên (IIoT Edge Gateway), việc phát hiện kịp thời trạm mất nguồn 24V DC đột ngột, cháy nguồn xung, hoặc đứt cáp quang/mất sóng viễn thông là yêu cầu an toàn bắt buộc. Khi sự cố xảy ra đột ngột, thiết bị không kịp gửi gói `DISCONNECT` hợp lệ lên máy chủ.

**MQTT Last Will & Testament (LWT)** cho phép thiết bị đăng ký trước một thông điệp di chúc ngay trong gói bắt tay `CONNECT`:
- Nếu thiết bị mất kết nối bất thường (quá `1.5x Keep-Alive` mà không có `PINGREQ`), Broker **tự động thay mặt thiết bị** phát bản tin LWT lên topic giám sát.
- SCADA / Cloud kích hoạt cảnh báo trạm Offline ngay mà không cần chờ timeout quét định kỳ.

```mermaid
sequenceDiagram
    autonumber
    participant App as SynaptiX IDE (App)
    participant MCU as MCU Firmware (STM32H523)
    participant WiFi as Module Wi-Fi (host)
    participant Broker as MQTT Broker / Cloud SCADA

    Note over App,MCU: GIAI ĐOẠN 1: NẠP CẤU HÌNH NHÁP (STAGING)
    App->>MCU: FC16 Ghi 32 thanh ghi tại 0x3860 (LWT Config)
    MCU-->>App: FC16 ACK (lưu vào bản nháp RAM)
    App->>MCU: FC16 Ghi Outbound / Sub / Broker nếu có thay đổi
    App->>MCU: FC06 Ghi Magic 0xA5A5 vào 0x38E0 (MQTT Global Commit)
    Note over MCU: Kiểm tra toàn bộ bản nháp rồi lưu Flash (Config)

    Note over MCU,Broker: GIAI ĐOẠN 2: THIẾT LẬP KẾT NỐI VỚI LWT
    MCU->>WiFi: Host dựng lại kết nối với Will Topic & Payload
    WiFi->>Broker: MQTT CONNECT (Will Flag=1, Will Topic, Will Payload, QoS, Retain)
    Broker-->>WiFi: MQTT CONNACK (Connection Accepted)

    Note over MCU,Broker: GIAI ĐOẠN 3: SỰ CỐ MẤT NGUỒN ĐỘT NGỘT
    MCU-xWiFi: Cúp nguồn 24V DC đột ngột (không kịp gửi DISCONNECT)
    Note over Broker: Broker phát hiện quá hạn 1.5x Keep-Alive
    Broker->>Broker: Tự động Publish bản tin LWT tới Subscribers
```

---

## 2. PHÂN BỔ BỘ NHỚ MODBUS HOLDING REGISTERS

Vùng cấu hình LWT được ánh xạ cố định:
- **Địa chỉ cơ sở (Base Address):** `0x3860` (V2: `0x2E60`).
- **Số lượng thanh ghi:** `32` Holding Registers (`0x3860..0x387F`) = `64` Bytes.
- **Mã hàm Modbus hỗ trợ:** `FC03`, `FC06`, `FC16`. FC03 trả cấu hình **đang chạy**; ghi đi vào **bản nháp** riêng của Will (có bit nháp riêng), chỉ thành cấu hình đang chạy ở COMMIT. Một COMMIT mà App không ghi Will thì giữ nguyên Will đang chạy.
- **Thứ tự byte:** Big-Endian (byte cao trước), chuỗi 2 ký tự/thanh ghi, ký tự đầu ở byte cao.
- Ghi vượt `0x387F` là địa chỉ sai (exception `0x02`), không đổi gì.

### 2.1. Bảng Bố Cục Chi Tiết (Register Layout)

| Địa chỉ Modbus | Tên trường | Kiểu | Kích thước | Truy cập | Mô tả chi tiết & Quy ước kỹ thuật |
| :--- | :--- | :---: | :---: | :---: | :--- |
| **`0x3860`** (`+0`) | `WILL_CONTROL` | `UINT16` | 1 reg (2B) | R/W | **Thanh ghi điều khiển LWT:**<br>• **Bit 0 (`0x0001`):** `WILL_ENABLED` (`1` = bật, `0` = tắt).<br>• **Bit 1 (`0x0002`):** `WILL_RETAIN` (`1` = Retain, `0` = không).<br>• **Bit 2..3 (`0x000C`):** `WILL_QOS`:<br>&nbsp;&nbsp;- `00b` (`0`): QoS 0 (At most once)<br>&nbsp;&nbsp;- `01b` (`1`): QoS 1 (At least once, khuyến nghị)<br>&nbsp;&nbsp;- `10b` (`2`): QoS 2 (Exactly once)<br>• **Bit 4..15:** các bit khác được lưu đúng như App ghi (App ghi `0`). |
| **`0x3861..0x3870`** (`+1..+16`) | `WILL_TOPIC` | `char[32]` | 16 regs (32B) | R/W | **Topic LWT:** ASCII packed, tối đa 32 ký tự, kết thúc bằng `0x00` hoặc đệm `0x00`. |
| **`0x3871..0x387F`** (`+17..+31`) | `WILL_PAYLOAD` | `char[30]` | 15 regs (30B) | R/W | **Payload LWT:** ASCII packed, tối đa 30 ký tự, kết thúc bằng `0x00` hoặc đệm `0x00`. |

Bố cục này được suy từ codec của App (`MqttWillConfigCodec`), không có ICD riêng trước bản này **[ĐỌC nhận xét trong `plc_mqtt.h`]**. Nếu ICD khác với App thực tế thì chỉ `plc_mqtt.c` phải sửa theo.

---

## 3. KHAI BÁO C CHUẨN CHO FIRMWARE MCU

Hằng số trong `plc_mqtt.h` **[ĐỌC]** (firmware đọc từng thanh ghi, không chồng struct lên dây):

```c
#define PLC_MQTT_WILL_BASE               ((unsigned)SPLC_MODBUS_REG_MQTT_WILL_BASE)  /* V2: 0x2E60, V3: 0x3860 */
#define PLC_MQTT_WILL_REGS               32U
#define PLC_MQTT_WILL_CTRL_ENABLED_BIT   0x0001U
#define PLC_MQTT_WILL_CTRL_RETAIN_BIT    0x0002U
#define PLC_MQTT_WILL_CTRL_QOS_MASK      0x000CU
#define PLC_MQTT_WILL_CTRL_QOS_SHIFT     2U
#define PLC_MQTT_WILL_TOPIC_MAX_CHARS    32U  /* +1..+16  */
#define PLC_MQTT_WILL_PAYLOAD_MAX_CHARS  30U  /* +17..+31 */
```

Phía host nhận bản sao cấu hình đang chạy qua `splc_mqtt_get_broker()`: `will_enabled` (chỉ `true` khi Enabled = 1 **và** topic không rỗng), `will_retain`, `will_qos` (0..2), `will_topic`, `will_payload`. Các trường này được điền dù App có cấu hình broker hay không: host áp Will cho broker nào nó kết nối. Khi `will_enabled = false`, các trường `will_*` vẫn mang nội dung App đã lưu.

---

## 4. CHU TRÌNH NẠP DEPLOY & ATOMIC COMMIT

```
[ App: ghi nháp 0x3860 ] ──> [ MCU: giữ trong bản nháp RAM ]
                                         │
[ App: ghi Magic 0xA5A5 tại 0x38E0 ] ──> [ MCU: kiểm tra, áp dụng, lưu Flash ]
```

1. **Pha 1 - ghi bản nháp:** App ghi 32 thanh ghi vào `0x3860`. Firmware giữ trong bản nháp Will; chưa đổi cấu hình đang chạy, chưa đổi phiên kết nối MQTT.
2. **Pha 2 - COMMIT MQTT (`0x38E0`):**
   - Firmware kiểm **Publish/Outbound + Broker + Will**, rồi Subscribe (xem mục 7). Một phần lỗi thì KHÔNG áp dụng gì, mọi bản nháp bị bỏ, `COMMIT_STATUS = 3`, mã lỗi ở `0x38E2`.
   - Thành công thì bản nháp thành cấu hình đang chạy rồi lưu Flash. Lưu Flash lỗi thì cấu hình vẫn chạy, status vẫn SUCCESS, mã lỗi `7` (`FLASH`).
   - **Nội dung Will đổi thì `generation` tăng** (kể cả khi App không cấu hình broker); host dựng lại kết nối để mang Will mới.
3. **COMMIT của rule (`0xA000`) không còn đụng tới LWT.** Việc nạp bảng rule (`0x9010`..) là một chuỗi riêng.

**Lưu Flash [ĐỌC `SPLC_Flash_Layout_New.md`]:** Will là section của bản ghi **Config** (cờ `0x10`, 64 B), chỉ ghi khi Will không phải toàn số 0 (`plc_mqtt_will_is_default()`). Khi khởi động, ảnh Will được kiểm bằng cùng luật COMMIT (`plc_mqtt_will_import()`); ảnh lỗi thì Will về mặc định (tắt). Config chỉ được áp dụng khi `deploy_id` khớp bản ghi Rule.

---

## 5. CƠ CHẾ VÔ HIỆU HÓA / TẮT LWT

Khi người dùng bỏ chọn LWT trên IDE (`Enabled = false`):
1. **Trách nhiệm của App:** ghi FC16 xuống `0x3860` với `will_control = 0x0000` và toàn bộ 31 thanh ghi Topic/Payload về `0x0000`.
2. **Phía firmware:** `Enabled = 0` thì COMMIT **không kiểm nội dung** và giữ đúng như App ghi. Trạng thái LWT là DISABLED; host đặt Will Flag = 0 khi dựng lại kết nối. Cấu hình toàn 0 được coi là mặc định và không chiếm Flash.

---

## 6. QUY TẮC CHUỖI & PHÒNG VỆ LỆNH AT (WI-FI AT COMMAND DEFENSE)

*(Mục này giữ nội dung của bản `2.0.0`; chưa kiểm lại với port Wi-Fi hiện tại **[CHƯA XÁC MINH]**.)*

### 6.1. Hạn Chế Của Module Wi-Fi Qua Lệnh AT
Module Wi-Fi nhận cấu hình MQTT từ MCU qua UART bằng tập lệnh AT (ví dụ `AT+MQTTCFG="..."`). Trong cú pháp AT:
- Dấu ngoặc kép `"` là ký tự phân cách chuỗi tham số.
- Dấu gạch chéo ngược `\` gây lỗi thoát chuỗi không đồng nhất giữa các phiên bản firmware Wi-Fi.

### 6.2. Phân Công Trách Nhiệm Giữa App & Firmware

```
[ Operator Nhập Trên App ] 
         │ (Chặn ký tự " và \, tự động gán Topic/Payload chuẩn)
         ▼
[ App Resolve Token {device} -> Chuỗi Literal ]
         │ (Ghi Modbus FC16 xuống 0x3860)
         ▼
[ MCU Đọc Chuỗi Thô Literal ] ──> [ Ghép Lệnh AT Module Wi-Fi An Toàn ]
```

1. **Bộ lọc phía App (Input Sanitization):**
   - **Chặn ký tự nguy hiểm:** ô `WillTopic` và `WillPayload` chặn dấu `"`, dấu `\` và ký tự điều khiển (`ASCII < 0x20` hoặc `> 0x7E`).
   - **Giá trị mặc định:** payload mặc định là văn bản thuần **`"offline"`** (hoặc `"0"`), không dùng mẫu JSON chứa dấu nháy kép.
   - **Phân giải token:** nếu dùng macro `{device}`, App thay bằng `CLIENT_ID` thực tế (`0x3824`) trước khi đóng gói gửi xuống `0x3860`.
2. **Trách nhiệm của Firmware:** coi `will_topic` và `will_payload` là **chuỗi thô cuối cùng**; không parse hay thay token, chỉ đọc chuỗi kết thúc bằng `\0` và đưa cho host.

---

## 7. XỬ LÝ LỖI & THẨM ĐỊNH TÍNH HỢP LỆ (VALIDATION & ERROR HANDLING)

Quy tắc COMMIT của firmware **[ĐỌC `plc_mqtt.h`]**:
- `Enabled = 1`: topic **không rỗng**, chỉ gồm ký tự in được (`0x20..0x7E`) và **không chứa wildcard `+` hay `#`**; payload gồm ký tự in được (**được phép rỗng**); QoS `<= 2`.
- `Enabled = 0`: không kiểm gì, giữ nguyên như đã ghi.

Bản `2.0.0` ghi firmware "tự cắt chuỗi" và "ép QoS về 1"; code hiện tại **từ chối** COMMIT thay vì sửa dữ liệu. Bản này theo code.

| Tình huống lỗi | Xử lý phía App | Xử lý phía Firmware | Phản hồi |
| :--- | :--- | :--- | :---: |
| **`Enabled = 1` nhưng Topic rỗng** | Khóa nút Deploy, viền đỏ ô nhập, tooltip cảnh báo. | Từ chối COMMIT MQTT, giữ nguyên cấu hình cũ, bỏ mọi bản nháp. | `COMMIT_STATUS = 3`, `ERROR_CODE = 2` (`BROKER_INVALID`: Broker hoặc Last Will bị từ chối) tại `0x38E1`/`0x38E2` |
| **Topic có `+`, `#` hoặc ký tự ngoài `0x20..0x7E`** | Chặn ở ô nhập. | Từ chối như trên. | như trên |
| **Độ dài Topic > 32 / Payload > 30 ký tự** | Giới hạn `MaxLength` = 32 / 30. | Trường cố định 32 / 30 ký tự nên không thể dài hơn; không có byte NUL thì chuỗi dùng hết trường. | - |
| **QoS = 3** (bit 2..3 = `11b`) | ComboBox chỉ cho 0, 1, 2. | Từ chối như trên khi `Enabled = 1`. | như trên |

---

## 8. MA TRẬN KIỂM THỬ & TIÊU CHUẨN NGHIỆM THU FIRMWARE

Bản đồ V3 chưa có code nên mọi mục dưới đây là **CHƯA CHẠY**. Mỗi bản dựng firmware hỗ trợ MQTT phải qua checklist này trước khi xuất xưởng:

- [ ] **LWT-TC01 (Nạp & đọc lại):** ghi 32 thanh ghi vào `0x3860` bằng FC16, COMMIT, đọc lại bằng FC03 khớp 100%. *(CHƯA CHẠY)*
- [ ] **LWT-TC02 (Từ chối topic rỗng):** `will_control = 0x0001` với topic toàn `0x00`, ghi `0xA5A5` vào `0x38E0` thì `0x38E1 = 3` (ERROR), `0x38E2 = 2`; đọc lại `0x3860` vẫn là Will cũ đang chạy. *(CHƯA CHẠY)*
- [ ] **LWT-TC03 (Vô hiệu hóa an toàn):** `will_control = 0x0000`, COMMIT, host kết nối lại không còn Will Flag. *(CHƯA CHẠY)*
- [ ] **LWT-TC04 (Lưu Flash):** nạp LWT, COMMIT, tắt nguồn, bật lại, đọc `0x3860` giữ nguyên. *(CHƯA CHẠY)*
- [ ] **LWT-TC05 (Ký tự an toàn lệnh AT):** payload `"offline"`, lệnh AT thực thi không treo UART. *(CHƯA CHẠY)*
- [ ] **LWT-TC06 (Cúp nguồn thực tế):** kết nối Broker, rút nguồn 24V DC, sau `1.5×` Keep-Alive Broker publish LWT. *(CHƯA CHẠY)*
- [ ] **LWT-TC07 (Wildcard):** topic chứa `+` hoặc `#` với `Enabled = 1` bị từ chối COMMIT. *(CHƯA CHẠY)*
- [ ] **LWT-TC08 (Generation):** đổi nội dung Will thì `generation` tăng và host dựng lại kết nối. *(CHƯA CHẠY)*