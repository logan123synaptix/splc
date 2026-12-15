# SimplePLC — Layout khối HTTP_CLIENT (slot Outbound BlockKind = 1)

Trạng thái: **giai đoạn 1 đã chạy trên board wifi-io, 11/12/2026, với layout cũ (mục 14): board gửi POST `http://` tới server trong LAN [ĐO, `test/test_http_live.py` qua COM, TOTAL FAIL = 0]. Từ 14/12/2026, mục 3 đến 9 mô tả layout MỚI (body 512 B); ** Phạm vi tài liệu: phần **splc** (thư viện `simple_plc/`). Chi tiết truyền tải mạng (socket, TLS, driver ST67) thuộc host.

Nhãn: [ĐỌC] đã đọc trong code/tài liệu; [ĐO] đã đo; [SUY LUẬN]; [ĐỀ XUẤT]; [CHỐT] chủ dự án hoặc App đã chốt; [CHƯA XÁC MINH]. Mục chờ App xác nhận vẫn là [ĐỀ XUẤT], chưa phải [CHỐT]. Với layout mới 14/12/2026: chủ dự án đã chốt; App đã xác nhận bằng văn bản ngày 14/12/2026 (bỏ bảng 8 Fields và Raw, mã PayloadMode theo Pub, vị trí bit 4..5 và chỉ nhận mã 2, bảng offset `+6..+63`, Url 79, Headers ở `0x3900..0x3BFF` commit chung `0x38E0`, quy ước Content-Type, cách tính `{vals}` và bỏ `{unit}`), ghi [CHỐT, App xác nhận 14/12/2026]. Điểm `TagCount = 0` (mục 3) do chủ dự án chốt cùng ngày, App chưa phản hồi: [CHỐT, chủ dự án; chờ App]. Việc không dùng `;` để tách Headers (mục 5) vẫn chờ App.

Nguồn: `SPLC_REGISTER_SYSTEM_FIRMWARE.md` (mục 2, 3), `SPLC_Flash_Layout_New.md` (mục 3.1), `SPLC_PAYLOAD_STORAGE_DESIGN.md`, `plc_mqtt.h`, `splc_mqtt_wire.h`, `plc_mqtt_tls.h`, `plc_config_flash.h`, `plc_payload_flash.h`, `plc_rule_flash.c`, hai thư phản hồi của team App ngày 11/12/2026, thư App về bố cục HTTP mới ngày 14/12/2026 (không lưu trong repo), các quyết định của chủ dự án ngày 14/12/2026. Mục 3.3 của `SPLC_REGISTER_SYSTEM_FIRMWARE.md` và mục 3.1 của `SPLC_Flash_Layout_New.md` đã cập nhật theo layout mới ngày 14/12/2026.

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
- Phân tích theo `BlockKind`: ngoài `+0` và `+18..+63`, slot HTTP mới dùng cùng cấu trúc `+6..+17` và cùng giá trị mã PayloadMode với Pub (mục 3, 4). Vị trí bit PayloadMode vẫn khác nhau (HTTP bit 4..5, Pub bit 6..7) [ĐỌC code hiện tại; CHỐT 14/12/2026].

## 3. Layout 320 thanh ghi của slot HTTP [CHỐT 14/12/2026, chủ dự án; App xác nhận 14/12/2026]

| Offset | Reg | Trường | Ghi chú |
|---|---:|---|---|
| `+0` | 1 | ControlFlags | mục 4 |
| `+1` | 1 | HttpTrigTagIndex | tag kích hoạt; `0xFFFF` = không dùng |
| `+2` | 1 | PeriodicIntervalSec | 1..65535, dùng khi Cyclic |
| `+3` | 1 | TimeoutSec | 1..30 |
| `+4` | 1 | HttpBusyTagIndex | `0xFFFF` = không dùng |
| `+5` | 1 | HttpStatusTagIndex | mã HTTP thật; 0 khi lỗi DNS/TLS/timeout/kết nối |
| `+6` | 1 | TagCount | **0..8**; số tag dùng trong CustomTemplate; 0 = webhook tĩnh, template không có token giá trị tag [CHỐT 14/12/2026, chủ dự án; chờ App]. MQTT Pub vẫn 1..8 đến V4 |
| `+7..+14` | 8 | TagIndices[8] | `0xFFFF` nếu không dùng (cả 8 ô khi TagCount = 0); `{val1}..{val8}` theo thứ tự |
| `+15` | 1 | HttpDoneTagIndex | `0xFFFF` = không dùng |
| `+16` | 1 | HttpErrorTagIndex | `0xFFFF` = không dùng |
| `+17` | 1 | TagDecimals | như Pub; App ghi 0 [ĐỀ XUẤT: HTTP đi theo hành vi của Pub; chưa đọc cách Pub dùng] |
| `+18..+23` | 6 | dành riêng | phải 0 |
| `+24..+63` | 40 | Url | 79 byte + NUL (đúng 80 B), liền một khối |
| `+64..+319` | 256 | CustomTemplate | 512 byte, không cần NUL khi đầy |

Đã bỏ so với layout cũ: bảng Fields (8 × 12), Unit, DataTagIndex, chế độ Raw, CustomHeaders trong slot. CustomHeaders chuyển sang cửa sổ riêng (mục 3.1). Slot vẫn 320 thanh ghi; `+64..+319` là đúng 512 B sector Payload của slot (mục 8).

Chuỗi: hai ký tự mỗi thanh ghi, ký tự đầu ở byte cao. Url: 79 ký tự + NUL, thanh ghi cuối luôn kết thúc NUL. Headers: 95 ký tự + NUL. CustomTemplate: 512 ký tự, đủ 512 thì không có NUL. Không che token khi Upload ngược [CHỐT 11/12/2026].

### 3.1 Cửa sổ Headers

| Mục | Giá trị |
|---|---|
| Địa chỉ slot k | `0x3900 + 0x30 × k`, k = 0..15 |
| Cỡ mỗi slot | 48 thanh ghi = 95 byte + NUL (96 B) |
| Toàn cửa sổ | `0x3900..0x3BFF` (768 thanh ghi); ví dụ slot 2: `0x3960..0x398F` |
| Nội dung | các dòng `Name: Value`, xem mục 5 |

- [ĐỌC bảng block của `plc_modbus_cfg.c`] không có dòng nào giữa `0x38E5` và `0x9000`, và không file firmware nào (trừ `libs/`) dùng `0x3900..0x3BFF`.
- [ĐỌC] Thêm cửa sổ cần ba thứ giống các cửa sổ MQTT: một dòng trong bảng block (đọc), một nhánh ghi riêng trong `cb_write_multiple_registers`, và `_Static_assert` vị trí.
- Ghi vào cửa sổ đi vào draft và áp dụng ở commit `0x38E0` cùng các khối MQTT; Upload đọc lại từ cửa sổ này [ĐỀ XUẤT; chưa đọc `plc_mqtt.c`].
- Cửa sổ Headers của slot có BlockKind = 0 (Pub) hoặc slot tắt: giá trị khác 0 bị bỏ qua hay trả mã 5 [CHƯA CHỐT].
- Cửa sổ này đi qua secure link FC `0x64` được không [CHƯA XÁC MINH; cần thử trên board].

## 4. ControlFlags (`+0`)

| Bit | Trường | Giá trị |
|---|---|---|
| 0 | Enabled | 0 tắt, 1 bật |
| 1..2 | Method | 1 POST, 2 PUT; 0 và 3 dự phòng |
| 3 | TriggerMode | 0 Event, 1 Cyclic |
| 4..5 | PayloadMode | 2 Custom; 0 (JSON) và 1 (Raw) dự phòng, bị từ chối; 3 dự phòng |
| 6 | UseMtls | giai đoạn 1: phải 0 |
| 7 | CaSource | 0: Root CA ở khối TLS nếu đã nạp, chưa nạp thì CA bundle của module; 1: chỉ CA bundle; giai đoạn 1: phải 0 |
| 8..10 | BlockKind | 1 |
| 11..15 | dành riêng | phải 0 |

[CHỐT 14/12/2026] Giá trị mã PayloadMode theo Pub (0 JSON, 1 Raw, 2 Custom), App xác nhận. HTTP chỉ nhận 2; chủ dự án chốt chỉ nhận một mã để ít phải test và không có nghĩa mơ hồ. **Vị trí bit không đổi** (bit 4..5): bit 6..7 của HTTP là UseMtls và CaSource, còn Pub đặt PayloadMode ở bit 6..7 [ĐỌC code]. Bit 8..10 là BlockKind dùng chung cả hai loại slot [ĐỌC `splc_mqtt_wire.h`]; bit 11..15 vẫn dự phòng.

[CHỐT] layout bit khác theo App (10/12/2026); ngữ nghĩa bit 7 do chủ dự án chốt, App đồng ý nguyên tắc một lần bắt tay một nguồn CA, đang giữ bit 7 = 0 và chưa mở UI (thư 11/12/2026). Bit 7 chỉ có tác dụng khi HTTPS mở (giai đoạn 2).

## 5. Kiểm tra khi commit (khi Enabled = 1)

Mã lỗi theo bảng ở mục 9. Dòng nào không ghi nhãn là [ĐỀ XUẤT]. Ba dòng UseMtls, CaSource, `https://` là [CHỐT, App xác nhận 11/12/2026]. Các dòng mới 14/12/2026 theo quyết định ở mục 3 và 4, chờ App.

| Điều kiện | Mã |
|---|---|
| BlockKind 2..7 | 6 |
| bit 11..15 ≠ 0 | 6 |
| Method ∉ {1, 2} | 6 |
| PayloadMode ≠ 2 (gồm 0, 1, 3) | 6 |
| UseMtls = 1 (giai đoạn 1) | 6 |
| CaSource = 1 (giai đoạn 1) | 6 |
| TimeoutSec ∉ 1..30 | 6 |
| Cyclic và PeriodicIntervalSec = 0 | 6 |
| `+18..+23` ≠ 0 | 5 |
| TagCount ∉ 0..8 (HTTP; Pub giữ 1..8) | 6 |
| TagIndices[i] với i < TagCount: chỉ số ≥ `MAX_TAGS` | 6 [ĐỌC kiểm của Pub trong `plc_mqtt.c`; HTTP đi theo Pub] |
| TagIndices từ TagCount trở đi khác `0xFFFF` (gồm cả 8 ô khi TagCount = 0) | 6 [ĐỌC kiểm của Pub: `INVALID_FIELD`] |
| Custom: template sai cú pháp hoặc có token lạ (kể cả `{unit}`) | 3 |
| Custom: body trường hợp xấu nhất sau khi thay token > 512 B | 4 |
| Headers: dòng không trống mà thiếu `:`, Name rỗng, hoặc có ký tự điều khiển khác `\r` `\n` | 6 |
| Headers: không có NUL cuối | 6 |
| Url rỗng, không có NUL cuối, không bắt đầu `http://`, host rỗng, port ngoài 1..65535 | 8 |
| Url bắt đầu `https://` (giai đoạn 1) | 8 |

[ĐỌC `plc_http.c`] Commit slot HTTP kiểm các tag Trig/Busy/Status/Done/Error bằng `opt_tag_ok()`; sai thì trả mã 6.

Template HTTP dùng chung bộ token và hàm kiểm với Pub [CHỐT, App xác nhận 11/12/2026]. Độ dài tối đa mỗi token theo firmware [ĐỌC phía MQTT]: `{val}` 12, `{ts}` 10, `{device}` 32, `{tag}` 5; `{vals}` = số tag × 12 + (số tag − 1), tối đa 103 khi 8 tag, và 0 khi TagCount = 0 (công thức cho −1 nên phải xử lý riêng); `{unit}` không hỗ trợ. App xác nhận 14/12/2026 sẽ chỉnh bộ đếm độ dài dùng chung HTTP và Pub theo công thức này và bỏ `{unit}`; trường hợp 0 tag gửi App cùng tin về TagCount, chờ App.

**Định dạng Headers:** các cặp `Name: Value`, phân tách bằng `\n` hoặc `\r\n`; bỏ dòng trống, tách tại `:` đầu tiên, cắt khoảng trắng hai đầu Name và Value [CHỐT, App xác nhận 11/12/2026]. App cho phép Firmware hỗ trợ thêm `;`; Firmware **không** tách theo `;` vì giá trị header có thể chứa `;` (ví dụ `application/json; charset=utf-8`) [ĐỀ XUẤT].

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
| Số thập phân của tag | theo TagDecimals như Pub; số nguyên không có phần thập phân | [ĐỀ XUẤT; chưa đọc cách Pub dùng `+17`] |
| Retry | không retry ngầm | [CHỐT] |
| Chuyển hướng 3xx | không tự theo; mã 3xx ghi nguyên vào HttpStatus | [CHỐT, App 11/12] |
| Content-Type | Firmware thêm `Content-Type: application/json` khi Headers không có dòng Content-Type nào; có thì dùng nguyên dòng đó, không thêm | [CHỐT 14/12/2026, App xác nhận 14/12/2026] |
| Dòng `Content-Type:` có mặt nhưng giá trị rỗng | tính là đã có: firmware gửi nguyên dòng rỗng đó, không tự thêm [ĐỌC `build_headers()`, chưa chạy thử] | [CHỐT] |
| Quy ước ghi Content-Type của App | để mặc định `application/json` hoặc để trống thì App **không** ghi dòng này xuống; chỉ ghi khi người dùng chọn loại khác. Upload thấy Headers không có dòng này thì App hiện mặc định `application/json`; App chặn ở giao diện dòng `Content-Type:` có giá trị rỗng | [CHỐT, App xác nhận 14/12/2026] |
| Body | CustomTemplate đã thay token; tối đa 512 B sau khi thay | [CHỐT 14/12/2026] |
| TagCount = 0 | không có giá trị tag để thay; gửi theo Trig/Cyclic như thường; body là template nguyên văn | [CHỐT 14/12/2026, chủ dự án; chờ App; chưa chạy thử] |
| Chế độ JSON tự động, Raw | không có; Fields và Raw đã bỏ | [CHỐT 14/12/2026] |
| Url | `http://host[:port]/path?query`, tối đa 79 ký tự; host là tên miền hoặc IPv4; không IPv6 | [CHỐT, App 11/12; độ dài 14/12/2026, App xác nhận 14/12/2026] |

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
    const char *url;          /* NUL-terminated, tối đa 79 ký tự */
    const char *headers;      /* NUL-terminated, có thể rỗng, đã chuẩn hóa, tối đa 95 ký tự nhập */
    const char *body;         /* NUL-terminated, từ CustomTemplate, tối đa 512 byte */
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

**Host wifi-io:** `SynaptixSDK/services/http/sx_http.c`, máy trạng thái non-OS (RESOLVE, CONNECT, SEND, RECV, CLOSING), chỉ `http://`, đọc 12 byte đầu của phản hồi để lấy mã trạng thái [ĐỌC].

Đã đo trên board với layout cũ [ĐO 11/12/2026]: POST tới IPv4 trong LAN, chế độ Custom, Cyclic 5 s; server nhận 2 yêu cầu, `Content-Type: application/json`, body 25 B đúng template; commit SUCCESS, ActiveHttp tăng 1 rồi giảm lại khi tắt slot; Url `https://` bị từ chối mã 8.

[CHƯA XÁC MINH] trên board: giá trị HttpStatus/Busy/Done/Error, PUT, Event, host là tên miền (DNS), timeout, lỗi kết nối; layout mới 14/12/2026 chưa chạy trên board. Kích thước buffer url, headers, body bên host (`sx_http`, `splc_port`) so với 79, 95, 512 chưa đối chiếu.

## 8. Lưu Flash

Slot HTTP đi cùng đường với Pub [ĐỌC `SPLC_Flash_Layout_New.md` mục 3.1], cộng một section Config mới cho Headers:

- **Config, section Outbound (cờ `0x80`, 2.056 B):** `payload_seq` 4 B, `payload_crc32` 4 B, 16 × 128 B. Slot k chiếm byte `8 + 128·k`; 128 B này là đúng thanh ghi `+0..+63` trên dây, nên Url (`+24..+63`) nằm **trọn trong Config** và không còn vắt qua ranh Payload [CHỐT 14/12/2026].
- **Config, section Headers (mới, cờ `0x0200`, 1.536 B):** 16 × 96 B; slot k chiếm byte `96·k` của section, là cửa sổ `0x3900 + 0x30·k` trên dây. Có hàm export/import và `_Static_assert` kích thước riêng; cập nhật `KNOWN_BITS` và tổng tối đa. Vị trí section trong bản ghi chưa chốt [CHỐT mục riêng, chủ dự án 14/12/2026].
- **Payload (8.192 B, 16 × 512 B, không header):** slot k chiếm byte `512·k..512·k+511`, là CustomTemplate (`+64..+319`). Byte offset trong Payload của slot = `(reg − 64) × 2`. Không còn Url, Headers hay Fields trong Payload.
- **Dung lượng Config [SUY LUẬN, tính từ macro đã đọc, chưa đo, chưa cộng phần đầu mục nếu có]:** wifi-io 5.130 B + 1.536 B = 6.666 B, còn 1.526 B trong 8.192 B; bật hết (có Zigbee) 5.194 B + 1.536 B = 6.730 B, còn 1.462 B.
- `ver` của bản ghi Config tăng 2 lên 3 [CHỐT 14/12/2026]. Bản ghi có `ver` lạ bị từ chối toàn bộ; board đã nạp khóa/cấu hình cũ mất Wi-Fi, broker và Modbus cho đến khi Deploy lại qua đường cục bộ [CHỐT, chủ dự án chấp nhận; không viết code chuyển đổi].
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
| 3 | JSON_SYNTAX | template Pub hoặc Custom HTTP sai cú pháp/token |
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
- Layout HTTP mới 14/12/2026 **không thêm bit capability và không đổi WireProfile** (vẫn 3) [CHỐT, chủ dự án: App và firmware luôn đi cùng phiên bản]. Rủi ro khi hai bên lệch phiên bản [SUY LUẬN]: App mới ghi `0x3900` vào firmware cũ thì nhận exception `0x02` (địa chỉ không có trong bảng block [ĐỌC]); nhưng App mới ghi `+64..+319` vào firmware cũ thì firmware cũ hiểu theo layout cũ và không báo lỗi.
- WireProfile = 3 tại `0x0020` (DEVICE_RESOURCE_INFO[0]): chỉ báo sau cùng, khi Pub 16 slot, Broker tách, Sub ở Config và Commit V3 đã chạy đủ. `board_wifi_io.c` báo `SPLC_WIRE_PROFILE_V3`, ba board còn lại V2 [ĐỌC].
- Đo trên board wifi-io: WireProfile = 3, capability `0x00011FB3` (bit 12 = 1, bit 13 = 0) [ĐO 11/12/2026].
- Vùng `0x1640..0x16BF` không có trên wifi-io: ghi vào bị exception `0x02` [ĐO log MCU và App]. App chỉ nên ghi vùng này khi MCU khai capability tương ứng [ĐỀ XUẤT, chưa chốt].

## 11. Giai đoạn 2 (HTTPS): điều kiện mở

| Việc | Trạng thái |
|---|---|
| Module ST67 có sẵn CA bundle không | [CHƯA XÁC MINH] (không thấy trong driver) |
| Số socket còn lại cho HTTP (tối đa 5 link; trừ 1 listener Modbus, 1 MQTT, 2 TCP Client giữ mở) | [ĐO 15/12/2026, mỗi điều kiện một lần, một board] 5 − 1 − 1 − 2 = 1 link. Chưa đo lặp lại, chưa đo khi có client Modbus nối vào. Xem `SPLC_LAYOUT_TCP_CLIENT.md` mục 6 |
| Thời gian chặn của kết nối + bắt tay TLS đồng bộ (timeout AT 6000 ms) | [SUY LUẬN] có thể chặn vòng lặp vài giây; chưa đo |
| Đẩy chứng chỉ từ sector Cert sang module khi mở HTTPS | [ĐỌC driver ST67]; chưa đọc nơi MQTT làm việc này |
| Thứ tự ưu tiên khi vừa có Root CA nội bộ vừa dùng CA bundle | [CHỐT] bit 7 CaSource; một lần bắt tay một nguồn, không thử rồi fallback |

Việc mở HTTPS ở splc là bỏ các điều kiện từ chối `https://`, UseMtls và CaSource trong `plc_http.c`; không đổi layout hay Flash.

## 12. Ảnh hưởng RAM và Flash (ước lượng, chưa đo)

- RAM thêm 10.240 B khi `s_tel` và `s_tel_draft` lên 16 slot [CHỐT chấp nhận 11/12/2026; ĐỌC kích thước mảng]. Cộng khoảng 1 KB cho trạng thái HTTP và buffer body 512 B [SUY LUẬN].
- Layout mới 14/12/2026 [SUY LUẬN, chưa đo]: RAM thêm khoảng 3.072 B cho Headers (16 × 96 B × 2 bản RUNNING và nháp), cộng buffer tĩnh 513 B cho template khi kiểm và render nếu thay hai mảng `char[STR_BYTES]` trên stack (non_os, không RTOS) [ĐỀ XUẤT, sẽ kiểm khi sửa code]. Flash Config thêm 1.536 B (mục 8).
- Flash splc cho phần HTTP và phần sửa kèm theo: khoảng 4..6 KB trong 25.972 B còn lại [SUY LUẬN, chưa build]. Phần Flash của host ở ngoài tài liệu này.

## 13. Việc còn mở

1. App đã xác nhận layout mới 14/12/2026 (xem đầu tài liệu). Còn chờ App: `TagCount = 0` (mục 3) và không dùng `;` để phân tách Headers (mục 5). Vùng địa chỉ TCP Client: App chốt 15/12/2026: `0x3C00..0x3D9F` (stride 208), không trùng `0x3900..0x3BFF`, chi tiết ở `SPLC_LAYOUT_TCP_CLIENT.md` [ĐỀ XUẤT, chờ App].
2. Đọc `plc_mqtt.c` và `plc_modbus_cfg.c` để chốt luồng nháp/commit/export/import của Headers; cách kiểm TagIndices ngoài TagCount và cách Pub dùng TagDecimals (mục 3, 5).
3. Quyết định: Headers của slot Pub hoặc slot tắt khác 0 thì bỏ qua hay mã 5 (mục 3.1).
4. Thử trên board: cửa sổ Headers qua secure link FC `0x64`; các điểm [CHƯA XÁC MINH] ở mục 7; đo Flash/RAM của bản đang chạy.
5. Chờ App phản hồi về vùng `0x1640..0x16BF` (mục 10).
6. Đã cập nhật theo layout mới: `SPLC_REGISTER_SYSTEM_FIRMWARE.md` (mục 3.3), `SPLC_Flash_Layout_New.md` (mục 3.1), `SPLC_PAYLOAD_STORAGE_DESIGN.md`, `SPLC_CONFIG_BLOCK.md` mục 10.
7. Sau khi sửa code: chép giống hệt sang `SynaptixSDK/libs/simple_plc/`, sửa `test/test_http_post.py` và `test/test_mqtt_v3_host.py`.

## 14. Phụ lục: layout cũ (đến 13/12/2026, code `75df1a1`)

| Offset | Nội dung cũ |
|---|---|
| `+6` | FieldCount (0..8) |
| `+7..+14` | không dùng (`0xFFFF` hoặc 0) |
| `+17` | DataTagIndex (Raw, Custom) |
| `+18..+31` | dành riêng, phải 0 |
| `+32..+95` | Url, 127 byte + NUL (nửa đầu ở Config, nửa sau ở Payload) |
| `+96..+159` | CustomHeaders, 127 byte + NUL |
| `+160..+223` | CustomTemplate, 127 byte + NUL |
| `+224..+319` | Fields[0..7], mỗi Field 12 thanh ghi: Key 16 B, Unit 6 B, TagIndex 1 thanh ghi |

PayloadMode cũ: 0 JSON (bảng Fields), 1 Custom, 2 Raw. Content-Type cũ: `text/plain` cho Raw, `application/json` còn lại. Chỉ để đối chiếu khi chuyển đổi.