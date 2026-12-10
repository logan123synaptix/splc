# TÀI LIỆU ĐẶC TẢ GIAO DIỆN TRUYỀN THÔNG (ICD)
## PHÂN HỆ MQTT IIOT SUBSCRIBE & INBOUND COMMAND CONTROL CHO FIRMWARE MCU
**Mã tài liệu:** `SPLC-SPEC-MQTT-002`  
**Phiên bản:** `3.0.0-draft`  
**Ngày ban hành:** `2026-12-10` (thay bản `2.0.0` ngày `2026-10-14`)  
**Đơn vị ban hành:** Ban Công Nghệ & Tự Động Hóa SynaptiX  
**Tiêu chuẩn liên quan:** IEC 61131-3, Modbus Application Protocol V1.1b3, OASIS MQTT V3.1.1/V5.0  

> **Trạng thái (10/12/2026): bản đồ thanh ghi V3 đã CHỐT, firmware CHƯA có code V3.** Firmware hiện hành (mesh_wf `429d711`) đặt khối Sub ở `0x2A00` (V2); đích V3 là `0x3400`. Bố cục bên trong khối Sub **không đổi** giữa V2 và V3. Bản `2.0.0` của tài liệu này mô tả một bố cục cũ hơn nhiều (2 khối × 64 reg tại `0x0D80`, topic 32 B, pin 10 reg) và không khớp với code; bản này viết lại theo `plc_mqtt_sub.h` **[ĐỌC]** (mesh_wf `429d711` và splc `38e81bc` giống nhau).
> Nhãn: **[ĐỌC]** lấy từ code; **[CHỜ XÁC NHẬN]** chờ team App; **[ĐỀ XUẤT]** firmware đề nghị; **[CHƯA XÁC MINH]**.

---

## 1. TỔNG QUAN HỆ THỐNG (SYSTEM OVERVIEW)

Phân hệ **MQTT Subscribe** đưa lệnh điều khiển từ xa (remote command / setpoint) từ SCADA, MES hoặc Cloud vào bảng tag của PLC:
1. Host đăng ký các topic mà thư viện yêu cầu (`splc_mqtt_sub_get()`), rồi chuyển từng bản tin nhận được cho thư viện qua `splc_mqtt_input()`. Thư viện **không có client mạng** **[ĐỌC]**.
2. Mỗi bản tin được bóc tách bằng bộ phân tích không cấp phát bộ nhớ động (chiều sâu tối đa 16) để lấy các giá trị theo khóa của từng pin.
3. Giá trị được ghi vào tag **tại ranh giới chu kỳ quét**: `plc_mqtt_sub_scan()` chạy sau `input_scan()` và **trước** quét rule, nên rule của chính chu kỳ đó đã thấy giá trị mới. Không chạy khi phiên chẩn đoán đang treo engine.
4. Fail-safe: mất tin quá thời gian quy định thì áp dụng hành động an toàn một lần.

```
   ┌─────────────────────────────────────────────────────────────────┐
   │                    SynaptiX IDE / Studio                        │
   │  - Logic Editor: Khối [MQTT SUB] Node (0x3400..0x37FF)          │
   └──────────────────────────────┬──────────────────────────────────┘
                                  │ Modbus FC03 / FC06 / FC16, COMMIT 0x38E0
                                  ▼
   ┌─────────────────────────────────────────────────────────────────┐
   │                  MCU STM32H523 Firmware (non-OS)                │
   │  8 khối Subscribe × 128 reg: nháp ──COMMIT──► đang chạy         │
   │  Host (port) ──splc_mqtt_input()──► hàng đợi của khối           │
   │  Mỗi chu kỳ: input_scan ► plc_mqtt_sub_scan ► rule ► output     │
   └─────────────────────────────────────────────────────────────────┘
```

---

## 2. PHÂN BỔ BỘ NHỚ MODBUS HOLDING REGISTERS (`0x3400..0x37FF`)

### 2.1. Địa chỉ và phân vùng
- **Dải địa chỉ:** `0x3400..0x37FF` = 1024 Holding Register = 2048 byte (V2: `0x2A00..0x2DFF`).
- **Số khối:** 8 (`i = 0..7`), **mỗi khối 128 thanh ghi**, bước `0x80`: `Address(i) = 0x3400 + 0x80 × i`.
- **Chỉ dùng offset `0..87` của mỗi khối** (88 reg); `+88..+127` (40 reg) dành riêng.
- **Ghi:** FC06/FC16 vào **bản nháp** (bản nháp của khối được chép từ khối đang chạy ở lần ghi đầu tiên nên ghi một phần vẫn giữ phần còn lại). **Đọc:** FC03 trả khối **đang chạy**.
- Yêu cầu vượt `0x37FF` là địa chỉ sai (exception `0x02`); `0x3800` là vùng Broker.
- Ràng buộc: Sub ≤ 8 khối, tính **riêng** với giới hạn Pub + HTTP ≤ 16 của Outbound.

| Khối i | Địa chỉ | Khối i | Địa chỉ |
|--:|---|--:|---|
| 0 | `0x3400` | 4 | `0x3600` |
| 1 | `0x3480` | 5 | `0x3680` |
| 2 | `0x3500` | 6 | `0x3700` |
| 3 | `0x3580` | 7 | `0x3780` |

### 2.2. Chi tiết một khối Subscribe (128 thanh ghi, dùng 88)

| Offset | Tên trường | Kiểu | Mô tả |
| :---: | :--- | :--- | :--- |
| `+0` | `CONTROL_FLAGS` | `uint16` | Bit 0: Enable. Bit 1..2: QoS (0, 1, 2). Bit 3: Queue (0 = chỉ giữ bản tin mới nhất, 1 = FIFO). Bit 4: bỏ qua bản tin retained. Bit 5..6: hành động Fail-Safe (0 = giữ nguyên, 1 = về 0, 2 = về giá trị mặc định) |
| `+1` | `RESERVED` | `uint16` | Phải bằng 0 |
| `+2..+3` | `FAILSAFE_TIMEOUT_MS` | `uint32` | High Word trước; 0 = tắt watchdog |
| `+4` | `PIN_COUNT` | `uint16` | 1..4 |
| `+5` | `VALID_TAG_INDEX` | `uint16` | Tag được đặt 1 trong một chu kỳ quét khi bản tin được áp dụng (`0xFFFF` = không dùng) |
| `+6` | `ERROR_TAG_INDEX` | `uint16` | Tương tự khi bản tin bị từ chối (`0xFFFF` = không dùng) |
| `+7` | `RESERVED` | `uint16` | Phải bằng 0 |
| `+8..+23` | `TOPIC` | `char[32]` | Topic filter, 16 reg, 2 ký tự/reg (ký tự đầu ở byte cao), đệm NUL. Cho phép wildcard `+` và `#` |
| `+24 + 16·p` | `PIN_p` (p = 0..3) | 16 reg | Xem 2.3: `+24..+39`, `+40..+55`, `+56..+71`, `+72..+87` |
| `+88..+127` | `RESERVED` | 40 reg | Phải bằng 0 |

**Thanh ghi dành riêng** (`+1`, `+7`, `+88..+127`) phải bằng 0: COMMIT từ chối khối có giá trị khác 0, **kể cả khối đang tắt** (thỏa thuận với team App, App ghi 0), mã lỗi 5 `RESERVED_NONZERO` **[ĐỌC]**.

### 2.3. Chân dữ liệu `PinBinding` (16 thanh ghi = 32 byte)

| Offset con | Tên trường | Kiểu | Mô tả |
| :---: | :--- | :--- | :--- |
| `+0` | `TARGET_TAG_INDEX` | `uint16` | Tag đích (`0xFFFF` = bỏ qua pin này). Chỉ tag đã tồn tại mới qua COMMIT |
| `+1` | `DATA_TYPE` | `uint16` | 1 = BOOL, 2 = INT32, 3 = REAL |
| `+2..+3` | `DEFAULT_VALUE` | `uint32` | High Word trước; với REAL là bit của float32. Giá trị an toàn của Fail-Safe |
| `+4..+15` | `KEY` | `char[24]` | Khóa bóc tách, 12 reg, 2 ký tự/reg (xem 3.2) |

Chân thứ p bắt đầu tại offset `24 + 16·p` của khối. Ví dụ `KEY` của pin 2 trong khối 1 bắt đầu tại `0x3480 + 24 + 32 + 4 = 0x34BC`.

Lưu ý ghi tag **[ĐỌC]**: tag **đích quyết định** cách lưu: tag mà bảng kiểu tag (`plc_tagtype`) đánh dấu REAL nhận bit float (giá trị nguyên được đổi sang float); tag khác nhận giá trị làm tròn về int32; pin BOOL ghi 0 hoặc 1. Khi build không có `SPLC_REAL_ENABLE`, tag không chứa được float nên giá trị REAL bị làm tròn. Loại tag đích **không bị hạn chế** (kể cả DO); hạn chế sau này chỉ cần sửa `target_kind_ok()` trong `plc_mqtt_sub.c`.

---

## 3. XỬ LÝ TRÊN FIRMWARE

### 3.1. Đăng ký topic và nhận bản tin (phía host)
1. Với mỗi khối `0..7`, host gọi `splc_mqtt_sub_get(block, topic, &qos)`; trả `false` nghĩa là khối tắt. **Host phải duyệt cả 8 khối.**
2. Host đăng ký lại khi `splc_mqtt_sub_generation()` khác giá trị đã thấy ở lần đăng ký trước, và sau mỗi lần (re)connect.
3. Mỗi bản tin nhận được, host gọi `splc_mqtt_input(topic, payload, len, retained)` từ **cùng task** chạy `plc_engine_poll()` (host có callback mạng ở task khác thì tự xếp hàng rồi gọi từ vòng bơm của mình). Trả `true` khi ít nhất một khối đang bật có filter khớp topic.
4. Thư viện chép payload, tối đa **480 byte** mỗi khối (`PLC_MQTT_SUB_PAYLOAD_MAX`); bản tin dài hơn bị bỏ và được đếm.

### 3.2. Khóa của pin (`KEY`)
| Khóa | Ý nghĩa |
|---|---|
| rỗng hoặc `raw` | toàn bộ payload là giá trị (`"50"`, `"12.5"`, `"true"`, `"ON"`) |
| `a.b.c` | đường dẫn JSON: thành viên theo tên (không phân biệt hoa thường, bỏ qua `_` và `-`), phần tử mảng theo `x[0]` hoặc `[0]`; bản tin phải bắt đầu bằng `{` hoặc `[` |
| `pos[i]` | giá trị thứ i của danh sách văn bản thuần `5,1` (phân cách `,` `;` tab), hoặc phần tử i của mảng JSON ở gốc |

Giá trị hợp lệ là số, `true/false/on/off`, hoặc chuỗi chứa một trong các dạng đó.

**Áp dụng nguyên tử:** bản tin chỉ được áp dụng khi **mọi** pin có tag đích đều tìm thấy giá trị hợp lệ; nếu không thì không ghi gì và bản tin tính là bị từ chối.

### 3.3. Hàng đợi
- Bit 3 = 0: mỗi khối chỉ giữ bản tin **mới nhất**.
- Bit 3 = 1: xếp hàng tối đa `SPLC_MQTT_SUB_FIFO_DEPTH` bản tin mỗi khối (giá trị chưa được đọc ở bản này **[CHƯA XÁC MINH]**), áp dụng **một bản tin mỗi chu kỳ quét**; bản tin đến khi hàng đầy thì bị bỏ và được đếm. Nếu độ sâu bằng 1 thì FIFO hoạt động như "chỉ giữ mới nhất" (ghi log lúc COMMIT).

### 3.4. Fail-Safe
Khi không có bản tin hợp lệ trong `FAILSAFE_TIMEOUT_MS` (tính từ lúc khối bắt đầu hoạt động, sau đó từ bản tin cuối được áp dụng), hành động ở bit 5..6 được áp dụng **một lần** cho mọi tag đích của khối: giữ nguyên / về 0 / về `DEFAULT_VALUE`. Hành động được nạp lại sau bản tin được áp dụng kế tiếp, nên rule có thể ghi các tag đó ở giữa.

### 3.5. Bộ đếm thống kê
`splc_mqtt_sub_get_stats()` trả `received` (bản tin khớp một khối, đếm theo khối), `applied`, `rejected` (không phân tích được hoặc thiếu giá trị hợp lệ), `dropped` (quá dài, retained bị bỏ qua, hàng đầy), `failsafes`.

### 3.6. COMMIT
COMMIT của MQTT (`0xA5A5` tại `0x38E0`, cùng lúc với Outbound, Broker, Will) gọi lần lượt `plc_mqtt_sub_validate_draft()` (kiểm cả 8 khối, trả `true` kể cả khi không ghi gì), rồi `plc_mqtt_sub_commit_draft()`. Một khối lỗi thì KHÔNG áp dụng gì và mọi bản nháp bị bỏ. COMMIT của rule (`0xA000`) không còn đụng tới Sub. Một lần Deploy không ghi khối nào thì khối đó giữ nguyên. `ACTIVE_SUB_COUNT` tại `0x38E4` = số khối đang bật.

Mã lỗi COMMIT liên quan (`0x38E2`): 1 `TOPIC_EMPTY` (khối bật mà không có topic), 5 `RESERVED_NONZERO`, 6 `INVALID_FIELD` (trường khác ngoài miền giá trị).

---

## 4. LƯU TRỮ FLASH

8 khối được lưu thành **một ảnh 1408 byte** (`8 × 88 reg × 2 B`, big-endian, khối 0 trước; 40 reg dành riêng không lưu) trong bản ghi **Rule** **[ĐỌC `plc_mqtt_sub.h`]**. Layout v2.2 **giữ Sub ở Rule** vì pin gắn trực tiếp vào tag nên gần với rule hơn **[CHỐT 10/12/2026]**; xem `SPLC_Flash_Layout_New.md` mục 3.1. Khi nạp lại ảnh từ Flash, mỗi khối được dựng lại với 40 reg dành riêng bằng 0 và kiểm bằng cùng luật COMMIT; một khối lỗi thì không áp dụng gì và trả `false`.

`CLEAR_RULES` / `FACTORY_RESET`: mọi khối bị tắt, bản nháp và hàng đợi bị bỏ.

---

## 5. KIỂM THỬ

Bản `2.0.0` không có bảng kiểm thử cho phân hệ này. Với bản đồ V3 chưa có code nên **chưa có kết quả nào**. Danh sách cần chạy sau khi có code:

| Mã | Nội dung | Trạng thái |
|---|---|---|
| SUB-V3-TC01 | Ghi và đọc lại 8 khối tại `0x3400 + 0x80·i` | CHƯA CHẠY |
| SUB-V3-TC02 | FC16 vượt `0x37FF` trả exception `0x02` | CHƯA CHẠY |
| SUB-V3-TC03 | Thanh ghi dành riêng khác 0 (kể cả khối tắt): COMMIT lỗi `5`, không áp dụng gì | CHƯA CHẠY |
| SUB-V3-TC04 | Áp dụng nguyên tử: một pin thiếu khóa thì không ghi tag nào, bản tin tính là rejected | CHƯA CHẠY |
| SUB-V3-TC05 | Fail-Safe: giữ nguyên / về 0 / về mặc định, chỉ áp dụng một lần, nạp lại sau bản tin | CHƯA CHẠY |
| SUB-V3-TC06 | FIFO: mỗi chu kỳ áp dụng một bản tin; hàng đầy thì bỏ và đếm | CHƯA CHẠY |
| SUB-V3-TC07 | Ghi vào `0x2A00..0x2DFF` KHÔNG còn chạm Sub (đã là Outbound slot 8..11) | CHƯA CHẠY |
| SUB-V3-TC08 | Ảnh Flash 1408 B nạp lại đúng sau khởi động lại | CHƯA CHẠY |