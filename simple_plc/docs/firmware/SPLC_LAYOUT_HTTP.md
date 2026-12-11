# SimplePLC — Layout khối HTTP_CLIENT (slot Outbound BlockKind = 1)

Trạng thái: **giai đoạn 1 đã chạy trên board wifi-io, 11/12/2026: board gửi POST `http://` tới server trong LAN [ĐO, `test/test_http_live.py` qua COM, TOTAL FAIL = 0].** Phạm vi tài liệu: phần **splc** (thư viện `simple_plc/`). Chi tiết truyền tải mạng (socket, TLS, driver ST67) thuộc host.

Nhãn: [ĐỌC] đã đọc trong code/tài liệu; [ĐO] đã đo; [SUY LUẬN]; [ĐỀ XUẤT]; [CHỐT] chủ dự án hoặc App đã chốt; [CHƯA XÁC MINH]. Mục chờ App xác nhận vẫn là [ĐỀ XUẤT], chưa phải [CHỐT].

Nguồn: `SPLC_REGISTER_SYSTEM_FIRMWARE.md` (mục 2, 3), `SPLC_Flash_Layout_New.md` (mục 3.1), `SPLC_PAYLOAD_STORAGE_DESIGN.md`, `plc_mqtt.h`, `splc_mqtt_wire.h`, `plc_mqtt_tls.h`, `plc_config_flash.h`, `plc_payload_flash.h`, `plc_rule_flash.c`, hai thư phản hồi của team App ngày 11/12/2026.

## 1. Phạm vi từng giai đoạn

| Hạng mục | Giai đoạn 1 | Giai đoạn 2 |
|---|---|---|
| Giao thức | `http://` | thêm `https://` |
| UseMtls (bit 6) | từ chối (mã 6) | mTLS dùng Client Cert + Key của khối TLS |
| CaSource (bit 7) | từ chối bit 7 = 1 (mã 6); App giữ 0 | mở khi host xác minh được CA bundle của module |
| Cờ capability bit 12 | khai khi host đã đăng ký hàm HTTP | giữ nguyên |
| Url `https://` | từ chối (mã 8) | chấp nhận |

[CHỐT 11/12/2026, chủ dự án] giai đoạn 1 làm HTTP thường, HTTPS làm sau. Giai đoạn 1: `https://` trả mã 8; UseMtls = 1 và CaSource = 1 trả mã 6 [CHỐT, App xác nhận 11/12/2026].

## 2. Vị trí và quy tắc chung

- Slot k nằm ở `0x2000 + k × 0x140`, k = 0..15, 320 thanh ghi mỗi slot, dùng chung cửa sổ với slot Pub [CHỐT, App xác nhận bản đồ V3 phương án A].
- Loại slot do `BlockKind` ở `+0` bit 8..10 quyết định: `0 = MQTT_PUB`, `1 = HTTP_CLIENT`, `2..7` dự phòng [CHỐT].
- **Pub + HTTP ≤ 16** theo mọi tỷ lệ; Sub ≤ 8 riêng, nằm ở `0x3400..0x37FF` [CHỐT].
- Mọi thanh ghi lưu đúng từ 16 bit host gửi, chuỗi hai ký tự mỗi thanh ghi, ký tự đầu ở byte cao, đệm NUL [ĐỌC `splc_mqtt_wire.h`].
- Ghi vào slot đi vào **draft**, chỉ áp dụng khi commit `0x38E0 = 0xA5A5`; slot không được ghi lần này giữ cấu hình đang chạy [ĐỌC `plc_mqtt.h`, cơ chế Pub áp dụng cho cả slot].
- Slot tắt: App ghi `0x0000`; Firmware chỉ kiểm trường khi Enabled = 1 [CHỐT].
- Phân tích theo `BlockKind`: cùng một offset có nghĩa khác nhau giữa Pub và HTTP (ví dụ `+17`) [ĐỌC].

## 3. Layout 320 thanh ghi của slot HTTP

| Offset | Reg | Trường | Ghi chú |
|---|---:|---|---|
| `+0` | 1 | ControlFlags | mục 4 |
| `+1` | 1 | HttpTrigTagIndex | tag kích hoạt; `0xFFFF` = không dùng |
| `+2` | 1 | PeriodicIntervalSec | 1..65535, dùng khi Cyclic |
| `+3` | 1 | TimeoutSec | 1..30 |
| `+4` | 1 | HttpBusyTagIndex | `0xFFFF` = không dùng |
| `+5` | 1 | HttpStatusTagIndex | mã HTTP thật; 0 khi lỗi DNS/TLS/timeout/kết nối |
| `+6` | 1 | FieldCount | 0..8; số Fields dùng trong chế độ JSON |
| `+7..+14` | 8 | không dùng | App ghi `0xFFFF` (thư 11/12); cách kiểm xem mục 5 |
| `+15` | 1 | HttpDoneTagIndex | `0xFFFF` = không dùng |
| `+16` | 1 | HttpErrorTagIndex | `0xFFFF` = không dùng |
| `+17` | 1 | DataTagIndex | dùng cho Raw và Custom |
| `+18..+31` | 14 | dành riêng | phải 0 |
| `+32..+95` | 64 | Url | 127 byte + NUL |
| `+96..+159` | 64 | CustomHeaders | 127 byte + NUL |
| `+160..+223` | 64 | CustomTemplate | 127 byte + NUL |
| `+224..+319` | 96 | Fields[0..7] | 8 × 12 thanh ghi |

Nguồn bảng: `SPLC_REGISTER_SYSTEM_FIRMWARE.md` mục 3.3 [ĐỌC]; thứ tự `+2`/`+3` (PeriodicIntervalSec trước, TimeoutSec sau) và `+4`/`+5` theo thứ tự liệt kê trong RFC [SUY LUẬN].

**Mỗi Field = 12 thanh ghi (24 B):** Key 16 B (8 thanh ghi), Unit 6 B (3 thanh ghi), TagIndex 1 thanh ghi. Field i bắt đầu tại `+224 + 12·i`; TagIndex của Field i ở `+224 + 12·i + 11` (`+235, +247, ... +319`). [CHỐT, App xác nhận 11/12/2026]

Chuỗi (Url, CustomHeaders, CustomTemplate): 127 byte UTF-8 + 1 byte NUL; thanh ghi thứ 64 luôn kết thúc bằng NUL [CHỐT, App xác nhận 11/12/2026]. Không che token khi Upload ngược [CHỐT].

## 4. ControlFlags (`+0`)

| Bit | Trường | Giá trị |
|---|---|---|
| 0 | Enabled | 0 tắt, 1 bật |
| 1..2 | Method | 1 POST, 2 PUT; 0 và 3 dự phòng |
| 3 | TriggerMode | 0 Event, 1 Cyclic |
| 4..5 | PayloadMode | 0 JSON, 1 CustomTemplate, 2 Raw; 3 dự phòng |
| 6 | UseMtls | giai đoạn 1: phải 0 |
| 7 | CaSource | 0: Root CA ở khối TLS nếu đã nạp, chưa nạp thì CA bundle của module; 1: chỉ CA bundle; giai đoạn 1: phải 0 |
| 8..10 | BlockKind | 1 |
| 11..15 | dành riêng | phải 0 |

[CHỐT] layout bit theo App (10/12/2026); ngữ nghĩa bit 7 do chủ dự án chốt, App đồng ý nguyên tắc một lần bắt tay một nguồn CA, đang giữ bit 7 = 0 và chưa mở UI (thư 11/12/2026). Bit 7 chỉ có tác dụng khi HTTPS mở (giai đoạn 2).

## 5. Kiểm tra khi commit (khi Enabled = 1)

Mã lỗi theo bảng ở mục 9. Mọi dòng dưới đây là [ĐỀ XUẤT] trừ khi ghi khác. Ba dòng UseMtls, CaSource, `https://` là [CHỐT, App xác nhận 11/12/2026].

| Điều kiện | Mã |
|---|---|
| BlockKind 2..7 | 6 |
| bit 11..15 ≠ 0 | 6 |
| Method ∉ {1, 2} | 6 |
| PayloadMode = 3 | 6 |
| UseMtls = 1 (giai đoạn 1) | 6 |
| CaSource = 1 (giai đoạn 1) | 6 |
| TimeoutSec ∉ 1..30 | 6 |
| Cyclic và PeriodicIntervalSec = 0 | 6 |
| `+7..+14` khác `0xFFFF` và khác `0`; hoặc `+18..+31` ≠ 0 | 5 |
| JSON: FieldCount ∉ 1..8, hoặc Key rỗng/ký tự không in được, hoặc Key có `"` hay `\` | 3 (Key), 6 (FieldCount) |
| Raw hoặc Custom: DataTagIndex không tồn tại (kể cả `0xFFFF`, kể cả khi template không có token) | 6 [ĐỌC `plc_http.c`; ĐO trên board với Custom + `0xFFFF`] |
| Custom: template sai cú pháp hoặc token | 3 |
| Custom/JSON: body trường hợp xấu nhất > 512 B | 4 |
| CustomHeaders: dòng không trống mà thiếu `:`, Name rỗng, hoặc có ký tự điều khiển khác `\r` `\n` | 6 |
| Url rỗng, không có NUL cuối, không bắt đầu `http://`, host rỗng, port ngoài 1..65535 | 8 |
| Url bắt đầu `https://` (giai đoạn 1) | 8 |

[ĐỌC `plc_http.c`] Commit slot HTTP kiểm các tag Trig/Busy/Status/Done/Error bằng `opt_tag_ok()`; sai thì trả mã 6.

Template HTTP dùng chung bộ token với Pub [CHỐT, App xác nhận 11/12/2026].

**Định dạng CustomHeaders:** các cặp `Name: Value`, phân tách bằng `\n` hoặc `\r\n`; bỏ dòng trống, tách tại `:` đầu tiên, cắt khoảng trắng hai đầu Name và Value [CHỐT, App xác nhận 11/12/2026]. App cho phép Firmware hỗ trợ thêm `;`; Firmware **không** tách theo `;` vì giá trị header có thể chứa `;` (ví dụ `application/json; charset=utf-8`) [ĐỀ XUẤT].

Một lần commit kiểm cả draft; có một lỗi thì **không áp dụng gì**, bỏ toàn bộ draft [ĐỌC `plc_mqtt.h`].

## 6. Hành vi lúc chạy

| Điểm | Hành vi | Trạng thái |
|---|---|---|
| Event | gửi khi tag trigger chuyển từ 0 lên khác 0; trigger `0xFFFF` thì slot không tự gửi | [CHỐT, App 11/12] |
| Event lúc boot hoặc sau commit | gửi ngay nếu tag trigger đã khác 0 | [ĐỀ XUẤT; ĐỌC code] |
| Cyclic | gửi mỗi PeriodicIntervalSec khi slot Enabled và tag trigger khác 0 (`0xFFFF` = luôn chạy) | [CHỐT, App 11/12] |
| Cyclic lần đầu | gửi ngay khi bắt đầu chạy, sau đó theo chu kỳ | [ĐỀ XUẤT; ĐỌC code] |
| Trigger lúc Busy | bỏ qua, không xếp hàng | [CHỐT, App 11/12] |
| Số yêu cầu đang bay | 1 cùng lúc cho toàn bộ HTTP; slot khác chờ lượt (round-robin) | [ĐỀ XUẤT] |
| Busy | 1 trong lúc yêu cầu đang bay | [CHỐT, App 11/12] |
| Done / Error | xung 1 chu kỳ quét (như Pub) | [CHỐT, App 11/12] |
| HttpStatus | mã HTTP thật của lần gửi gần nhất; 0 khi lỗi transport/DNS/TLS/timeout | [CHỐT, App 11/12] |
| HttpDone | xung khi không lỗi transport và status < 400 | [ĐỀ XUẤT; ĐỌC code] |
| HttpError | xung khi status ≥ 400 hoặc lỗi kết nối | [ĐỀ XUẤT; ĐỌC code] |
| Tag REAL là NaN/Inf | không gửi, HttpStatus = 0, xung Error | [ĐỀ XUẤT; ĐỌC code] |
| Số nguyên | không có phần thập phân (`+17` của slot HTTP là DataTagIndex, không phải tag_decimals) | [ĐỀ XUẤT; ĐỌC code] |
| Retry | không retry ngầm | [CHỐT] |
| Chuyển hướng 3xx | không tự theo; mã 3xx ghi nguyên vào HttpStatus | [CHỐT, App 11/12] |
| Content-Type | Firmware thêm `application/json` (JSON, Custom) hoặc `text/plain` (Raw), trừ khi CustomHeaders đã có Content-Type | [CHỐT, App 11/12] |
| Body JSON | `{"Key1":giá_trị,"Key2":giá_trị}`; Unit không đưa vào body | [CHỐT, App 11/12] |
| Body Raw | giá trị của DataTagIndex dạng văn bản | [ĐỀ XUẤT] |
| Body Custom | CustomTemplate đã thay token | [ĐỀ XUẤT] |
| Số thập phân | theo kiểu tag trong Tag Catalog; số thực in tối giản | [CHỐT, App 11/12] |
| Body tối đa | 512 B | [ĐỀ XUẤT] |
| Url | `http://host[:port]/path?query`; host là tên miền hoặc IPv4; không IPv6 | [CHỐT, App 11/12] |

[ĐỌC `plc_http.c`] Xung Done/Error do `plc_http.c` tự giữ (`s_pulse`), xóa ở lần quét kế tiếp. Slot bị cấu hình lại khi đang gửi thì Busy về 0 và kết quả bị bỏ qua.

**Ràng buộc cho host:** host tự áp TimeoutSec và luôn gọi `splc_http_complete()` với đúng `req_id`. Lưới an toàn của splc: sau TimeoutSec + 10 s (`PLC_HTTP_BACKSTOP_SEC`) không có kết quả thì Busy = 0, HttpStatus = 0, xung Error; kết quả về muộn bị bỏ qua. [ĐỌC `plc_http.c`]

## 7. Giao diện với host

splc không có client mạng (quyết định 31 của MQTT, áp dụng cho HTTP). Mẫu giống `splc_mqtt_register()` [ĐỌC `plc_mqtt.h`].

```c
typedef struct {
    uint8_t  slot;
    uint16_t req_id;          /* khác 0; host trả lại trong splc_http_complete() */
    uint8_t  method;          /* 1 POST, 2 PUT */
    bool     use_tls;         /* giai đoạn 1: luôn false */
    bool     use_mtls;
    uint8_t  ca_source;
    uint16_t timeout_sec;
    const char *url;          /* NUL-terminated, tối đa 127 ký tự */
    const char *headers;      /* NUL-terminated, có thể rỗng */
    const char *body;         /* NUL-terminated cho JSON/Custom/Raw */
    size_t   body_len;
} splc_http_request_t;

/* Không chặn. 0 = nhận, < 0 = bận hoặc lỗi (splc thử lại ở trigger kế tiếp). Host phải chép
 * dữ liệu ra: buffer được dùng lại ngay sau khi hàm trả về. */
typedef int (*splc_http_request_fn)(const splc_http_request_t *req, void *ctx);

bool splc_http_register(splc_http_request_fn fn, void *ctx);

/* Host báo kết quả. http_status = mã HTTP thật; transport_error = true khi lỗi DNS/TLS/timeout/kết nối. */
void splc_http_complete(uint8_t slot, uint16_t req_id, uint16_t http_status, bool transport_error);
```

- Chạy trong engine context, giống MQTT [ĐỌC `plc_mqtt.h`].
- Chưa có host đăng ký: slot HTTP không chạy, bit 12 không khai, commit vẫn kiểm cấu hình. [ĐỀ XUẤT; mẫu TLS: `use_tls=1` chỉ chấp nhận khi host đã đăng ký, ĐỌC `plc_mqtt_tls.h`]
- Chứng chỉ (giai đoạn 2): splc không giữ chứng chỉ; khối TLS `0x3880..0x38C6` chuyển chunk cho host qua `splc_mqtt_tls_ops_t` [ĐỌC `plc_mqtt_tls.h`]. HTTPS dùng chung Root CA, Client Cert và Client Key với MQTT TLS [CHỐT, App trả lời 10/12/2026].

**Host wifi-io:** `mesh_wf/SynaptixSDK/services/http/sx_http.c`, máy trạng thái non-OS (RESOLVE, CONNECT, SEND, RECV, CLOSING), chỉ `http://`, đọc 12 byte đầu của phản hồi để lấy mã trạng thái [ĐỌC].

Đã đo trên board [ĐO 11/12/2026]: POST tới IPv4 trong LAN, chế độ Custom, Cyclic 5 s; server nhận 2 yêu cầu, `Content-Type: application/json`, body 25 B đúng template; commit SUCCESS, ActiveHttp tăng 1 rồi giảm lại khi tắt slot; Url `https://` bị từ chối mã 8.

[CHƯA XÁC MINH] trên board: giá trị HttpStatus/Busy/Done/Error, PUT, JSON, Raw, Event, host là tên miền (DNS), timeout, lỗi kết nối.

## 8. Lưu Flash

Slot HTTP đi cùng đường với Pub [ĐỌC `SPLC_Flash_Layout_New.md` mục 3.1]:

- **Config, section Outbound (cờ `0x80`, 2.056 B):** `payload_seq` 4 B, `payload_crc32` 4 B, 16 × 128 B. Slot k chiếm byte `8 + 128·k`; 128 B này là đúng thanh ghi `+0..+63` trên dây.
- **Payload (8.192 B, 16 × 512 B, không header):** slot k chiếm byte `512·k..512·k+511`, là thanh ghi `+64..+319`. Byte offset trong Payload của slot = `(reg − 64) × 2`.
- Url `+32..+95` vắt qua ranh: ký tự 0..63 (`+32..+63`) nằm ở Config, ký tự 64..127 (`+64..+95`) nằm ở Payload byte 0..63. CustomHeaders (`+96..+159`) ở Payload byte 64..191, CustomTemplate (`+160..+223`) ở byte 192..319, Fields (`+224..+319`) ở byte 320..511. Firmware ghép khi export, tách khi import; App không thấy. [SUY LUẬN từ phép tính offset]
- `payload_crc32` = CRC-32/ISO-HDLC, dùng lại `plc_secure_crc32()` [CHỐT 11/12/2026; ĐỌC hàm trong `plc_secure_block.h`].
- Khi boot, Payload không khớp `payload_crc32` thì **mọi slot Outbound bị tắt** (cả Pub và HTTP): không bao giờ chạy một slot với dữ liệu của slot khác [ĐỌC hành vi tương tự ở `plc_payload_flash.h`].
- Chuỗi ghi: Payload (chỉ khi đổi) → Rule → Config, header ghi sau cùng; `deploy_id` của Config bằng `seq_num` của Rule [ĐỌC `plc_rule_flash.c`, `plc_config_flash.h`]. Cả commit truyền thông lẫn commit Rule đều gọi `plc_rule_flash_save()`, mỗi lần ghi trọn bộ từ cấu hình đang chạy, nên không có trạng thái lưu "Config của commit cũ, Rule của commit mới" [ĐỌC `plc_modbus_cfg.c`, `plc_mqtt.h`].
- Layout cũ (v2.1, Pub 8 slot, CRC-16 và header 16 B trong Payload) bị từ chối; board lên v2.2 phải Deploy lại, không migrate [CHỐT].

## 9. Commit và mã lỗi (`0x38E0..0x38E5`)

| Offset | Nội dung |
|---|---|
| `+0` | ghi `0xA5A5` để commit (đọc về 0) |
| `+1` | Status: 0 IDLE, 1 VERIFYING, 2 SUCCESS, 3 ERROR |
| `+2` | mã lỗi |
| `+3` | ActivePub (0..16) |
| `+4` | ActiveSub (0..8) |
| `+5` | ActiveHttp (0..16), chỉ đếm BlockKind = 1 |

| Mã | Tên | Ý nghĩa |
|---|---|---|
| 0 | NONE | không lỗi |
| 1 | TOPIC_EMPTY | slot Enabled nhưng topic rỗng |
| 2 | BROKER_INVALID | Broker hoặc Will bị từ chối |
| 3 | JSON_SYNTAX | template Pub hoặc Key/Custom HTTP sai cú pháp/token |
| 4 | TOO_LONG | body trường hợp xấu nhất vượt giới hạn |
| 5 | RESERVED_NONZERO | thanh ghi dành riêng khác 0 |
| 6 | INVALID_FIELD | trường khác ngoài miền giá trị |
| 7 | FLASH | đã áp dụng và đang chạy, nhưng lưu Flash lỗi |
| 8 | URL_INVALID | Url slot HTTP sai hoặc rỗng |

[ĐỌC] mã 0..8 trong `splc_mqtt_wire.h`; mã 8 [CHỐT]. Địa chỉ commit cũ 0x2EE0 chuyển sang 0x38E0 [CHỐT].

**Mã 7** [CHỐT 11/12/2026, chủ dự án chọn phương án A]: Status giữ SUCCESS, mã lỗi = 7. App bắt buộc đọc `+2` sau mỗi commit và hiện lỗi nổi bật: "chưa lưu được Flash, sẽ mất khi khởi động lại". Cùng quy ước với commit Rule `0xA000`.

## 10. Cờ capability và WireProfile

- `0x0A08` bit 11 FLOAT32 (`0x0800`), bit 12 HTTP_CLIENT (`0x1000`), bit 13 TRANSPARENT_STREAM (`0x2000`) [CHỐT]. RFC 09/12 ghi HTTP_CLIENT = bit 11 là sai.
- Bit 12 khai khi host đã đăng ký `splc_http_register()`. [ĐỀ XUẤT]. App bật giao diện HTTP theo bit 12; WireProfile >= 3 chỉ dùng để chọn bản đồ phương án A [CHỐT, App xác nhận 11/12/2026].
- WireProfile = 3 tại `0x0020` (DEVICE_RESOURCE_INFO[0]): chỉ báo sau cùng, khi Pub 16 slot, Broker tách, Sub ở Config và Commit V3 đã chạy đủ. `board_wifi_io.c` báo `SPLC_WIRE_PROFILE_V3`, ba board còn lại V2 [ĐỌC].
- Đo trên board wifi-io: WireProfile = 3, capability `0x00011FB3` (bit 12 = 1, bit 13 = 0) [ĐO 11/12/2026].
- Vùng `0x1640..0x16BF` không có trên wifi-io: ghi vào bị exception `0x02` [ĐO log MCU và App]. App chỉ nên ghi vùng này khi MCU khai capability tương ứng [ĐỀ XUẤT, chưa chốt].

## 11. Giai đoạn 2 (HTTPS): điều kiện mở

| Việc | Trạng thái |
|---|---|
| Module ST67 có sẵn CA bundle không | [CHƯA XÁC MINH] (không thấy trong driver) |
| Số socket còn lại cho HTTP (tối đa 5; Modbus TCP chiếm tối đa 2, MQTT chiếm ít nhất 1) | [CHƯA XÁC MINH], chưa đếm chính xác |
| Thời gian chặn của kết nối + bắt tay TLS đồng bộ (timeout AT 6000 ms) | [SUY LUẬN] có thể chặn vòng lặp vài giây; chưa đo |
| Đẩy chứng chỉ từ sector Cert sang module khi mở HTTPS | [ĐỌC driver ST67]; chưa đọc nơi MQTT làm việc này |
| Thứ tự ưu tiên khi vừa có Root CA nội bộ vừa dùng CA bundle | [CHỐT] bit 7 CaSource; một lần bắt tay một nguồn, không thử rồi fallback |

Việc mở HTTPS ở splc là bỏ các điều kiện từ chối `https://`, UseMtls và CaSource trong `plc_http.c`; không đổi layout hay Flash.

## 12. Ảnh hưởng RAM và Flash (ước lượng, chưa đo)

- RAM thêm 10.240 B khi `s_tel` và `s_tel_draft` lên 16 slot [CHỐT chấp nhận 11/12/2026; ĐỌC kích thước mảng]. Cộng khoảng 1 KB cho trạng thái HTTP và buffer body 512 B [SUY LUẬN].
- Flash splc cho phần HTTP và phần sửa kèm theo: khoảng 4..6 KB trong 25.972 B còn lại [SUY LUẬN, chưa build]. Phần Flash của host ở ngoài tài liệu này.

## 13. Việc còn mở

1. Chờ App xác nhận: không dùng `;` để phân tách CustomHeaders (mục 5).
2. Đo trên board các điểm [CHƯA XÁC MINH] ở mục 7; đo Flash/RAM của bản đang chạy.
3. Chờ App phản hồi về vùng `0x1640..0x16BF` (mục 10).
4. Cập nhật `SPLC_REGISTER_SYSTEM_FIRMWARE.md`, `SPLC_Flash_Layout_New.md`, `SPLC_PAYLOAD_STORAGE_DESIGN.md` theo các quyết định ngày 11/12/2026 (danh sách trong phản hồi phiên làm việc).