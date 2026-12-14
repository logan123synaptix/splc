# SPLC_REGISTER_SYSTEM_FIRMWARE: hệ thống thanh ghi Modbus phía firmware (bản đồ V3)

Ngày soạn: 10/12/2026. Chip: STM32H523CCU6, nhánh `non_os`.
Nguồn đã đọc: mesh_wf `8038943`, splc `baa1ffb`, paa_bot `096862f` (`ModbusRegisterMap.cs`, `simpleplc_protocol_v2_0.h`); RFC `SPLC-RFC-COMM-V3` của team App (bản 09/12/2026, chỉ MQTT_PUB + HTTP_CLIENT, `TCP_CLIENT` để giai đoạn sau).
Quy ước nhãn: [ĐỌC] đã đọc trong code/tài liệu; [ĐO] đo trên board; [SUY LUẬN] suy ra, chưa kiểm; [ĐỀ XUẤT] firmware đề nghị, chờ xác nhận; [CHƯA XÁC MINH].
Quy ước mục: mục 2 là đã thống nhất; mục 3 là đề nghị firmware và phản hồi App; mục 4 là CHƯA chốt. Không tự chuyển mục khi chưa có xác nhận. Cập nhật 10/12/2026: chủ dự án đã xác nhận các điểm App phản hồi; tổng hợp ở mục 2 ("Quyết định sau phản hồi App"). Riêng bit 7 `CaSource` chủ dự án đã chốt nhưng chưa gửi App xác nhận.
Tài liệu đi kèm: `SPLC_Flash_Layout_New.md` (mục 3.1: Rule / Config / Payload), `SPLC_SPEC_SECURITY_FIRMWARE.md`.
Cập nhật 10/12/2026 (chiều): đối chiếu lại mesh_wf `429d711` (đã có wrap secure link cho Modbus TCP) và splc `38e81bc`; đã đọc `plc_mqtt.h`, `plc_mqtt_sub.h`, `plc_mqtt_tls.h`, `splc_mqtt_wire.h`, phần export/import của `plc_mqtt.c`. Các ICD `SPLC_SPEC_MQTT_001..004` và `SPLC_PAYLOAD_STORAGE_DESIGN.md` đã chuyển sang bản đồ V3.

## 1. Bản đồ đang chạy trên firmware hiện tại (V2, trước khi đổi)

Nguồn: bảng dải địa chỉ trong `plc_modbus_cfg.c` dòng 1500–1558 [ĐỌC]. Cột "Ghi chú" lấy từ chú thích của code.

| Dải | Module | Ghi chú |
|---|---|---|
| `0x0000..0x0009` | descriptor thiết bị | RO |
| `0x0010` | thông tin bảng rule | RO |
| `0x0020..0x0029` | tài nguyên thiết bị | RO |
| `0x0080..0x00BF` | kiểu dữ liệu tag | ghi FC16 qua bản nháp |
| `0x0100..0x073F` | bảng rule đang chạy | đọc |
| `0x0800..0x0809` | sức khỏe thiết bị | RO |
| `0x0810..0x0813` | RTC | |
| `0x0820..0x0827` | System Tags 1000..1007 | RO |
| `0x0900..0x09FF` | giá trị tag lúc chạy | |
| `0x0A01..0x0A02` | kết quả system command | RO |
| `0x0A08..0x0A09` | `HARDWARE_CAPABILITIES` (uint32, High Word trước) | RO; đo được `0x00010FB3` [ĐO] |
| `0x0A0A` | số cổng RS-485 | RO |
| `0x0A20..0x0A24` | khối chẩn đoán | ghi `0x0A20` ở callback riêng |
| `0x0B00..0x0B7F` | Function Block | |
| `0x1000..0x10FF` | MB_READ | chỉ khi có `SPLC_MBM_ENABLE` |
| `0x1100..0x11FF` | MB_WRITE | |
| `0x1200..0x12FF` | PULSE_OUT (8 × 16 reg ở `0x1200..0x127F`) | |
| `0x1300..0x13FF` | Wi-Fi | |
| `0x1400..0x143F` | bảng cổng RS-485 | |
| `0x1700..0x173F` | Zigbee | |
| `0x2000..0x29FF` | MQTT Pub, 8 khối × 320 reg | chú thích trong code còn ghi "8 × 304", hằng số thật là 320 (`SPLC_MQTT_REGS_PER_BLOCK`) |
| `0x2A00..0x2DFF` | MQTT Sub, 8 khối × 128 reg | dùng 88 reg đầu mỗi khối |
| `0x2E00..0x2E5F` | Broker (96 reg) | `0x2E00..0x2E53` ghi được (84), `0x2E54..0x2E5F` RO trạng thái |
| `0x2E60..0x2E7F` | Last Will (32 reg) | |
| `0x2E80..0x2EC6` | TLS certificate (71 reg) | ghi được `0x2E80..0x2EC3` |
| `0x2EE0..0x2EE5` | MQTT Commit & Status (6 reg) | |
| `0x9000..0x9005` | trạng thái / điều khiển staging rule | |
| `0x9010..0x964F` | staging rule table | |
| `0xA001` | phiên bản rule đang chạy | |

Không có trong bảng [ĐỌC]: `0x1600..0x16BF` (DTU, HTTP, TCP). Firmware chưa có module HTTP hay TCP client (`services/` không có thư mục tương ứng).

## 2. Đã thống nhất

### Phương án A: bản đồ thanh ghi V3 (chốt 10/12/2026)

16 slot Outbound liền mạch từ `0x2000`; toàn bộ phần MQTT phía sau dịch `+0x0A00`. Trùng với bản đồ team App đã dùng (`ModbusRegisterMap.cs`) [ĐỌC].

| Phân vùng | V2 (hiện tại) | V3 (đích) |
|---|---|---|
| Outbound slot 0..7 (320 reg) | `0x2000..0x29FF` | `0x2000..0x29FF` (không đổi) |
| Outbound slot 8..15 (320 reg) | chưa có | `0x2A00..0x33FF` |
| MQTT Sub, 8 × 128 reg | `0x2A00..0x2DFF` | `0x3400..0x37FF` |
| Broker (96 reg) | `0x2E00..0x2E5F` | `0x3800..0x385F` |
| Last Will (32 reg) | `0x2E60..0x2E7F` | `0x3860..0x387F` |
| TLS certificate (71 reg) | `0x2E80..0x2EC6` | `0x3880..0x38C6` |
| MQTT Commit & Status (6 reg) | `0x2EE0..0x2EE5` | `0x38E0..0x38E5` |
| HTTP Headers, 16 × 48 reg (14/12/2026) | chưa có | `0x3900..0x3BFF` (commit chung `0x38E0`) |
| Rule transfer, mọi dải ngoài `0x2000..0x2EE5` | không đổi | không đổi |

Công thức slot: `base(k) = 0x2000 + k × 0x0140`, k = 0..15. Mỗi slot 320 reg (640 B): `+0..+63` là phần cấu hình (128 B), `+64..+319` là payload (512 B). Các địa chỉ TLS con (staging, ack, status, commit, mask, 3 CRC) dịch cùng `+0x0A00`, khớp hằng số App (`0x3880`, `0x38C0..0x38C6`) [ĐỌC].

Ràng buộc: Pub + HTTP ≤ 16, Sub ≤ 8 riêng.

### Ánh xạ sang Flash (chốt 10/12/2026)

| Phần của thanh ghi | Nơi lưu | Ghi chú |
|---|---|---|
| Slot Outbound `+0..+63` (cấu hình: Pub hoặc HTTP) | Config, section Outbound | 128 B/slot |
| Slot Outbound `+64..+319` (template/payload) | Payload sector | 512 B/slot, thuần dữ liệu |
| Broker | Config, section Broker | |
| Sub (88 reg mỗi khối, có pin gắn tag) | Config | [CHỐT 10/12/2026, đảo quyết định đầu ngày] chuyển từ Rule sang Config vì App nạp và commit cùng đợt truyền thông |
| HTTP Headers (`0x3900..0x3BFF`, 96 B/slot) | Config, section Headers (cờ `0x0200`, 1.536 B) | [CHỐT 14/12/2026] `ver` Config 3 |
| Last Will, Wi-Fi, MB, MBW, kiểu tag, Zigbee | Config | như hiện nay |
| Rule, FB, Pulse | Rule | |

Chi tiết offset, thứ tự ghi và kiểm khi khởi động: `SPLC_Flash_Layout_New.md` mục 3.1.

### HTTPS cho HTTP_CLIENT (chốt yêu cầu 10/12/2026)

- [CHỐT theo yêu cầu chủ dự án] HTTP_CLIENT phải hỗ trợ HTTPS.
- [ĐỌC] Thư viện ST67 trong `mesh_wf` có kiểu socket SSL (`W6X_NET_SSL_PROTOCOL`) và gán chứng chỉ qua `TLS_SEC_TAG_LIST` (`w6x_types.h`).
- [CHỐT theo chủ dự án 11/12/2026; ĐỌC build] Board dùng ST67 kiến trúc **T01** (module chạy TCP/IP và socket, giao tiếp AT). `SynaptixSDK/libs/CMakeLists.txt` đặt `ST67W611_ARCH = T01` với FORCE (mặc định của thư viện là T02, bị ghi đè). Chưa build nên chưa đo Flash.
- [SUY LUẬN] Với T01, TLS chạy trong module nên nhiều khả năng không cần thêm mbedTLS vào Flash của STM32. Firmware vẫn phải tự viết phần ghép request và đọc status code qua socket SSL của driver (`W6X_NET_SSL_PROTOCOL`).
- [ĐỌC driver ST67, 11/12/2026] Giới hạn nền socket (T01): tối đa 5 kết nối đồng thời (`W61_NET_MAX_CONNECTIONS = 5`, 6 context socket); 15 tag credential (5 × 3). `W6X_Net_TLS_Credential_AddByContent` báo lỗi nếu tag đã dùng, nên nạp lại phải `Delete` trước. Credential được ghi thành file vào hệ file của module (`W6X_FS_WriteFileByContent`), CA gán cho socket qua `TLS_SEC_TAG_LIST`, SNI qua `TLS_HOSTNAME` (tối đa 64 byte).
- [ĐỌC] Thời gian chờ AT: `W61_NET_TIMEOUT` = 6.000 ms; `W6X_NET_RECV_TIMEOUT` và `W6X_NET_SEND_TIMEOUT` = 5.000 ms (`w61_driver_config.h`, `w6x_config.h`). [SUY LUẬN] Kết nối và bắt tay TLS gọi đồng bộ có thể chặn vòng lặp non-OS tới vài giây; HTTP client nên chạy theo máy trạng thái hoặc phải đo thực tế cùng IWDG. Chưa đo.
- [ĐỌC] Firmware hiện chỉ mở socket TCP (`st67_modbus_tcp.c`, `st67_modbus_tcp_nos.c`, `st67_net_probe.c`); chưa có code dùng socket SSL hay API credential. Chứng chỉ của firmware nằm ở sector Cert của STM32 (`st67_cert_store.c`: Root CA, Client Cert, Client Key); để dùng cho HTTPS phải đẩy sang module khi mở kết nối [ĐỀ XUẤT, chưa đọc nơi MQTT đang làm việc này].
- [CHƯA XÁC MINH] Số kết nối đang bị Modbus TCP và MQTT chiếm trong tổng 5; module có CA bundle hay không (không thấy trong driver, cần tài liệu nhà cung cấp hoặc kết nối thử).
- Rủi ro cần đo trước khi cam kết: kết nối và bắt tay TLS có thể chặn vòng lặp non-OS vài giây, ảnh hưởng chu kỳ PLC và IWDG [SUY LUẬN]. Chưa kiểm SNI, số socket còn lại khi chạy cùng Modbus TCP và MQTT, chỗ chứa thêm CA trong sector Cert.
- [ĐỀ XUẤT] Bài thử nhỏ trên board: mở một kết nối HTTPS, gửi POST, đo thời gian chặn.
- Câu hỏi về CA, mTLS gửi team App: mục 4, điểm 8.

### Quyết định sau phản hồi App (chốt 10/12/2026, chủ dự án xác nhận)

- **Cờ phiên bản:** `WireProfile = 3` tại `0x0020`; bỏ đề xuất bit 17 ở `0x0A08`. App chặn Deploy khi `WireProfile < 3`. Firmware chỉ báo 3 khi bản đồ V3 đã chạy; board khác giữ 2 (mục 3.6). [CHỐT]
- **Pub + HTTP ≤ 16**, Pub dùng được slot 8..15. [CHỐT]
- **Thứ tự Deploy** (App đang chạy): Tag Catalog, Timer, Counter, truyền thông (Outbound, Sub, Broker, TLS), Modbus Master, Will, commit truyền thông `0x38E0`, Rule Table (`0x9000`/`0xA000`), DTU Routing `0x1680`. [CHỐT]
- **Sub chuyển sang sector Config** (Flash layout mục 3.1). [CHỐT]
- **BlockKind:** `0 = MQTT_PUB`, `1 = HTTP_CLIENT`, `2..7` dành riêng. [CHỐT]
- **Commit:** `+3` ActivePub (0..16), `+5` ActiveHttp (0..16), mã lỗi mới `8 = URL_INVALID`. [CHỐT]
- **Cờ năng lực:** bit 11 FLOAT32, bit 12 HTTP_CLIENT, bit 13 TRANSPARENT_STREAM; Pub `+17` = `tag_decimals`. [CHỐT]
- **Tag HTTP:** JSON đọc `Fields[0..7].TagIndex` (`+224..+319`); Raw/Custom đọc `DataTagIndex` (`+17`); App bỏ ghi `TagIndices[8]`. [CHỐT]
- **Chuỗi:** Url, CustomHeaders, CustomTemplate tối đa 127 byte UTF-8 + `\0` (64 reg); chưa hỗ trợ JWT dài; không che token khi Upload ngược. Vùng `0x1600..0x163F` bỏ khi bật V3. [CHỐT]
- **Runtime HTTP:** `HttpStatusTagIndex` ghi mã HTTP thật (0 khi lỗi transport/DNS/TLS/timeout); `HttpErrorTagIndex` boolean (1 khi status ≥ 400 hoặc lỗi kết nối); không retry ngầm; `TimeoutSec` 1..30; `PeriodicIntervalSec` 1..65535 (0 không hợp lệ khi Cyclic). [CHỐT]
- **mTLS:** Phase 2; Phase 1 firmware trả INVALID_FIELD nếu bit 6 = 1. [CHỐT]
- **Kiểm trường:** chỉ khi `Enabled = 1`; slot tắt App ghi `0x0000` vào `+0`. [CHỐT]
- **Bit `+0` của slot HTTP (layout của App):** bit 0 Enabled; bit 1..2 Method (1 POST, 2 PUT; 0 và 3 dự phòng); bit 3 TriggerMode (0 Event, 1 Cyclic); bit 4..5 PayloadMode (**14/12/2026: chỉ nhận mã 2 = Custom; 0 JSON và 1 Raw bị từ chối, bỏ Raw và bảng Fields**; mã cũ ở đây: 0 JSON, 1 CustomTemplate, 2 Raw); bit 6 UseMtls; **bit 7 CaSource**; bit 8..10 BlockKind = 1; bit 11..15 = 0. [CHỐT]
- **CaSource (bit 7), chính sách CA:** `0` = có Root CA ở khối TLS thì dùng nó, chưa nạp thì dùng CA bundle của module; `1` = bỏ qua Root CA, chỉ dùng CA bundle. Mỗi kết nối một lần bắt tay, không thử rồi fallback. Thay đề nghị "thử Root CA rồi fallback" của App. [CHỐT bởi chủ dự án; chưa gửi App xác nhận. Việc module có CA bundle: CHƯA XÁC MINH; nếu không có, bit 7 = 1 bị từ chối.]
- **Từ chối khi `Enabled = 1`:** Method 0 hoặc 3; PayloadMode 3; UseMtls = 1 (Phase 1); bit 11..15 khác 0; BlockKind 2..7; Url rỗng hoặc sai (mã 8). Các lỗi trường trả mã 6 (INVALID_FIELD). [ĐỀ XUẤT firmware, chưa có code]

## 3. Đề nghị firmware và phản hồi team App (App phản hồi 10/12/2026; chủ dự án đã xác nhận, tổng hợp ở mục 2)

> Nhãn [APP XÁC NHẬN 10/12] nghĩa là team App đã đồng ý bằng văn bản; các điểm đó nay đã được chủ dự án xác nhận và ghi [CHỐT] ở mục 2. Mục này giữ lại diễn biến trao đổi.

### 3.1 BlockKind
`CONTROL_FLAGS` (`+0`), bit 8..10 (`0x0700`): `0 = MQTT_PUB`, `1 = HTTP_CLIENT`, `2..7` dành riêng (ví dụ `2 = TCP_CLIENT` sau này). Team App đã dùng giá trị này trong code [ĐỌC `OutboundBlockKindHttpClient = 1`] và log deploy ghi `BlockKind=1` cho HTTP. Bản RFC 09/12 trước đó từng đặt `1 = MQTT_SUB, 2 = HTTP`; hai bản không giống nhau. [APP XÁC NHẬN 10/12] `0 = MQTT_PUB`, `1 = HTTP_CLIENT`, `2..7` dành riêng; bỏ cách đánh số cũ (1 = SUB, 2 = HTTP).
- Pub dùng bit 0..7 như hiện nay [ĐỌC `splc_mqtt_wire.h`]: Enabled `0x0001`, Mode `0x0006`, QoS `0x0018`, Retain `0x0020`, Payload `0x00C0`.
- [ĐỀ XUẤT] Firmware từ chối BlockKind `2..7` (commit lỗi `6`, INVALID_FIELD) và bit 11..15 khác 0.
- [CHƯA XÁC MINH] Firmware hiện tại có từ chối bit 8..10 ≠ 0 hay không; nếu không, board V2 sẽ coi slot HTTP là Pub (Topic là nửa đầu URL).

### 3.2 Bit của `+0` cho HTTP
**Layout của App 10/12 [CHỐT 10/12/2026, thay đề nghị cũ của firmware bên dưới; bit 7 nay là `CaSource`, xem mục 2]:** bit 0 Enabled; bit 1..2 Method (1 = POST, 2 = PUT; 0 và 3 dự phòng, để mở rộng GET/PATCH); bit 3 TriggerMode (0 Event, 1 Cyclic); bit 4..5 PayloadMode (**14/12/2026: chỉ nhận mã 2 = Custom; 0 JSON và 1 Raw bị từ chối, bỏ Raw và bảng Fields**; mã cũ ở đây: 0 JSON, 1 CustomTemplate, 2 Raw); bit 6 UseMtls (0 = HTTPS một chiều, 1 = dùng Client Cert + Key đã nạp ở khối TLS); bit 7 = 0 theo bản App gửi (nay CaSource); bit 8..10 BlockKind = 1. [ĐỀ XUẤT firmware] từ chối Method 0 và 3, PayloadMode 3, UseMtls = 1 ở Phase 1, bit 11..15 khác 0 (commit lỗi 5 hoặc 6).

Đề nghị cũ của firmware (nay bị thay nếu chấp nhận phương án App): RFC nêu Method, TriggerMode, PayloadMode nhưng không có vị trí bit. [ĐỀ XUẤT]: bit 0 Enabled (cùng vị trí với Pub để mã dùng chung kiểm được); bit 1 Method (0 POST, 1 PUT); bit 2 TriggerMode (0 Event, 1 Cyclic); bit 3..4 PayloadMode (0 JSON theo Fields, 1 CustomTemplate, 2 Raw); bit 5..7 dành riêng, ghi 0; bit 8..10 BlockKind.

### 3.3 Layout 320 reg của slot

**Cập nhật 14/12/2026:** cột `HTTP_CLIENT` dưới đây đã thay bằng layout mới (body 512 B, Url 79, Headers ra cửa sổ `0x3900..0x3BFF`, `TagCount` 0..8). Tài liệu chuẩn: `SPLC_LAYOUT_HTTP.md` mục 3. Code chưa sửa theo (tài liệu đi trước code).

| Offset | Reg | `MQTT_PUB` (V2, đang chạy) | `HTTP_CLIENT` (14/12/2026) |
|---|---:|---|---|
| `+0` | 1 | `ControlFlags` | `ControlFlags` (mục 3.2) |
| `+1` | 1 | `EnTagIndex` | `HttpTrigTagIndex` |
| `+2..+3` | 2 | `IntervalMs` (uint32) | `PeriodicIntervalSec`, `TimeoutSec` |
| `+4..+5` | 2 | `Deadband` (float32) | `HttpBusyTagIndex`, `HttpStatusTagIndex` |
| `+6..+14` | 9 | `TagCount` + `TagIndices[8]` | `TagCount` (0..8) + `TagIndices[8]` (`0xFFFF` nếu không dùng) |
| `+15` | 1 | `DoneTagIndex` | `HttpDoneTagIndex` |
| `+16` | 1 | `ErrTagIndex` | `HttpErrorTagIndex` |
| `+17..+31` | 15 | `+17` = `tag_decimals`; còn lại trống | `+17` = `tag_decimals` (App ghi 0); `+18..+23` dành riêng (0); `+24..+31` = `Url` (phần đầu) |
| `+32..+95` | 64 | Topic (`+32..+63`, 64 ký tự) + Template[0..63] | `+32..+63` = `Url` (tiếp; tổng 79 ký tự + NUL ở `+24..+63`); `+64..+95` = `CustomTemplate[0..63]` |
| `+96..+159` | 64 | Template[64..191] | `CustomTemplate` (tiếp) |
| `+160..+223` | 64 | Template[192..319] | `CustomTemplate` (tiếp) |
| `+224..+319` | 96 | Template[320..511] | `CustomTemplate` (tiếp, tới `+319`; tổng 512 ký tự). Bảng 8 Fields, Raw, Unit bỏ; Headers ở cửa sổ `0x3900 + 0x30 × k` |

Url (`+24..+63`) nằm trọn trong Config (`+0..+63`), không còn vắt qua ranh `+64` [CHỐT 14/12/2026]. `+17` của Pub và HTTP đều là `tag_decimals` [ĐỌC `splc_mqtt_wire.h`]; `DataTagIndex` của layout cũ đã bỏ. Hai loại slot vẫn khác nhau từ `+18` trở đi nên firmware tách phân tích theo `BlockKind`.

### 3.4 Khối Commit & Status `0x38E0..0x38E5`
Ghi `0xA5A5` vào `+0` để commit; commit chạy đồng bộ [ĐỌC `splc_mqtt_wire.h`].

| Reg | Nội dung |
|---|---|
| `+0` | magic `0xA5A5` (ghi) |
| `+1` | status: 0 IDLE, 1 VERIFYING, 2 SUCCESS, 3 ERROR (VERIFYING không thấy được vì commit đồng bộ) |
| `+2` | mã lỗi: 0 NONE, 1 TOPIC_EMPTY, 2 BROKER_INVALID, 3 JSON_SYNTAX, 4 TOO_LONG, 5 RESERVED_NONZERO, 6 INVALID_FIELD, 7 FLASH (đã áp dụng và chạy, lưu Flash lỗi, status vẫn SUCCESS) |
| `+3` | `ActivePub`: số slot Pub hợp lệ đang bật (V2: 0..8; V3 [APP XÁC NHẬN 10/12]: 0..16, chỉ đếm `BlockKind = 0`) |
| `+4` | `ActiveSub`: 0..8 |
| `+5` | V2: dự trữ (team App ghi "Reserved"). [APP XÁC NHẬN 10/12] V3: `ActiveHttp` 0..16, chỉ đếm `BlockKind = 1` |

### 3.5 Cờ năng lực `0x0A08..0x0A09`
Định nghĩa theo header của App [ĐỌC `simpleplc_protocol_v2_0.h`] đối chiếu với firmware.

| Bit | Mask | Tên | Firmware |
|---:|---:|---|---|
| 0 | `0x0001` | BASE_LOGIC | khai |
| 1 | `0x0002` | RETENTIVE | khai (đo thấy bit này bật) |
| 4 | `0x0010` | MQTT_PUB | khai khi `SPLC_MQTT_ENABLE` |
| 5 | `0x0020` | MQTT_SUB | khai khi `SPLC_MQTT_SUB_ENABLE` |
| 7 | `0x0080` | MQTT_TLS_CERT | khai |
| 8 | `0x0100` | MODBUS_MASTER | khai khi `SPLC_MBM_ENABLE` |
| 9 | `0x0200` | WIFI | khai khi đã đăng ký Wi-Fi |
| 10 | `0x0400` | MODBUS_TCP | khai khi có transport TCP |
| 11 | `0x0800` | **FLOAT32** | khai khi `SPLC_REAL_ENABLE` |
| 12 | `0x1000` | **HTTP_CLIENT** | **chưa khai**, chỉ khai khi có module HTTP |
| 13 | `0x2000` | TRANSPARENT_STREAM | chưa khai |
| 14 | `0x4000` | MODBUS_SLAVE | khai khi có Slave |
| 15 | `0x8000` | ZIGBEE | khai khi đã đăng ký cổng |
| 16 | `0x10000` | MATH | khai (ICD MATH-007) |
| 17 | `0x20000` | (không dùng) | App 10/12 rút đề xuất COMM_MAP_V3; `0x0A08` chỉ chứa năng lực phần cứng. Dùng `WireProfile = 3` ở mục 3.6 |

Giá trị đo trên board: `0x00010FB3` = bit 0, 1, 4, 5, 7, 8, 9, 10, 11, 16 [ĐO]. RFC 09/12 mục 5 ghi HTTP_CLIENT = bit 11 và TRANSPARENT_STREAM = bit 12; **sai**, trùng FLOAT32 và lệch bit so với header App. Firmware dùng bảng trên. [APP XÁC NHẬN 10/12] bit 11 FLOAT32, bit 12 HTTP_CLIENT, bit 13 TRANSPARENT_STREAM; Pub `+17` = `tag_decimals`.

### 3.6 Cổng phiên bản bản đồ: `WireProfile = 3` tại `0x0020`
Firmware V2 và V3 dùng cùng địa chỉ cho nội dung khác nhau, nên App phải biết bản đồ trước khi ghi. Đề xuất firmware là cờ bit 17 ở `0x0A08`; App 10/12 từ chối vì `0x0A08` chỉ dành cho năng lực phần cứng, và đề nghị dùng `WireProfile` (`wire_profile`, `DEVICE_RESOURCE_INFO[0]`, `0x0020`): V1 = 1, V2 = 2, V3 = 3. Trước khi Deploy, App đọc `0x0020` và chặn Deploy nếu `WireProfile < 3`.
- [ĐỌC] Firmware hiện báo `SPLC_WIRE_PROFILE_V2` ở các board `wifi_io`, `ethernet_wifi_gateway`, `zigbee_io`, `dtu_zigbee`; enum trong `plc_device.h` chỉ có V1 và V2.
- [ĐỀ XUẤT] Chấp nhận phương án App (sạch hơn bit 17). Cần: thêm `SPLC_WIRE_PROFILE_V3 = 3` vào `plc_device.h` (hai repo); chỉ board nào chạy bản đồ V3 đầy đủ mới báo 3, các board khác giữ 2; không báo 3 trước khi code V3 xong. Chưa có code.
- [ĐỀ XUẤT] Phải định nghĩa V3 trong tài liệu wire contract: V3 là V2 cộng bản đồ truyền thông mục 2. Chưa đọc tài liệu wire contract nên chưa biết V3 còn kéo theo thay đổi nào ngoài bản đồ truyền thông.

## 4. CHƯA chốt

1. [CHỐT 10/12/2026 theo chủ dự án] Pub được dùng slot 8..15: số Pub tối đa = 16 − số HTTP (Pub + HTTP ≤ 16), không giới hạn Pub ≤ 8. Hệ quả RAM, còn cần đo: hiện `SPLC_MQTT_MAX_TELEMETRY_BLOCKS` là 8. Mở 16 slot làm mỗi ảnh slot tăng từ 5.120 B lên 10.240 B; `plc_mqtt.c` giữ hai ảnh (`s_tel` đang chạy và `s_tel_draft` bản nháp), nên RAM tăng thêm 10.240 B [ĐỌC kích thước mảng trong `plc_mqtt.c`]. Mặt nạ nháp `s_draft_mask` là `uint16_t` và không đủ bit cho 16 slot + broker + Will, phải nâng lên 32 bit [ĐỌC]. RAM hiện 91.264 B (32,77%) [ĐO].
2. Tag dữ liệu HTTP [APP XÁC NHẬN 10/12]: JSON chỉ đọc `Fields[0..7].TagIndex` (`+224..+319`); Raw/Custom đọc `DataTagIndex` (`+17`); App bỏ ghi `TagIndices[8]`. [CHỐT 10/12, mục 2].
3. `CustomTemplate` của HTTP giảm còn 128 ký tự (bản RFC trước là 456 B); Url ≤ 128; App 10/12 xác nhận: tối đa 127 byte UTF-8 + 1 byte `\0` (64 reg) cho Url, CustomHeaders, CustomTemplate; dùng cho API Key / Basic Auth / Webhook nội bộ, chưa hỗ trợ JWT dài ở V3 [APP XÁC NHẬN; CHỐT 10/12, mục 2]. HTTPS đã chốt là yêu cầu (mục 2), khả năng của nền ST67 chưa xác minh.
4. `CustomHeaders` có thể chứa Bearer token, nằm Flash dạng rõ, và Upload ngược (F6) khôi phục nguyên vẹn. [APP XÁC NHẬN 10/12] không che token trên dây Modbus (tránh ghi đè mất token khi Deploy lại); [CHỐT 10/12, mục 2]. Hệ quả: ai đọc được Modbus (kể cả qua kênh không mã hóa) đọc được token; chỉ chấp nhận khi kênh Modbus luôn qua secure link [SUY LUẬN].
5. Vùng `0x1600..0x163F` (HTTP cũ theo chú thích header App) có bỏ khi slot HTTP vào không [APP XÁC NHẬN 10/12: bỏ ghi khi MCU bật COMM_MAP_V3]; `0x1640..0x16BF` giữ cho TCP nên không đổi đợt này.
6. Chi phí Flash của HTTP client chưa ước lượng: firmware còn 25.972 B tới mốc 200 KB [ĐO]. Chưa đọc `plc_wifi` / ST67 để biết nền socket có sẵn đến đâu.
7. Thứ tự nạp [APP XÁC NHẬN 10/12; ĐỌC App `096862f` đã làm đúng thứ tự này (RuleTableWriter: Tag Catalog 0x0080, Timer 0x0B00, Counter 0x0B40, rồi truyền thông, Modbus Master, Will, commit truyền thông, Rule Table, DTU); chỉ khác chữ RFC 09/12 mà firmware đã ghi trước đó]: (1) ghi Outbound, Sub, Broker, Will, TLS rồi commit truyền thông `0x38E0 = 0xA5A5`; (2) ghi và commit Rule Table (`0x9000`/`0xA000 = 0xA5A5`); (3) bật DTU Routing `0x1680` sau cùng. Lý do App: Rule Table (có rule ON_RISE trên Conn/Done/Err) sẵn sàng trước khi DTU chạy. [CHƯA XÁC MINH] firmware có kiểm tag trong commit truyền thông dựa vào Rule Table hay chỉ dựa vào bảng tag runtime hay không, và có chặn/ghi nhận khi `0x1680` bật trước Rule Table hay không. [SUY LUẬN] Sub đã chuyển sang Config nên commit truyền thông không còn ghi sector Rule. Còn lại: `deploy_id` của Config phải khớp `seq_num` của Rule, mà Config (commit truyền thông) được commit trước Rule; chưa đọc `plc_persist` và nơi gọi ghi Flash để biết firmware ghép hai commit thế nào (xem Flash layout, sau bước khởi động).
8. HTTPS, App trả lời 10/12 [APP XÁC NHẬN; chính sách CA nay chốt ở mục 2 (bit 7)]: xác thực server một chiều; server công cộng dùng CA bundle có sẵn trên module Wi-Fi; server nội bộ dùng chung Root CA của khối TLS (`0x3880..0x38C6`, chung với MQTT TLS); không nạp CA riêng từng slot; mTLS không bắt buộc, bit 6 `UseMtls` dùng lại Client Cert + Key của khối TLS.
   Điểm firmware cần xử lý:
   - [ĐỌC] khối TLS chỉ có một Root CA, một Client Cert, một Client Key (mask `0x38C3` bit 0..2). Nếu broker MQTT dùng CA nội bộ thì mọi HTTPS tới server công cộng phụ thuộc "CA bundle sẵn có"; còn nếu Root CA đã nạp là CA nội bộ thì HTTP tới server công cộng không dùng được Root CA đó. Cần chốt thứ tự ưu tiên khi cả hai cùng có.
   - [CHƯA XÁC MINH] "CA bundle có sẵn trên module": không thấy nhắc trong header driver ST67 (`w6x_api.h`, `w6x_types.h`); cần đọc firmware/tài liệu module hoặc đo bằng một kết nối thử.
   - [ĐỌC] mTLS: driver có `W6X_Net_TLS_Credential_AddByContent` với kiểu CA, chứng chỉ client và khóa riêng (`w6x_types.h`, `w6x_api.h`), nên về API là gắn được Client Cert + Key cho socket SSL; chưa chạy thử, chưa rõ kích thước tối đa, số tag và có xóa/nạp lại được mỗi lần kết nối không [SUY LUẬN]. Đề nghị trả lời App: bit 6 giữ chỗ, firmware từ chối bit 6 = 1 (lỗi INVALID_FIELD) cho đến khi bài thử trên board xong (Phase 2) [ĐỀ XUẤT].
9. Phản hồi App lần 2 (10/12) [APP XÁC NHẬN; đã CHỐT ở mục 2]:
   - Pub + HTTP ≤ 16 theo mọi tỷ lệ.
   - Firmware chỉ kiểm Method, PayloadMode, bit 11..15, BlockKind khi Enabled = 1 (bit 7 nay là CaSource, không còn bị từ chối). Slot tắt hoặc dọn: App ghi `0x0000` vào `+0`.
   - Bit 6 UseMtls: Phase 1 firmware trả INVALID_FIELD nếu = 1; App luôn ghi 0 đến Phase 2.
   - `HttpStatusTagIndex`: mã HTTP thật; lỗi transport/DNS/TLS/timeout ghi 0. `HttpErrorTagIndex`: boolean, 1 khi status ≥ 400 hoặc lỗi DNS/TLS/timeout/kết nối. Không retry ngầm trong scan cycle.
   - `TimeoutSec` 1..30, `PeriodicIntervalSec` 1..65535 (0 không hợp lệ khi Cyclic).
   - Mã commit 8 = `URL_INVALID`: App đồng ý.
   Chưa có code cho các điểm trên.
10. Chứng chỉ khi cả hai cùng có [CHỐT 10/12/2026: dùng bit 7 `CaSource`, mục 2; đoạn dưới là phân tích ban đầu]: App đề nghị thử Root CA ở khối TLS trước, nếu thất bại hoặc issuer không khớp thì dùng CA bundle của module. Rủi ro [SUY LUẬN]: hai lần bắt tay TLS liên tiếp trong vòng lặp non-OS có thể chặn lâu hơn gấp đôi; "CA bundle" của module chưa xác minh (App cũng nói là giả định). Phương án khác [ĐỀ XUẤT]: một chính sách cố định (có Root CA thì chỉ dùng nó, không thì dùng bundle), hoặc một bit trong slot chọn nguồn CA (bit 7 đang dành riêng). Cần đo thời gian bắt tay trên board trước khi chọn.

## 5. Tương thích và sự cố 10/12/2026

- Không migrate: App và firmware phải cùng bản đồ. App `096862f` đã dùng V3, firmware `8038943` còn V2.
- Sự cố khi deploy ngày 10/12 [ĐO từ log]: App ghi slot 0, 1 đúng địa chỉ, rồi vòng "vô hiệu hóa slot cũ" ghi FC06 giá trị 0 vào đầu các slot 2..15. Firmware V2 từ chối FC06 tại `0x2F00` (slot 12), exception `0x02`, log `write rejected: address=0x2F00 ... is RO/unmapped`.
- Slot 8..11 của App rơi vào `0x2A00`, `0x2B40`, `0x2C80`, `0x2DC0`, tức **bên trong cửa sổ Sub của V2** (đầu khối Sub 0, giữa khối Sub 2, đầu khối Sub 5, giữa khối Sub 7). Các lệnh này không bị từ chối trong log, nên có thể đã ghi 0 vào bản nháp Sub [SUY LUẬN]. Sau sự cố nên kiểm tra lại cấu hình Sub trên board.
- Hệ quả thiết kế: cần cổng phiên bản ở mục 3.6 trước khi bản đồ V3 lên firmware, để App không ghi nhầm vào V2.