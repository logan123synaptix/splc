# SPLC – Khối TCP Client (BlockKind mới, V4)

Trạng thái: **thiết kế, chưa có code.** Cập nhật 15/12/2026. Căn cứ: `splc` main `a90b479`, `mesh_wf` non_os `ce6e72a`, `paa_bot` main `fb9fd1b`.
Nhãn: [ĐỌC] lấy từ code/macro; [ĐO] đo trên board; [SUY LUẬN]; [ĐỀ XUẤT]; [CHỐT] chủ dự án chốt; [CHƯA XÁC MINH].
Spec V4 và code chỉ viết sau khi App chốt. Khối này nối sau `splc_config_block.h` 5a.

## 1. Yêu cầu từ App (tóm tắt)
- Giữ kết nối mở lâu: Connect, Heartbeat PING, Registration OnConnect. Tối đa **2 block** đồng thời.
- Trường mỗi block: ControlFlags (Enable, Trigger Event/Cyclic, Registration None/OnConnect, Payload Custom), interval_sec, reconnect_delay_sec, heartbeat_interval_sec, RemoteHost (63 ký tự = 32 thanh ghi), RemotePort (1), HeartbeatPayload (15 ký tự = 8 thanh ghi), RegistrationPayload (31 ký tự = 16 thanh ghi), trig_tag, conn_tag, busy_tag, done_tag, error_tag, tag_count 0..8, tag_indices[8].
- Phần cố định ~72 thanh ghi (~144 B) mỗi slot.
- Lỗi: báo qua tag (Conn = 0, Err = 1), nối lại theo reconnect_delay_sec hoặc xung mới, không làm chậm chu kỳ quét PLC.

## 2. Độ dài template [CHỐT, chủ dự án 15/12/2026; chờ App xác nhận]
**255 ký tự** (+ NUL = 256 B = 128 thanh ghi). Một slot = 80 + 128 = **208 thanh ghi (416 B)** theo bảng offset App chốt 15/12/2026 (phần cố định là 80, không phải ~72 như ước ban đầu).

Tính Flash [ĐỌC macro `splc_flash_define.h`, tự cộng]:
- Sector Config 8.192 B (`SPLC_FLASH_SECTOR_SIZE`), `SPLC_FLASH_STORE_CONFIG_NUM` = 1.
- Bản ghi Config tối đa `SPLC_CONFIG_FLASH_RECORD_MAX_SIZE` = 6.730 B (bật hết, gồm Headers 1.536 B). Chỗ trống tối đa 1.462 B.
- [CHƯA XÁC MINH] splcopts của mesh_wf không đặt cờ Zigbee; nếu tắt thì dư thêm 64 B.

| Template | Mỗi slot | 2 slot | Dư trong Config |
|---|---|---|---|
| 512 (không chọn) | 656 B | 1.312 B | 150 B |
| **255 (chọn)** | 416 B | 832 B | **630 B** |

Template 255 giữ chỗ mở rộng cho MQTT/HTTP thêm trường.

Chỗ lưu template [ĐỌC]: template Pub/HTTP hiện nằm ở sector Payload (16 slot × 512 B = 8.192 B, đầy). Khối TCP lưu template **trong Config**, không dùng slot Payload.

## 3. Vùng địa chỉ [CHỐT, App 15/12/2026]
- `0x3C00 + 0xD0 × k` (stride 208), k = 0..1: slot 0 `0x3C00..0x3CCF`, slot 1 `0x3CD0..0x3D9F` [CHỐT, App 15/12/2026; firmware xác nhận không trùng].
- [ĐỌC bảng block `plc_modbus_cfg.c`] không có dòng nào giữa `0x3BFF` và `0x9000`: không trùng Headers (`0x3900..0x3BFF`) và không bị bảng chặn.
- `0x0A40..0x0AA3` (chữ ký/mô tả V4) và `0x1640..0x16BF` (DTU) chỉ có trong docs, không có trong bảng block; không liên quan vùng này.
- Layout động V4: một dòng bảng cho cả vùng, stride theo template lúc biên dịch (208 cho 255).
- Ghi đi chung đường nháp/COMMIT như Headers; cần thêm một bit section Config (`SPLC_CONFIG_FLASH_BIT_*` mới, cập nhật `KNOWN_BITS` và `_Static_assert`).

## 4. Giới hạn payload [ĐỀ XUẤT]
- [ĐỌC] MQTT: template trên dây 512 ký tự, đầy 256 thanh ghi, không có NUL; buffer sau khi thay giá trị `SPLC_MQTT_PAYLOAD_MAX` = 512 gồm NUL, nên chứa tối đa 511. Đó là nguồn lệch 1 ký tự.
- [ĐỌC] `sx_http.c`: `TX_MAX` 1280 B (gồm dòng yêu cầu, header, body), `HOST_MAX` 127.
- TCP thô không có phần bọc HTTP; `RemoteHost` 63 ký tự nhỏ hơn 127, không lệch.
- Chốt: template tối đa **255 ký tự + NUL** (đủ 128 thanh ghi). Payload gửi đi sau khi thay giá trị tối đa 255 B. Vượt thì không gửi và đặt `error_tag`.

## 5. Hành vi lỗi [ĐỀ XUẤT, chưa viết code]
- [CHƯA XÁC MINH lại trong phiên này] `W6X_Net_Resolve/Connect/Send` chặn đến khi module trả lời; `W6X_Net_Close` không làm gì với socket Connect lỗi (handle vẫn giữ link) — theo tài liệu bàn giao.
- [ĐỌC log] Sự cố watchdog: sau "publish slow: 599 ms", một lệnh vào module chặn quá hạn trong `meshwf_st67_wifi_switch` (ân hạn 95 s, kênh NET 45 s) làm board reset.
- Máy trạng thái: IDLE → RESOLVE → CONNECT → (REGISTER) → OPEN → SEND → ERROR_WAIT.
- Mỗi lần gọi service chỉ phát **một** lệnh vendor rồi trả về.
- Mỗi bước có hạn giờ riêng, ngắn hơn kênh NET 45 s.
- Hết hạn giờ: `Conn` = 0, `Err` = 1, chờ `reconnect_delay_sec`, **dùng lại cùng handle**, không cấp handle mới mỗi lần nối lại.
- Chạy trong task Wi-Fi, không chạy trong chu kỳ quét PLC.

## 6. Ngân sách kết nối [ĐO 15/12/2026, mỗi điều kiện một lần, một board]
Modbus TCP bật, không có client Modbus nối vào: MQTT tắt, không HTTP = 4 kết nối client; MQTT bật, không HTTP = 3; MQTT bật, 1 slot HTTP = 2. CIPSTATE không liệt kê listener Modbus lẫn MQTT. [ĐỌC] `W6X_Net_Connect` chọn link 0..4 không bị handle còn sống giữ; handle connect lỗi vẫn giữ link.
- Mô hình [SUY LUẬN]: 5 − 1 (Modbus) − 1 (MQTT) − 2 (TCP) = **1 link** cho HTTP.
- Rủi ro: HTTP connect lỗi giữ link; có client Modbus nối vào (chưa đo); số đo chưa lặp lại.
- Với App: coi 1 link là trần trên, chưa cam kết.

## 7. Còn treo
- App đã chốt 15/12/2026 (mục 8). Còn chờ App: mã lỗi cho remote_host rỗng/sai, quan hệ Active Count với Enable. Firmware cần mở rộng cửa sổ commit lên `0x38E6`.
- Câu hỏi cũ chưa trả lời: v4 đã push chưa; tag trống làm `--tag-base`; slot 15 còn bật không; bản `test_http_socket.py` đã sửa; có đồng bộ docs không.
- `SPLC_LAYOUT_HTTP.md` ghi Url 79 ký tự (layout 14/12), code a90b479 vẫn là 87 (`SPLC_HTTP_URL_MAX_CHARS`): chưa đổi code theo layout mới, không phải lỗi lệch.

## 8. App chốt 15/12/2026 và đối chiếu firmware
App chốt: 2 slot persistent, template 255 + NUL, stride 208, bảng offset +0..+207 (ControlFlags, remote_port, reconnect_delay_sec, heartbeat_interval_sec, interval_sec, trig/conn/busy/done/error_tag, tag_count 0..8, tag_indices[8], remote_host 32 reg, heartbeat 8 reg, registration 16 reg, reserved, custom_template 128 reg), Active Count tại `0x38E6`, commit chung `0x38E0 = 0xA5A5`, mã lỗi 0..8 dùng chung, từ chối `{unit}`, độ dài bung xấu nhất > 255 B trả mã 4.
Đối chiếu [ĐỌC code a90b479]:
- Địa chỉ `0x3C00..0x3D9F`: không trùng bảng block hiện có. Khớp.
- Mã lỗi 0..8 có sẵn (`SPLC_MQTT_COMMIT_ERR_*`); mã 4 hiện là "template xấu nhất > 512 B". TCP dùng 255. Mã 1 (topic rỗng) và mã 8 (Url sai) cần quy định cho remote_host rỗng/sai. [ĐỀ XUẤT, chờ App]
- **`0x38E6` chưa tồn tại**: cửa sổ commit hiện `0x38E0..0x38E5` (`SPLC_MQTT_COMMIT_REGS` = 6) và bảng block dừng ở `0x38E5`; ghi/đọc `0x38E6` hiện trả exception `0x02`. Phải mở rộng cửa sổ commit lên 7 thanh ghi.
- Flash: 2 × 416 = 832 B, Config tối đa 6.730 + 832 = 7.562 B, dư 630 B (App ghi ~660 do tính 800 B).
- Quan hệ Active Count và bit Enable: [ĐỀ XUẤT] slot k hoạt động khi k < Active Count **và** Enable = 1; chờ App xác nhận.