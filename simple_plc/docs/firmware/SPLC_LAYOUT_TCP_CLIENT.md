# SPLC – Khối TCP Client (BlockKind mới, V4)

Trạng thái: **thư viện phía PLC đã có code (Bước 2-3), phía host (mạng) chưa có code (Bước 4).** Chưa build ARM, chưa chạy trên chip. Cập nhật 16/12/2026. Căn cứ: `splc` main `ccf38cc` (code TCP nằm trong `b8e04a8` và `ccf38cc`) cộng các sửa 16/12 chưa commit (mục 8), `mesh_wf` non_os `ce6e72a`, `paa_bot` main `fb9fd1b`.
Nhãn: [ĐỌC] lấy từ code/macro; [ĐO] đo/chạy được; [SUY LUẬN]; [ĐỀ XUẤT]; [CHỐT] chủ dự án hoặc App chốt; [CHƯA XÁC MINH].
Spec V4 chỉ viết sau khi App chốt các câu ở mục 7. Khối này nối sau `splc_config_block.h` 5a (file này chưa có trên main).

## 1. Yêu cầu từ App (tóm tắt)
- Giữ kết nối mở lâu: Connect, Heartbeat PING, Registration OnConnect. Tối đa **2 block** đồng thời.
- Trường mỗi block: ControlFlags (Enable, Trigger Event/Cyclic, Registration None/OnConnect, Payload Custom), interval_sec, reconnect_delay_sec, heartbeat_interval_sec, RemoteHost (63 ký tự = 32 thanh ghi), RemotePort (1), HeartbeatPayload (15 ký tự = 8 thanh ghi), RegistrationPayload (31 ký tự = 16 thanh ghi), trig_tag, conn_tag, busy_tag, done_tag, error_tag, tag_count 0..8, tag_indices[8].
- Phần cố định 80 thanh ghi mỗi slot (ước ban đầu ~72 là sai).
- Lỗi: báo qua tag (Conn = 0, Err = 1), nối lại theo reconnect_delay_sec hoặc xung mới, không làm chậm chu kỳ quét PLC.

## 2. Độ dài template và Flash [CHỐT, App 15/12/2026]
**255 ký tự** (+ NUL = 256 B = 128 thanh ghi). Một slot = 80 + 128 = **208 thanh ghi (416 B)**.

Tính Flash [ĐỌC macro `splc_flash_define.h`]:
- Sector Config 8.192 B (`SPLC_FLASH_SECTOR_SIZE`), `SPLC_FLASH_STORE_CONFIG_NUM` = 1.
- Phần TCP trong Config: bit `SPLC_CONFIG_FLASH_BIT_TCP` = `0x0400`, `SPLC_CONFIG_FLASH_TCP_SIZE` = 832 B (2 × 208 × 2 B). Chỉ build có `SPLC_TCP_ENABLE=1` mới ghi; build không có TCP đọc thấy bit này thì bước qua.
- `SPLC_CONFIG_FLASH_RECORD_MAX_SIZE`: 6.730 B khi tắt TCP (bật hết các khối khác, gồm Headers 1.536 B); **7.562 B khi bật TCP**. Dư 8.192 − 7.562 = **630 B**.
- [CHƯA XÁC MINH] `splcopts.h` của mesh_wf không đặt cờ Zigbee; nếu tắt thì dư thêm 64 B.

| Template | Mỗi slot | 2 slot | Dư trong Config |
|---|---|---|---|
| 512 (không chọn) | 656 B | 1.312 B | 150 B |
| **255 (chọn)** | 416 B | 832 B | **630 B** |

Chỗ lưu template [ĐỌC]: template Pub/HTTP nằm ở sector Payload (16 slot × 512 B, đầy). Khối TCP lưu template **trong Config**, không dùng slot Payload.

## 3. Vùng địa chỉ [CHỐT, App 15/12/2026; firmware đã làm]
- `0x3C00 + 0xD0 × k` (stride 208), k = 0..1: slot 0 `0x3C00..0x3CCF`, slot 1 `0x3CD0..0x3D9F`.
- [ĐỌC] `plc_modbus_cfg.c` có dòng bảng `0x3C00..0x3D9F` chỉ khi `SPLC_TCP_ENABLE=1`. Đọc trả về block **đang chạy**; ghi FC16/FC06 đi vào **bản nháp**, kiểm tra ở COMMIT `0x38E0`. Ghi trong vùng luôn ACK; chỉ yêu cầu vượt `0x3D9F` bị exception `0x02`.
- Không trùng Headers (`0x3900..0x3BFF`). `0x0A40..0x0AA3` và `0x1640..0x16BF` chỉ có trong docs, không liên quan.
- Layout động V4 (một dòng bảng, stride theo template lúc biên dịch): chưa làm, thuộc spec V4.

## 4. Giới hạn payload
- [ĐỌC] MQTT: template trên dây 512 ký tự (256 thanh ghi, không có NUL). `SPLC_MQTT_PAYLOAD_MAX`: mặc định **256** trong `splc_opt.h` (hợp lệ 128..512); `splcopts.h` của mesh_wf đặt 512U. Comment `plc_mqtt.c:179` ("513 = 512 chars + NUL") lỗi thời so với mặc định 256.
- [ĐỌC] `sx_http.c`: `TX_MAX` 1280 B, `HOST_MAX` 127. TCP thô không có phần bọc HTTP; `RemoteHost` 63 ký tự không lệch.
- [CHỐT] Template TCP tối đa **255 ký tự + NUL**; payload sau khi thay giá trị tối đa 255 B (đệm 256 B). Bung xấu nhất > 255 B: COMMIT bị từ chối mã 4.

## 5. Hành vi
### 5a. Thư viện `plc_tcp_client` [ĐỌC code; test host ALL PASS]
- `plc_tcp_client_scan(now_ms)` chạy mỗi chu kỳ PLC, gọi sau `plc_http_scan` trong `plc_engine.c`. Chỉ lo **dữ liệu**: trigger, payload từ template (dùng chung `splc_mqtt_fmt_custom` / `check_template`), tag `conn` / `busy` (mức), `done` / `error` (xung 1 chu kỳ).
- Slot hoạt động khi Enable = 1, **không xét Active Count** (`slot_active`) [CHỐT, App 16/12/2026]. Chỉ bật khối 1 thì khối 1 vẫn chạy.
- Event: cạnh lên của `trig_tag`. Mất kết nối: không gửi, xung lỗi, đánh thức host một lần (`splc_tcp_take_wake`).
- **`reconnect_delay_sec` = 0** [CHỐT, App 16/12/2026; ĐO test host]: không có timer nối lại, host chỉ nối khi `splc_tcp_take_wake` trả true, mỗi wake một lần thử, không tự thử lại. Ba nguồn wake: xung Trig của Event khi mất kết nối; mỗi tick Cyclic khi mất kết nối (tick đó không gửi dữ liệu, có xung Err 1 chu kỳ); một lần sau COMMIT/khởi động nếu khối có Registration OnConnect hoặc `heartbeat_interval_sec` > 0 (không xung Err). Khối chỉ có Event thì chờ xung Trig đầu. Nối lỗi lần đầu: Event chờ Trig tiếp, Cyclic chờ tick tiếp.
- Cyclic: mỗi `interval_sec` khi `trig_tag` bật. COMMIT từ chối `interval_sec` = 0 (mã 6, mục 8); lúc quét vẫn nâng 0 lên 1 s như lớp phòng thủ. Mất kết nối với `reconnect_delay_sec` > 0: dừng, nối lại gửi ngay (host có timer riêng). Với delay = 0: xem dòng trên.
- Template rỗng: không gửi, xung lỗi.
- Backstop `PLC_TCP_BACKSTOP_SEC` = 20 s: host không trả kết quả thì thư viện kết thúc như lỗi (Busy = 0, xung lỗi). Hạn giờ từng bước của host phải ngắn hơn 20 s.
- API host: `splc_tcp_register`, `splc_tcp_get`, `splc_tcp_generation`, `splc_tcp_set_connected`, `splc_tcp_take_wake`, `splc_tcp_complete`. Một mình luồng chạy `plc_engine_poll()` được gọi (không RTOS).
- Thư viện **không có client mạng**. Bit capability: bit 17 của `0x0A08` (`PLC_TCP_CAP_TCP_CLIENT` = `0x00020000`), `plc_tcp_client_capabilities()` trả bit này khi host đã gọi `splc_tcp_register`, `plc_modbus_cfg.c` gộp vào khi `SPLC_TCP_ENABLE=1` [CHỐT: App xác nhận 16/12/2026 bit 17 trống, App thêm `TCP_CLIENT` = `0x00020000`; 13 bit firmware đang dùng (0x1, 0x2, 0x10, 0x20, 0x80, 0x100, 0x200, 0x400, 0x800, 0x1000, 0x4000, 0x8000, 0x10000) khớp bảng App].

### 5b. Phía host (Bước 4) [ĐỀ XUẤT, chưa có code]
- [CHƯA XÁC MINH] `W6X_Net_Resolve/Connect/Send` chặn đến khi module trả lời; `W6X_Net_Close` không làm gì với socket Connect lỗi (handle vẫn giữ link). Chưa đọc được nguồn định nghĩa.
- [ĐỌC log 15/12] Sau "publish slow: 599 ms", một lệnh vào module chặn quá hạn trong `meshwf_st67_wifi_switch` (ân hạn 95 s, kênh NET 45 s) làm board reset. Kết luận [SUY LUẬN].
- Máy trạng thái: IDLE → RESOLVE → CONNECT → (REGISTER) → OPEN → SEND → ERROR_WAIT.
- Mỗi lần gọi chỉ phát **một** lệnh vendor rồi trả về; mỗi bước có hạn giờ ngắn hơn 20 s (backstop) và kênh NET 45 s.
- Hết hạn giờ: `splc_tcp_set_connected(false)`, chờ `reconnect_delay_sec`, **dùng lại cùng handle**.
- `reconnect_delay_sec` > 0: host tự nối lại sau từng ấy giây, hoặc sớm hơn khi `splc_tcp_take_wake`. `reconnect_delay_sec` = 0: host **không** tự nối khi đọc `splc_tcp_get`; chỉ nối khi `splc_tcp_take_wake` trả true, một lần thử mỗi wake, lỗi thì về ERROR_WAIT và đợi wake sau.
- Chạy trong task Wi-Fi, không trong chu kỳ quét PLC. Thêm `SPLC_TCP_ENABLE=1` vào `ports/splc_port/splcopts.h` của mesh_wf (hiện chưa có). Không sửa `SynaptixSDK/libs/simple_plc`.

## 6. Ngân sách kết nối [ĐO 15/12/2026, mỗi điều kiện một lần, một board]
Modbus TCP bật, không client Modbus nối vào: MQTT tắt, không HTTP = 4 kết nối client; MQTT bật, không HTTP = 3; MQTT bật, 1 slot HTTP = 2. CIPSTATE không liệt kê listener Modbus lẫn MQTT. [ĐỌC] `W6X_Net_Connect` chọn link 0..4 không bị handle còn sống giữ; handle connect lỗi vẫn giữ link.
- Mô hình [SUY LUẬN]: 5 − 1 (Modbus) − 1 (MQTT) − 2 (TCP) = **1 link** cho HTTP.
- Rủi ro: HTTP connect lỗi giữ link; có client Modbus nối vào (chưa đo); số đo chưa lặp lại.
- Với App: 1 link là trần trên, chưa cam kết.

## 7. Còn treo
- App đã trả lời 16/12/2026: (a), (b), (c), (d), (e), (g) đã chốt và đã vào code. Bit capability: firmware chọn bit 17, App xác nhận 16/12/2026 (bit trống, bảng 13 bit khớp).
- (h) `reconnect_delay_sec` = 0: [CHỐT, App xác nhận 16/12/2026] đã vào code và test, xem mục 5a.
- Trần kết nối: App đồng ý chưa chốt vào spec V4 đến khi có số đo; App ghi nhận 2 TCP + 1 HTTP là tạm thời, chờ ma trận số đo trên board (cần đo lại, có client Modbus nối vào).
- Câu hỏi cũ chưa trả lời: v4 đã push chưa; tag trống làm `--tag-base`; slot 15 còn bật không; `test_http_socket.py` (db87e6f) có phải bản đã sửa.
- `SPLC_LAYOUT_HTTP.md` ghi Url 79 ký tự (layout 14/12), code vẫn 87 (`SPLC_HTTP_URL_MAX_CHARS`): chưa đổi code theo layout mới, không phải lỗi lệch.

## 8. Đối chiếu bảng offset của App với code
Giống App: địa chỉ, stride 208, offset +0..+207, bit ControlFlags, tag_count 0..8 (tag_count = 0 thì cả 8 ô = `0xFFFF`), từ chối `{unit}`, mã lỗi 0..8 dùng chung (`SPLC_MQTT_COMMIT_ERR_*`), mã 4 khi bung xấu nhất > 255 B, commit chung `0x38E0 = 0xA5A5`.

Mã lỗi khi COMMIT, lỗi đầu tiên thắng [ĐỌC `plc_tcp_client.h`]:
- 5: thanh ghi reserved hoặc ControlFlags bit 6..15 khác 0 (cả khối tắt; khối tắt chỉ kiểm mục này). App chỉ ghi `+0 = 0` cho khối tắt nên không vướng.
- 6: lỗi trường khối bật: PayloadMode phải 2, Registration chỉ 0/1, `remote_port` 0, tag index ≥ MAX_TAGS, chuỗi thiếu NUL hoặc không ASCII, và ba luật chéo [CHỐT, App 16/12/2026]: Cyclic với `interval_sec` = 0; Registration OnConnect với `registration_payload` rỗng; `heartbeat_interval_sec` > 0 với `heartbeat_payload` rỗng.
- 1: `remote_host` rỗng. 8: `remote_host` sai (chữ/số/. - _, đầu và cuối là chữ/số, không "..", không ":" "/", không IPv6) [CHỐT, App 16/12/2026].
- 3: template xấu (token lạ kể cả `{unit}`, K > tag_count). 4: bung xấu nhất > 255 B.

**Active Count `0x38E6`** [ĐỌC; CHỐT, App 16/12/2026]:
- Cửa sổ commit 7 thanh ghi (`SPLC_MQTT_COMMIT_REGS_TCP`) chỉ khi `SPLC_TCP_ENABLE=1`. Build tắt TCP vẫn 6 thanh ghi (`SPLC_MQTT_COMMIT_REGS` giữ 6 vì `test_mqtt_map_host` khóa số này), `0x38E6` trả exception `0x02`.
- **Chỉ đọc**, firmware tự tính = số block đang chạy có Enable = 1 (0..2), giống `0x38E3..0x38E5`. App không ghi (App đã xác nhận).
- Không chặn slot nào: mỗi slot chỉ xét Enable. App vẫn luôn xếp slot bật liên tiếp từ slot 0.

## 9. Kiểm thử [ĐO 16/12/2026, gcc trên host]
- `test/test_tcp_client_host.py`: ALL PASS, **179 dòng PASS, 0 FAIL** (trước đợt sửa: 171).
- Đột biến cố ý cho các luật mới (7 đột biến: luật interval 0, registration rỗng đảo, heartbeat rỗng đảo, luật slot cũ quay lại, capability luôn bật, capability sai bit, điều kiện Cyclic sai): cả 7 bị test bắt. Thêm 3 đột biến cho (h) (Cyclic luôn tắt khi mất kết nối, bỏ wake lúc khởi động, COMMIT không wake lại): cả 3 bị bắt (6, 4, 4 ca FAIL). Test host: 200 dòng PASS, 0 FAIL.
- `plc_modbus_cfg.c`: `gcc -fsyntax-only` với `SPLC_TCP_ENABLE` = 0 và 1 (dùng `splcopts.h` rỗng), không lỗi. `plc_system_clear.c`, `plc_engine.c` đã qua syntax-only ở phiên trước. Chưa có test chạy cho ba file này, và chưa có test cho bit 17 qua `read_hw_capabilities` (chỉ test `plc_tcp_client_capabilities()`).
- Chưa build ARM, chưa chạy trên chip. RAM tĩnh khối TCP ≈ 2 KB (chạy 832 B, nháp 832 B, đệm payload 256 B, trạng thái quét) cộng ngăn xếp tạm 416 B khi import và 256 B khi validate template [tính từ code, chưa đo].