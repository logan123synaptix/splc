# TÀI LIỆU ĐẶC TẢ GIAO DIỆN TRUYỀN THÔNG (ICD)
## PHÂN HỆ MQTT IIOT GATEWAY & TELEMETRY CHO FIRMWARE MCU
**Mã tài liệu:** `SPLC-SPEC-MQTT-001`  
**Phiên bản:** `3.0.0-draft`  
**Ngày ban hành:** `2026-12-10` (thay bản `2.0.0` ngày `2026-10-10`)  
**Đơn vị ban hành:** Ban Công Nghệ & Tự Động Hóa SynaptiX  
**Tiêu chuẩn liên quan:** IEC 61131-3, Modbus Application Protocol V1.1b3, OASIS MQTT V3.1.1/V5.0  

> **Trạng thái (10/12/2026): bản đồ thanh ghi V3 đã CHỐT (phương án A), firmware CHƯA có code V3.** Firmware hiện hành (mesh_wf `429d711`, splc `38e81bc`) vẫn chạy bản đồ V2 (8 slot Publish, Sub `0x2A00`, Broker `0x2E00`, Commit `0x2EE0`). Tài liệu này mô tả đích đến. Phần nào mô tả hành vi đã có trong code được gắn **[ĐỌC]**; phần chờ team App xác nhận gắn **[CHỜ XÁC NHẬN]** và nằm trong `SPLC_REGISTER_SYSTEM_FIRMWARE.md` mục 3; phần firmware đề nghị gắn **[ĐỀ XUẤT]**.
> Tài liệu đi kèm: `SPLC_REGISTER_SYSTEM_FIRMWARE.md` (bản đồ toàn thiết bị, các câu hỏi chờ xác nhận), `SPLC_Flash_Layout_New.md` mục 3.1 (lưu Flash), `SPLC_SPEC_MQTT_002/003/004`.

---

## 1. TỔNG QUAN HỆ THỐNG (SYSTEM OVERVIEW)

Tài liệu này đặc tả giao diện nạp cấu hình nhị phân qua giao thức **Modbus (RS-485 / USB CDC / Modbus TCP, có thể đi qua secure link FC `0x64`)** giữa phần mềm kỹ thuật **SynaptiX IDE (SimplePLC Studio)** và vi điều khiển mục tiêu. Thư viện SimplePLC chỉ giữ **cấu hình và logic**; việc kết nối mạng và gửi gói MQTT do host (port của board) đảm nhiệm qua callback `splc_mqtt_register()` **[ĐỌC `plc_mqtt.h`]**.

Phân hệ MQTT chia làm các tầng liền mạch (`0x2000..0x38E5`):

| # | Tầng | Dải địa chỉ (V3) | Kích thước | V2 (cũ, không còn dùng) |
|---|---|---|---|---|
| 1 | **Outbound** (Publish hoặc HTTP), 16 slot × 320 reg | `0x2000..0x33FF` | 5120 reg | `0x2000..0x29FF` (8 slot) |
| 2 | **Inbound Subscribe**, 8 khối × 128 reg | `0x3400..0x37FF` | 1024 reg | `0x2A00..0x2DFF` |
| 3 | **Broker** (Host, Port, TLS, Client ID, User, Password, Keep-Alive) | `0x3800..0x385F` | 96 reg | `0x2E00..0x2E5F` |
| 4 | **Last Will & Testament** | `0x3860..0x387F` | 32 reg | `0x2E60..0x2E7F` |
| 5 | **Chứng chỉ TLS** (staging + điều khiển) | `0x3880..0x38C6` | 71 reg | `0x2E80..0x2EC6` |
| - | không ánh xạ (FC03/FC16 trả exception `0x02`) | `0x38C7..0x38DF` | 25 reg | `0x2EC7..0x2EDF` |
| 6 | **Chốt toàn cục** (Commit & Status) | `0x38E0..0x38E5` | 6 reg | `0x2EE0..0x2EE5` |

Công thức slot Outbound: `base(k) = 0x2000 + k × 0x0140`, k = 0..15. Các cửa sổ phía sau dịch `+0x0A00` so với V2; offset bên trong từng khối **không đổi**. Ràng buộc: số slot Pub + HTTP ≤ 16; số khối Sub ≤ 8 (tính riêng).

```
   ┌─────────────────────────────────────────────────────────────────┐
   │                    SynaptiX IDE / Studio                        │
   │  - Menu Thiết bị: Broker (0x3800), LWT (0x3860), TLS (0x3880)   │
   │  - Logic Editor: Outbound Pub / HTTP, 16 slot (0x2000..0x33FF)  │
   │  - Logic Editor: Subscribe Node (0x3400..0x37FF)                │
   │  - Global Commit: chốt cấu hình truyền thông (0x38E0)           │
   └──────────────────────────────┬──────────────────────────────────┘
                                  │ Modbus FC03 / FC06 / FC16
                                  ▼
   ┌─────────────────────────────────────────────────────────────────┐
   │                  MCU STM32H523 Firmware (non-OS)                │
   │  Bản nháp (draft) ──COMMIT 0xA5A5──► cấu hình đang chạy ──► Flash│
   │  plc_mqtt_scan() quyết định KHI NÀO publish và render payload;  │
   │  callback của host gửi gói qua Wi-Fi (ST67)                     │
   └──────────────────────────────┬──────────────────────────────────┘
                                  │ TCP / TLS (Port 1883 / 8883)
                                  ▼
                     [ MQTT Broker / Cloud SCADA ]
```

### 1.1. Cổng phiên bản bản đồ (V2 và V3 dùng chung địa chỉ cho nội dung khác nhau)

Firmware V2 và V3 trùng các địa chỉ `0x2A00..0x2DFF` nhưng nội dung khác (V2: Sub; V3: Outbound slot 8..11). Firmware không phân biệt được App đang nói bản đồ nào. Sự cố 10/12/2026: App nói V3 với firmware V2, FC06 ghi `0` vào `0x2F00` (đầu slot 12) bị từ chối exception `0x02`, và các lệnh ghi vào `0x2A00`, `0x2B40`, `0x2C80`, `0x2DC0` (slot 8..11 của V3) rơi vào cửa sổ Sub của V2 mà không bị từ chối **[ĐO từ log]**.

**[ĐỀ XUẤT] [CHỜ XÁC NHẬN]**: cờ năng lực `SPLC_CAP_COMM_MAP_V3 = 0x00020000` (bit 17 của `HARDWARE_CAPABILITIES`, `0x0A08..0x0A09`). Firmware V3 khai cờ này; App đọc `0x0A08` trước khi ghi cấu hình truyền thông và chỉ dùng bản đồ V3 khi cờ bật.

---

## 2. PHÂN BỔ BỘ NHỚ MODBUS HOLDING REGISTERS

Quy ước chung **[ĐỌC `plc_mqtt.h`]**: mọi thanh ghi lưu đúng từ 16 bit host gửi; giá trị 32 bit gửi High Word trước; chuỗi ASCII 2 ký tự/thanh ghi, ký tự đầu ở byte cao. Ghi (FC06/FC16) đi vào **bản nháp**, không đụng cấu hình đang chạy; FC03 trả cấu hình **đang chạy**. Lỗi nội dung chỉ bị bắt ở COMMIT, không bị bắt lúc ghi: ghi nằm trong bản đồ luôn được ACK.

### 2.1. Phân vùng Outbound Slot (`0x2000..0x33FF`)
- **Địa chỉ cơ sở:** `0x2000`; **số slot tối đa:** 16 (`k = 0..15`); **dung lượng mỗi slot:** 320 thanh ghi = 640 byte.
- **Địa chỉ slot:** `Address = 0x2000 + k × 320` (`0x140`).

| k | Địa chỉ | k | Địa chỉ | k | Địa chỉ | k | Địa chỉ |
|--:|---|--:|---|--:|---|--:|---|
| 0 | `0x2000` | 4 | `0x2500` | 8 | `0x2A00` | 12 | `0x2F00` |
| 1 | `0x2140` | 5 | `0x2640` | 9 | `0x2B40` | 13 | `0x3040` |
| 2 | `0x2280` | 6 | `0x2780` | 10 | `0x2C80` | 14 | `0x3180` |
| 3 | `0x23C0` | 7 | `0x28C0` | 11 | `0x2DC0` | 15 | `0x32C0` |

Một yêu cầu FC03/FC16 chạy vượt `0x33FF` là địa chỉ sai (exception `0x02`); `0x3400` là vùng Sub.

Mỗi slot gồm **phần cấu hình `+0..+63` (64 reg = 128 B)** và **phần payload `+64..+319` (256 reg = 512 B)**. Cách lưu: `+0..+63` ở Config (section Outbound), `+64..+319` ở sector Payload; xem `SPLC_Flash_Layout_New.md` mục 3.1. App không thấy ranh giới này.

#### 2.1.1. Thanh ghi điều khiển `+0` (`CONTROL_FLAGS`)

| Bit | Mask | Trường | Giá trị | Nguồn |
|---|---|---|---|---|
| 0 | `0x0001` | Enable | 0 = tắt, 1 = bật | [ĐỌC `splc_mqtt_wire.h`] |
| 1..2 | `0x0006` | Publish Mode | 0 = Event/On-Change, 1 = COV, 2 = Periodic | [ĐỌC] |
| 3..4 | `0x0018` | QoS | 0, 1, 2 | [ĐỌC] |
| 5 | `0x0020` | Retain | 0 = không, 1 = có | [ĐỌC] |
| 6..7 | `0x00C0` | Payload Mode | 0 = Compact JSON, 1 = Raw, 2 = Custom Template | [ĐỌC] |
| 8..10 | `0x0700` | **BlockKind** | 0 = `MQTT_PUB`, 1 = `HTTP_CLIENT`, 2..7 dành riêng | [CHỜ XÁC NHẬN] (`SPLC_REGISTER_SYSTEM_FIRMWARE.md` mục 3.1) |
| 11..15 | `0xF800` | dành riêng | ghi 0 | [ĐỀ XUẤT] |

Với `BlockKind = 1` (HTTP) bố cục `+1..+63` khác hẳn; xem `SPLC_REGISTER_SYSTEM_FIRMWARE.md` mục 3.2 và 3.3. Tài liệu này chỉ mô tả `BlockKind = 0` (Publish). Firmware V2 **[CHƯA XÁC MINH]** có từ chối bit 8..10 khác 0 hay không; nếu không thì coi slot HTTP là Publish.

#### 2.1.2. Slot Publish (`BlockKind = 0`) - khớp `splc_mqtt_wire.h` **[ĐỌC]**

1. **Phần cấu hình (64 reg = 128 B):**
   - `+0` (`uint16`): `CONTROL_FLAGS` (bảng trên).
   - `+1` (`uint16`): `EN_TAG_INDEX`: tag cho phép kích hoạt (`0xFFFF` = luôn bật).
   - `+2..+3` (`uint32`, High Word trước): `INTERVAL_MS`: chu kỳ publish định kỳ (ms).
   - `+4..+5` (`float32`, IEEE 754, High Word trước): `DEADBAND`: ngưỡng COV.
   - `+6` (`uint16`): `TAG_COUNT`: số tag liên kết (1..8).
   - `+7..+14` (`8 × uint16`): `BOUND_TAGS[8]` (`0xFFFF` nếu không dùng).
   - `+15` (`uint16`): `DONE_TAG_INDEX`: tag được đặt 1 trong đúng một chu kỳ quét sau publish thành công (`0xFFFF` = không dùng).
   - `+16` (`uint16`): `ERR_TAG_INDEX`: tương tự khi publish lỗi (`0xFFFF` = không dùng).
   - `+17` (`uint16`): `TAG_DECIMALS`: số chữ số thập phân của tag thứ k, 2 bit mỗi tag, tag đầu ở bit thấp nhất. App hiện ghi 0 **[ĐỌC `splc_mqtt_wire.h`]**. (RFC `SPLC-RFC-COMM-V3` của team App ghi `+17` là "trống"; cần sửa RFC.)
   - `+18..+31` (`14 × uint16`): dành riêng, phải bằng 0.
   - `+32..+63` (`32 × uint16` = `char[64]`): `TOPIC`, tối đa 64 ký tự; không có NUL khi đủ 64.
2. **Phần payload (256 reg = 512 B):**
   - `+64..+319` (`char[512]`): `PAYLOAD_TEMPLATE`, ASCII đệm `0x00`; không có NUL khi đủ 512 ký tự.

### 2.2. Phân vùng Cấu hình MQTT Broker (`0x3800..0x385F`)
- **Địa chỉ cơ sở:** `0x3800` (Holding Register), 96 thanh ghi = 192 byte.
- **Ghi:** FC06/FC16 vào `0x3800..0x3853` (84 reg). Ghi trùm lên vùng trạng thái `0x3854..0x385F` được chấp nhận và các thanh ghi đó bị bỏ qua **[ĐỌC `plc_mqtt.h`]**.
- **Đọc:** FC03; thanh ghi mật khẩu (`+68..+83`) luôn đọc ra 0 dù Flash lưu mật khẩu dạng rõ **[ĐỌC]**.

| Offset | Địa chỉ | Trường | Kiểu | Mô tả |
| :--- | :--- | :--- | :--- | :--- |
| `+0` | `0x3800` | `BROKER_CONTROL` | `uint16` | Bit 0: Enable; bit 1: TLS (0 = 1883, 1 = 8883); bit 2: Clean Session; bit 3..4: phiên bản (0 = v3.1.1, 1 = v5.0); bit 5: mTLS (cần bit 1; bắt buộc có Client Cert và Client Key); bit 6: bỏ kiểm tra hostname/SAN; bit 7: chấp nhận chứng chỉ tự ký **[ĐỌC]** |
| `+1` | `0x3801` | `BROKER_PORT` | `uint16` | Cổng TCP |
| `+2` | `0x3802` | `KEEPALIVE_SEC` | `uint16` | Chu kỳ PINGREQ (mặc định 60 s) |
| `+3` | `0x3803` | `RESERVED_0` | `uint16` | Luôn 0 |
| `+4..+35` | `0x3804` | `BROKER_HOST` | `char[64]` | IP hoặc FQDN |
| `+36..+51` | `0x3824` | `CLIENT_ID` | `char[32]` | Client Identifier trong gói CONNECT |
| `+52..+67` | `0x3834` | `USERNAME` | `char[32]` | Tên đăng nhập |
| `+68..+83` | `0x3844` | `PASSWORD` | `char[32]` | Mật khẩu (ghi được, đọc ra 0) |
| `+84..+95` | `0x3854` | `BROKER_STATUS` | 12 reg RO | `+84` cờ (bit 0 Connected, bit 1 TLS, bit 2 AuthOK); `+85` latency ms; `+86..+87` số bản tin gửi (`uint32`); `+88..+89` số byte gửi (`uint32`); `+90` mã lỗi (0 OK, 1 DNS, 2 Reset, 3 AuthFail, 4 Timeout); `+91..+95` dành riêng |

Lưu Flash: Config, section Broker (cờ `0x40`, 192 B, chứa mật khẩu dạng rõ), không còn nằm trong Rule **[CHỐT 10/12/2026, layout v2.2]**.

### 2.3. Phân vùng Chốt Toàn Cục MQTT Global Commit (`0x38E0..0x38E5`)
Chốt **toàn bộ** cấu hình truyền thông (Outbound, Sub, Broker, Will). COMMIT của rule (`0xA000`) không còn đụng tới phần này **[ĐỌC `plc_mqtt.h`]**.

| Địa chỉ | Trường | Truy cập | Nội dung |
|---|---|---|---|
| `0x38E0` | `COMMIT_CMD` | W (đọc ra 0) | Ghi `0xA5A5` để chốt. Giá trị khác là exception `0x03`, không đổi gì. Chỉ ghi được `+0`, số lượng 1 |
| `0x38E1` | `COMMIT_STATUS` | RO | 0 = IDLE, 1 = VERIFYING (commit chạy đồng bộ nên không thấy được), 2 = SUCCESS, 3 = ERROR |
| `0x38E2` | `ERROR_CODE` | RO | 0 NONE; 1 TOPIC_EMPTY; 2 BROKER_INVALID (Broker hoặc Last Will bị từ chối); 3 JSON_SYNTAX (template sai token/cú pháp); 4 TOO_LONG (template xấu nhất > 512 B); 5 RESERVED_NONZERO (thanh ghi dành riêng của Sub khác 0); 6 INVALID_FIELD (trường khác ngoài miền giá trị); 7 FLASH (đã áp dụng và đang chạy nhưng lưu Flash lỗi, status vẫn SUCCESS) |
| `0x38E3` | `ACTIVE_PUB_COUNT` | RO | Số slot Publish hợp lệ đang bật. V2: 0..8. V3 **[ĐỀ XUẤT]**: 0..16, chỉ đếm `BlockKind = 0` |
| `0x38E4` | `ACTIVE_SUB_COUNT` | RO | 0..8 |
| `0x38E5` | `ACTIVE_HTTP_COUNT` | RO | V2: dự phòng, đọc 0. V3 **[ĐỀ XUẤT]**: số slot HTTP hợp lệ đang bật, 0..16 |

Quy tắc commit **[ĐỌC]**: kiểm Publish + Broker + Will rồi tới Subscribe; nếu một phần lỗi thì KHÔNG áp dụng gì và mọi bản nháp bị bỏ. Thành công thì bản nháp thành cấu hình đang chạy và gọi lưu Flash. Slot hoặc Broker mà lần Deploy này không ghi thì giữ nguyên cấu hình đang chạy (khác với `plc_fb`). Số trạng thái và mã lỗi ở đây KHÔNG phải của `CONFIG_STATUS` tại `0x9000`.

---

## 3. THUẬT TOÁN XỬ LÝ TRÊN FIRMWARE MCU (EMBEDDED LOGIC)

### 3.1. Lịch publish
`plc_mqtt_scan()` chạy mỗi chu kỳ quét ngay sau `output_scan()`, **không chạy** khi một phiên chẩn đoán đang treo engine. Không làm gì cho tới khi đã đăng ký callback publish **và** Broker sẵn sàng (cờ CONNECTED bật và `generation` của kết nối bằng `generation` của cấu hình hiện hành). Mỗi lần gọi publish tối đa một bản tin, các slot được phục vụ vòng tròn **[ĐỌC `plc_mqtt.h`]**.

Một slot **hoạt động** khi Enable = 1 và (`EN_TAG_INDEX == 0xFFFF` hoặc tag đó khác 0). Một slot phát khi:
- chưa publish từ lúc nó hoạt động (boot, kết nối lại, COMMIT ghi lại slot, tag cho phép chuyển 0 -> khác 0): phát một lần làm giá trị gốc; hoặc
- ON_CHANGE: bất kỳ tag nào khác giá trị đã gửi; COV: tag nào lệch từ ngưỡng của nó trở lên; PERIODIC: đã qua `INTERVAL_MS`.

Callback trả `< 0` thì không ghi nhận là đã gửi và slot được thử lại sau `SPLC_MQTT_RETRY_MS`. Khi Broker chưa sẵn sàng, dữ liệu giai đoạn đó bị bỏ; publish đầu tiên sau khi sẵn sàng mang giá trị hiện tại.

### 3.2. Lọc ngưỡng biến thiên (COV)
Khi `Publish Mode == 1`: với mỗi tag trong `BOUND_TAGS`:
- Tag REAL: `|V_curr - V_last| >= Deadband`.
- Tag số nguyên: `|V_curr - V_last| >= ceil(Deadband × 10^dec)`, ngưỡng chốt lúc COMMIT **[ĐỌC `plc_mqtt.h`]**.

Chỉ cần một tag vượt ngưỡng thì phát và cập nhật `V_last` cho mọi tag. COV nên dùng cho luồng đơn biến hoặc các biến cùng đơn vị.

### 3.3. Render payload
1. `Payload Mode == 0` (Compact JSON): firmware tự sinh JSON, giá trị theo kiểu tag (REAL -> float, số nguyên -> int, BOOL -> bool):
   ```json
   {"device":"PLC-01","ts":1773228945,"values":{"tag1":24.5,"tag2":10}}
   ```
2. `Payload Mode == 2` (Custom): quét `PAYLOAD_TEMPLATE` (tối đa 512 B) và thay placeholder:
   - `{val1}`..`{val8}` / `{val}` / `{valK:N}`: giá trị tag thứ K theo kiểu dữ liệu (`N` = số chữ số thập phân).
   - `{vals}`: mảng JSON `[val1, val2, ...]`.
   - `{tag1}`..`{tag8}` / `{tag}`: chỉ số tag.
   - `{ts}`: Unix timestamp từ RTC nội bộ.
   - `{device}`: chuỗi `CLIENT_ID` ở `0x3824`; nếu rỗng thì dùng tên thiết bị mặc định do host đặt (cắt còn 32 ký tự).
3. `Payload Mode == 1` (Raw): theo `splc_mqtt_wire.h` (`SPLC_MQTT_PAYLOAD_RAW_VALUE`). Chi tiết định dạng chưa được mô tả ở đây **[CHƯA XÁC MINH]**.

### 3.4. Thẩm định độ dài xấu nhất (Worst-Case Length)
Khi nhận COMMIT tại `0x38E0`, mỗi slot Publish đã ghi được kiểm với worst case của payload sau khi thế giá trị:
- placeholder số (`{val}`, `{valK}`, `{valK:N}`, `{vals}`): tối đa **12 ký tự**;
- placeholder chỉ số tag (`{tag}`, `{tagK}`): tối đa **5 ký tự** (0..65535);
- `{ts}`: tối đa **10 ký tự**;
- `{device}`: tối đa **32 ký tự**;
- ký tự thường: 1 ký tự.

Nếu worst case > 512 B, COMMIT bị từ chối, `ERROR_CODE = 4` (`TOO_LONG`) tại `0x38E2`. IDE nên hiển thị bộ đếm độ dài trực tiếp.

---

## 4. HẰNG SỐ VÀ ĐỊNH TUYẾN CHO FIRMWARE

Header chuẩn trong repo là `services/plc_mqtt/splc_mqtt_wire.h`. Firmware đọc **từng thanh ghi một** và không chồng struct lên byte trên dây (nhận xét trong `plc_mqtt_sub.h`). Header hiện còn là V2; khi lên V3 cần đổi **[ĐỀ XUẤT, chưa có code]**:

| Hằng số | V2 (hiện tại) | V3 (đích) |
|---|---|---|
| `SPLC_MQTT_MAX_TELEMETRY_BLOCKS` | 8 | 16 (số slot Outbound) |
| `SPLC_MQTT_PUB_REGS` | 2560 | 5120 |
| `SPLC_MODBUS_REG_MQTT_SUB_BASE` | `0x2A00` | `0x3400` |
| `SPLC_MODBUS_REG_MQTT_BROKER_BASE` | `0x2E00` | `0x3800` |
| `SPLC_MODBUS_REG_MQTT_WILL_BASE` | `0x2E60` | `0x3860` |
| `SPLC_MODBUS_REG_MQTT_TLS_BASE` | `0x2E80` | `0x3880` |
| `SPLC_MODBUS_REG_MQTT_COMMIT_BASE` | `0x2EE0` | `0x38E0` |

Định tuyến ghi FC16 theo cửa sổ (V3):

| Cửa sổ | Xử lý |
|---|---|
| `0x2000..0x33FF` | Outbound: ghi vào bản nháp của slot, đánh dấu slot đã ghi |
| `0x3400..0x37FF` | Sub (`plc_mqtt_sub_write`) |
| `0x3800..0x385F` | Broker (`plc_mqtt_broker_write`) |
| `0x3860..0x387F` | Last Will (`plc_mqtt_will_write`) |
| `0x3880..0x38C3` | TLS (`plc_mqtt_tls_write`) |
| `0x38E0` | Commit (`plc_mqtt_commit_write`) |
| còn lại trong `0x2000..0x38E5` | exception `0x02` |

---

## 5. KIỂM THỬ

Bộ kết quả nghiệm thu `10/10 PASS` của bản `2.0.0` được thực hiện trên bản đồ cũ (`0x0C00`, `0x0D80`, `0x0E00`, 4 khối Publish) và **không còn áp dụng**, nên đã bỏ khỏi tài liệu này. Bản đồ V3 chưa có code nên **chưa có kết quả kiểm thử nào**. Danh sách cần chạy sau khi có code (test trên PC trước, rồi trên board):

| Mã | Nội dung | Trạng thái |
|---|---|---|
| V3-TC01 | Ghi và đọc lại cả 16 slot, mỗi slot ở đúng `0x2000 + k × 0x140`, kể cả slot 8..15 | CHƯA CHẠY |
| V3-TC02 | FC03/FC16 vượt `0x33FF` hoặc vào `0x38C7..0x38DF` trả exception `0x02` | CHƯA CHẠY |
| V3-TC03 | Ghi 0 vào đầu từng slot 2..15 (vòng vô hiệu hóa slot cũ của App) được ACK | CHƯA CHẠY |
| V3-TC04 | Ghi slot 0 và 1, COMMIT: các slot khác giữ nguyên cấu hình đang chạy | CHƯA CHẠY |
| V3-TC05 | Ký tự thứ 64 của Topic và ký tự thứ 512 của template (không NUL) | CHƯA CHẠY |
| V3-TC06 | Template có worst case 513 B: COMMIT lỗi `4` tại `0x38E2`, không áp dụng gì | CHƯA CHẠY |
| V3-TC07 | Broker tại `0x3800`, mật khẩu đọc ra 0, ghi trùm `0x3854..0x385F` không lỗi | CHƯA CHẠY |
| V3-TC08 | Mất điện giữa Deploy: Payload mới + Config cũ làm truyền thông tắt, rule vẫn chạy | CHƯA CHẠY |
| V3-TC09 | Cờ capability bit 17 bật ở firmware V3, tắt ở V2 | CHƯA CHẠY |
| V3-TC10 | `ACTIVE_PUB_COUNT` / `ACTIVE_HTTP_COUNT` đếm đúng theo BlockKind | CHƯA CHẠY |