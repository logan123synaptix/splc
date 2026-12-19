# SPLC_CONFIG_BLOCK_NEW: cấu hình khối và sinh địa chỉ (V4)

Đường dẫn đích trong repo: `simple_plc/docs/SPLC_CONFIG_BLOCK_NEW.md`
Cập nhật: 17/12/2026 (bản 4: công thức stride và offset của mọi khối có tham số nằm trong M1, mục 4.7; cụm Broker/Will/TLS/Commit mục 4.8). Nền: `splc` `main` `f228c9e`; file này nằm trên nhánh `v4`.

Viết lại từ đầu, số liệu lấy từ code ở `f228c9e`. Không kế thừa `SPLC_CONFIG_BLOCK.md` cũ.
Nhãn: [ĐỌC] đã đọc trong code; [SUY LUẬN] tính tay từ số đã đọc; [ĐỀ XUẤT] chưa chốt; [CHỐT] chủ dự án đã quyết; [CHƯA XÁC MINH] chưa kiểm.

---

## 1. Mục đích

[CHỐT] Thư viện splc phục vụ nhiều board, không chỉ wifi-io. Hiện số khối, số pin, độ dài chuỗi và địa chỉ bị đóng cứng theo V3. Mục tiêu của V4:

1. Mỗi board tự khai số lượng (khối, pin, tag, độ dài chuỗi, kích thước template, số rule). Địa chỉ, stride, offset, kích thước mảng và Flash dẫn xuất từ đó, không ai gõ tay.
2. Firmware và App phát triển song song. Firmware giao trước cho App các file và tham số của từng board; App tự tính địa chỉ bằng cùng thuật toán, không cần board thật.
3. Giới hạn thật do phần cứng quyết (Flash, sector Payload, vùng cố định), kiểm bằng `_Static_assert` lúc build.
4. wifi-io là một board V4 như mọi board khác. Giá trị của nó bằng V3 nên địa chỉ và wire không đổi, nhưng nó dùng cách tính mới.

Ngoài phạm vi: đổi cú pháp template, đổi giao thức MQTT/HTTP/TCP, đổi định dạng Flash ngoài các kích thước tham số.

## 2. Bốn thành phần

| Thành phần | Trả lời câu hỏi | Ai đổi |
|---|---|---|
| `config/splc_locate_block_mapping.h` | Có những loại khối sinh nào, thứ tự nào, `kind_id`, `ALIGN` | Thư viện; chỉ nối thêm cuối |
| `config/splc_config_block.h` | Công thức: kích thước khối, `SPAN`, offset trong khối, kiểm tra | Thư viện |
| `config/splc_layout_table.h` | Bảng mô tả khối `0x0A40` (mục 7): sinh dữ liệu từ tham số, đọc theo địa chỉ, ghi thanh ghi chọn, CRC-32 | Thư viện |
| Board profile (mỗi sản phẩm) | `CHAIN_START`, `WIRE_PROFILE`, số khối, pin, tag, độ dài chuỗi, số rule, `RSV` | Từng board |

[ĐỀ XUẤT] Tên file do chủ dự án đặt, có thể đổi. Không cần `.c`: địa chỉ là hằng thời điểm biên dịch. Board không khai tham số nào thì dùng bảng mặc định trong thư viện, bằng giá trị code hiện tại.

### 2.1 Mapping chứa gì [CHỐT điểm 1: cách A]
- Chỉ các loại khối **do thuật toán sinh địa chỉ**. Khối tắt vẫn có mặt và giữ chỗ.
- Mỗi loại có `kind_id` cố định (không đổi, không tái dùng) và trường `ALIGN` của chính nó (mặc định `0x100`).
- Quy tắc: chỉ nối thêm cuối, không đổi chỗ, không xóa. Vị trí trong chuỗi đi theo thứ tự `kind_id`.
- `SPLC_BLOCK_MAPPING_VERSION`, tăng khi thêm loại.
- Các vùng cố định (mục 5.4) **không** nằm trong mapping; chúng là một danh sách riêng chỉ dùng để `_Static_assert` chuỗi không đè lên.

| kind_id | Loại | ALIGN |
|---|---|---|
| 1 | Rule (bảng đang chạy) | `0x100` |
| 2 | Timer | `0x100` |
| 3 | Counter | `0x40` |
| 4 | MB_READ | `0x100` |
| 5 | MB_WRITE | `0x100` |
| 6 | Pulse | `0x100` |
| 7 | Wi-Fi | `0x100` |
| 8 | Bảng cổng RS-485 | `0x100` |
| 9 | Zigbee | `0x100` |
| 10 | Pub / HTTP | `0x100` |
| 11 | Sub | `0x100` |
| 12 | Cụm Broker / Will / TLS / Commit | `0x100` |
| 13 | Headers HTTP | `0x100` |
| 14 | TCP client | `0x100` |
| 15 | RULE_XFER (bảng nháp và thanh ghi điều khiển) | `0x100` |

[ĐỀ XUẤT] Cách đánh số do chủ dự án xác nhận khi viết file.

## 3. Tham số của từng loại (mặc định = wifi-io)

[ĐỌC] mặc định lấy từ code `f228c9e`.

| Loại | Tham số | Mặc định | Nguồn |
|---|---|---|---|
| Toàn chuỗi | `CHAIN_START` | không có mặc định, board bắt buộc khai; wifi-io khai `0x0100`, board khác khai sau vùng cố định (≥ `0x0B00`, mục 5.2) | [CHỐT] |
| Rule, RULE_XFER | `RULES` (số rule) | 100, 16 thanh ghi mỗi rule | `MAX_RULES` trong `splc_opt.h` |
| Timer, Counter | `BLOCKS` | 8 và 8, mỗi khối 8 thanh ghi | `plc_fb.h` |
| MB_READ, MB_WRITE | `BLOCKS`, `MAX_PINS` (mỗi loại riêng) | 4 khối, 4 pin, stride 64 (mục 4.7) | `plc_mbm.h`, `plc_mbw.h` |
| Pulse | `BLOCKS` | 8 × 16 | `plc_pulse.h` |
| Wi-Fi | `WIFI_SSID_CHARS`, `WIFI_PASS_CHARS` | 32, 64: cấu hình 57 thanh ghi, cửa sổ 256 | `plc_wifi.h` |
| Bảng cổng RS-485 | `PORTS` | 4 × 16 | `plc_mbm.h` |
| Zigbee | cố định | 64 thanh ghi | `plc_zigbee.h` |
| Pub / HTTP | `SLOTS`, `MQTT_PUB_TAGS`, `TOPIC_CHARS`, `URL_CHARS`, `TMPL_BYTES` | 16, 8, 64, 87, 512 | `splc_mqtt_wire.h`, Payload |
| Sub | `BLOCKS`, `MAX_PINS`, `SUB_TOPIC_CHARS`, `SUB_KEY_CHARS` | 8 khối, 4 pin, 32, 24, stride 128 (mục 4.7) | `splc_mqtt_wire.h` |
| Cụm Broker/Will/TLS/Commit | `BROKER_HOST_CHARS`, `BROKER_CRED_CHARS`, `WILL_TOPIC_CHARS`, `WILL_PAYLOAD_CHARS`; TLS và Commit cố định | 64, 32, 32, 30 | `splc_mqtt_wire.h`, `plc_mqtt.h`; TLS theo ICD-003 (mục 4.8) |
| Headers HTTP | `SLOTS`, `HDR_CHARS` | 16 × 48 thanh ghi (95 ký tự + NUL) | `plc_mqtt.h` |
| TCP client | `BLOCKS`, `TCP_TAGS`, `HOST_CHARS`, `HB_CHARS`, `REG_CHARS`, `TCP_TMPL_CHARS` | 2, 8, 63, 15, 31, 255 | `splc_tcp_wire.h` |
| Mọi loại | `RSV` | 0; chỉ wifi-io khai khác 0 (mục 5.2, 5.5) | [CHỐT] |

[CHỐT] Số khối, pin, tag, độ dài mọi chuỗi (kể cả `SUB_TOPIC_CHARS`, `SUB_KEY_CHARS` và ba chuỗi host, heartbeat, registration của TCP client), kích thước template, số rule đều là tham số. Không có trần thiết kế; trần chỉ đến từ `_Static_assert` (mục 6) và từ code hiện tại (mục 4.3).

[CHỐT điểm 7] Số tag có đúng **hai macro**, định nghĩa ở `splc_config_block.h`: `MQTT_PUB_TAGS` dùng chung cho MQTT Pub và HTTP (chung slot Outbound và chung sector Payload), `TCP_TAGS` riêng cho TCP client (khối và layout riêng). Board profile **không** có tham số `MAX_TAGS` riêng. Tên macro là tên tạm, chủ dự án đổi được khi duyệt.

## 4. Công thức dẫn xuất

### 4.1 Stride và SPAN
- `SPAN(loại)` = số khối × stride (thanh ghi). Khối tắt vẫn giữ chỗ: `SPAN` không phụ thuộc cờ `SPLC_*_ENABLE`.
- Rule: stride 16. RULE_XFER: `SPAN` = `0x10 + 16 × RULES` (16 thanh ghi điều khiển `0x9000..0x900F` rồi bảng nháp).

### 4.2 Khối TCP client [ĐỌC `splc_tcp_wire.h`; công thức tham số hóa là SUY LUẬN]
Độ dài tính bằng thanh ghi: `HOST_REGS` = `ceil((HOST_CHARS+1)/2)`, `HB_REGS` = `ceil((HB_CHARS+1)/2)`, `REG_REGS` = `ceil((REG_CHARS+1)/2)`, `TMPL_REGS` = `ceil((TCP_TMPL_CHARS+1)/2)`. Mặc định: 32, 8, 16, 128.

| Offset | Nội dung |
|---|---|
| `+0..+10` | điều khiển, cổng, thời gian, các tag trigger/conn/busy/done/error, số tag (11 thanh ghi, không đổi) |
| `+11` | danh sách tag, dài `TCP_TAGS` |
| `+11+TCP_TAGS` | dự trữ 1 |
| `+12+TCP_TAGS` | host (`HOST_REGS`) |
| `+12+TCP_TAGS+HOST_REGS` | heartbeat (`HB_REGS`) |
| `+12+TCP_TAGS+HOST_REGS+HB_REGS` | registration (`REG_REGS`) |
| `+12+TCP_TAGS+HOST_REGS+HB_REGS+REG_REGS` | dự trữ 4 |
| `+16+TCP_TAGS+HOST_REGS+HB_REGS+REG_REGS` | template (`TMPL_REGS`) |

`STRIDE_TCP` = `16 + TCP_TAGS + HOST_REGS + HB_REGS + REG_REGS + TMPL_REGS`. Với mặc định: 16 + 8 + 32 + 8 + 16 + 128 = 208, các offset ra `+20`, `+52`, `+60`, `+76`, `+80` như hiện tại.

### 4.3 Số tag mỗi khối
- [CHỐT điểm 7] Hai macro `MQTT_PUB_TAGS` (Pub và HTTP) và `TCP_TAGS` (TCP client), mục 3. Gọi chung là `N` khi nói về một loại. Không có trần thiết kế; `N` > 8 được phép ngay từ M1 ở tầng thuật toán, bảng mô tả và vector (mục 9).
- [ĐỌC] Mỗi tag là một thanh ghi chỉ số tag. Số chữ số thập phân mỗi tag lưu 2 bit, một thanh ghi chứa 8 tag: `DEC_REGS` = `ceil(N / 8)`.
- [SUY LUẬN] Offset trong khối Pub/HTTP với `N` = `MQTT_PUB_TAGS`: `+0..+6` không đổi; danh sách tag `+7..+6+N`; `done` ở `+7+N`; `error` ở `+8+N`; `tag_decimals` bắt đầu `+9+N`, dài `DEC_REGS`. Với `N` = 8 ra `+15`, `+16`, `+17` như hiện tại. Vị trí của topic, URL, template: mục 4.7.
- [ĐỌC `splc_mqtt_fmt.c`, `.h`] Bộ phân tích template chỉ đọc một chữ số sau `val`/`tag`, nên `{val10}` bị từ chối. Mảng `tag[]`, `val[]`, `dec[]`, `kind[]` và một `_Static_assert` dùng `SPLC_MQTT_FMT_MAX_TAGS` = 8.
- [ĐỀ XUẤT] `SPLC_MQTT_FMT_MAX_TAGS` = số lớn hơn trong `MQTT_PUB_TAGS` và `TCP_TAGS`, tính ở `splc_config_block.h`. Bộ phân tích đọc chỉ số nhiều chữ số, kiểm khoảng 1..tag_count, mỗi khối kiểm `tag_count` ≤ macro của loại đó. Template cũ `{val1}..{val8}` parse y hệt. Làm cùng M2 của loại đó (mục 9), không để sang M3.
- [SUY LUẬN] Đổi `N` đổi layout bên trong khối, không chỉ địa chỉ khối. App và firmware tính offset từ `N` của board.

### 4.7 Công thức stride và offset [CHỐT chủ dự án, 17/12/2026]
`P` = số pin, `N` = số tag, `R(c)` = `ceil(c/2)` thanh ghi. Với mặc định, mọi giá trị trùng code `f228c9e` [ĐO `test/check_layout_formulas.py`]. Macro trong code có tiền tố `SPLC_CFG_`; `MQTT_PUB_TAGS` là `SPLC_CFG_PUB_TAGS`.

| Khối | Offset | Stride |
|---|---|---|
| MB_READ, MB_WRITE | pin `i`: `16 + 12i` | `16 + 12P` |
| Sub | topic `8`; pin `i`: `8 + R(TOPIC) + i × (4 + R(KEY))` | `8 + R(TOPIC) + P × (4 + R(KEY))`, làm tròn lên bội 64 |
| Pub / HTTP | xem dưới | `H + TMPL_BYTES/2` |
| Headers | một chuỗi | `R(HDR_CHARS + 1)` |
| TCP client | mục 4.2 | mục 4.2 |
| Wi-Fi | cấu hình `0..CFG−1`: control `0`, SSID `1`, password `1 + R(SSID)`, rồi IP, subnet, gateway, DNS (mỗi cái 2 thanh ghi); trạng thái 7 thanh ghi ngay sau cấu hình; lệnh `CFG + 7`; bảng quét `CFG + 7 + 16` | `CFG = 1 + R(SSID) + R(PASS) + 8` (chỉ phần cấu hình) |

Pub / HTTP, `D` = `ceil(N/8)`: tag `7`; `done` `7+N`; `error` `8+N`; số thập phân `9+N`; URL (HTTP) `11+N+D`; phần đầu `H` = max(`9+N+D+R(TOPIC)`, `11+N+D+R(URL+1)`); topic (Pub) `H − R(TOPIC)`; template `H`.

Hai quy tắc firmware tự chọn, App phải làm giống: stride Sub làm tròn lên bội 64; topic Pub nằm cuối phần đầu.

Wi-Fi [CHỐT chủ dự án]: `R(SSID)` và `R(PASS)` là `ceil(SSID_CHARS/2)` và `ceil(PASS_CHARS/2)` (không cộng NUL; wire chỉ có các ký tự). Mặc định 32 và 64 cho `CFG` = 57, lệnh ở 64, bảng quét ở 80, cửa sổ `CFG + 7 + 16 + 8 × 22` = 256 thanh ghi, ảnh Flash `2 × CFG` = 114 byte, đều bằng V3. SSID trong bảng quét luôn 32 ký tự (802.11), không phụ thuộc `WIFI_SSID_CHARS`. Chuỗi địa chỉ chỉ tính `CFG` (stride = `CFG`), còn cửa sổ lớn hơn: board khai SSID/PASS dài làm cửa sổ chạm khối kế phải khai `SPLC_RSV_WIFI`; `_Static_assert` "WIFI window overlaps the next block" chặn nếu quên. Ví dụ: SSID 64 + PASS 128 cho `CFG` = 105, lệnh ở 112, bảng quét ở 128, cửa sổ 304 > 256. Cụm Broker/Will/TLS/Commit tính theo mục 4.8. Rule, Timer, Counter, Pulse, bảng cổng, Zigbee giữ stride cố định.

### 4.8 Cụm Broker / Will / TLS / Commit [CHỐT hướng B, 17/12/2026; công thức ĐO bằng `test/check_layout_formulas.py`]
Bốn tham số chuỗi: `BROKER_HOST_CHARS` (64), `BROKER_CRED_CHARS` (32, dùng chung cho client_id, username, password như code), `WILL_TOPIC_CHARS` (32), `WILL_PAYLOAD_CHARS` (30). `R(c)` = `ceil(c/2)`, không có NUL (host 64 ký tự vừa đủ 32 thanh ghi). Macro trong code: `SPLC_CFG_BROKER_HOST_CHARS`, `SPLC_CFG_BROKER_CRED_CHARS`, `SPLC_CFG_WILL_TOPIC_CHARS`, `SPLC_CFG_WILL_PAYLOAD_CHARS`.

| Vùng | Offset trong cụm | Độ dài |
|---|---|---|
| Broker: control, port, keepalive, dự trữ | `0` | 4 |
| host | `4` | `R(HOST)` |
| client_id | `4 + R(HOST)` | `R(CRED)` |
| username | `4 + R(HOST) + R(CRED)` | `R(CRED)` |
| password | `4 + R(HOST) + 2 × R(CRED)` | `R(CRED)` |
| trạng thái (chỉ đọc) | `BK_CFG` = `4 + R(HOST) + 3 × R(CRED)` | 12 |
| Will (control `+0`, topic `+1`, payload `+1+R(WILL_TOPIC)`) | `BK` = `BK_CFG + 12` | `WL` = `1 + R(WILL_TOPIC) + R(WILL_PAYLOAD)` |
| TLS | `BK + WL` | 71 (cố định, mục dưới) |
| Commit | `BK + WL + 71` làm tròn lên bội 32 | 7 |

`STRIDE` cụm = offset Commit + 7, số lượng 1. Flash: Broker `2 × BK` byte, Will `2 × WL` byte (thanh ghi nào cũng 2 byte).

Mặc định: `BK_CFG` = 84, `BK` = 96, `WL` = 32; Will `+96` (`0x3860`), TLS `+128` (`0x3880`), Commit `+224` (`0x38E0`), stride 231 (`0xE7`). Mục Headers kế tiếp vẫn ở `0x3900` vì `ALIGN` = `0x100` [ĐO test host]. Giá trị khớp code `f228c9e` (struct `SPLC_MqttBrokerConfig_t`, `BK_*`, `WL_*`, địa chỉ V3, kích thước Flash 192 và 64).

Ba quy tắc firmware tự chọn, App phải làm giống: Will đứng ngay sau Broker; TLS đứng ngay sau Will; Commit làm tròn lên bội 32. Commit giữ 7 thanh ghi kể cả build không TCP (V3 là 6, thanh ghi thứ 7 chỉ đọc).

TLS giữ cố định: không phải độ dài chuỗi mà là giao thức chuyển chứng chỉ (ICD-003): 71 thanh ghi đọc, trong đó cửa sổ chuyển 64 thanh ghi. Đổi nó là đổi ICD, ngoài phạm vi.

Firmware hiện khóa cứng 96 và 32 bằng `_Static_assert` (`plc_mqtt.c`); chuyển sang tham số thuộc M3.

### 4.4 Template và sector Payload [ĐỌC `plc_payload_flash.h`; CHỐT chủ dự án]
- Sector Payload 8192 B (`SPLC_FLASH_SECTOR_SIZE` = 0x2000) chứa ảnh template các slot Pub/HTTP: mặc định 16 slot × 512 B, thanh ghi `+64..+319` của mỗi slot, không có header.
- `TMPL_BYTES` phải là bội của 256 (ảnh Payload ghi theo khúc 256 B). Ảnh `SLOTS × TMPL_BYTES` phải vừa vùng Payload (số sector × 8192 B); `plc_payload_flash.c` kiểm bằng `_Static_assert`.
- Stride Pub/HTTP = `H + TMPL_BYTES / 2` (mục 4.7). Mặc định 64 + 256 = 320.

### 4.5 Số rule [ĐỌC `splc_flash_define.h`, `splc_opt.h`]
- Bản ghi Rule trong Flash = 8 (header) + 32 × RULES + 128 (FB) + 260 (đoạn Pulse, chỉ khi `SPLC_PULSE_ENABLE`), phải vừa sector 8192 B. [SUY LUẬN] RULES ≤ 243 có Pulse, ≤ 251 không có.
- Trường đếm rule trong Flash 14 bit (tối đa 16383), đã có `_Static_assert`.
- RAM: bảng đang chạy và bảng nháp, mỗi bảng 32 B mỗi rule.
- Địa chỉ: RULE_XFER kết thúc trước `0xA000`, nên tối đa 255 rule về mặt địa chỉ.
- Hiện `MAX_RULES` chỉ giảm được vì Wire Profile V3 cố định cả hai bảng ở 100 rule. Từ V4 nó là tham số, trần là các giới hạn trên.

### 4.6 Kết quả đọc code điểm 7 [ĐỌC `f228c9e`]
- **Mảng tĩnh theo số tag (4 hằng, đều bằng 8 hiện tại):** `SPLC_MQTT_MAX_TAGS_PER_BLOCK` (`splc_mqtt_wire.h:192`, `plc_mqtt.c:134,135,247,538,542,1195,1197,1234`), `SPLC_HTTP_MAX_TAGS` (`splc_http_wire.h:57`, `plc_http.c:147,150`), `SPLC_TCP_MAX_TAGS` (`splc_tcp_wire.h:90`, `plc_tcp_client.c:125,129`), `SPLC_MQTT_FMT_MAX_TAGS` (mảng trong input của bộ định dạng; `plc_mqtt.c:1108`, `plc_http.c:292`, `plc_tcp_client.c:459`). Một `_Static_assert` trong `splc_mqtt_fmt.c:10`: JSON compact với 8 tag dài 127 byte, vừa payload tối thiểu 128.
- **Offset gõ tay theo `N` = 8:** Pub `TB_TAGS` 7, `TB_DONE_TAG` 15, `TB_ERR_TAG` 16, `TB_DECIMALS` 17, `TB_TOPIC` 32, `TB_TEMPLATE` 64 (`plc_mqtt.c:31..47`); HTTP done 15, error 16, decimals 17, URL 20, template 64; TCP tag_indices 11, reserved0 19, host 20, template 80. Cả ba có `_Static_assert offsetof(...)` ghim các giá trị này.
- **Mặt nạ nháp:** MQTT (Pub/HTTP, broker, Will, Headers) `uint32_t`, bit slot `0..BLOCKS-1`, broker `BLOCKS`, Will `BLOCKS+1`, Headers `BLOCKS+2`, assert `BLOCKS + 2 < 32`. Sub và TCP client: `uint8_t`, một bit mỗi khối, assert số khối ≤ 8. HTTP không có mặt nạ riêng (dùng slot của MQTT).
- RAM nháp Pub/HTTP = `SLOTS × STRIDE × 2` byte (10240 B với mặc định), chưa kể nháp Headers.

## 5. Xếp địa chỉ

### 5.1 Một chuỗi liên tục [CHỐT]
Các mục xếp nối tiếp theo thứ tự `kind_id`, bắt đầu ở `CHAIN_START`.
- Đầu mục đầu tiên = `CHAIN_START`.
- Đầu mục kế = `ALIGN_kế( đầu mục trước + SPAN mục trước ) + RSV mục trước`, với `ALIGN_kế` là `ALIGN` của chính mục đang đặt.
- Địa chỉ khối `k` = đầu mục + `k × STRIDE`.

### 5.2 RSV [CHỐT]
- Khoảng trống chèn thêm sau mục, tính bằng thanh ghi, cộng **sau** `ALIGN`, phải là bội của `0x100`. Mỗi khoảng trống có đúng một giá trị.
- [CHỐT] `RSV` ≠ 0 chỉ là đặc thù của wifi-io, để địa chỉ trùng V3 cho việc test và để App không phải đổi. Mọi board khác để `RSV` = 0.
- [CHỐT] Board khác không đặt `CHAIN_START` ở `0x0100`, dù ít hay nhiều hơn 100 rule. Lý do [SUY LUẬN]: số rule chỉ làm khối Rule ngắn lại, các khối sau vẫn nối tiếp và dài hàng nghìn thanh ghi; với `RSV` = 0 không có khoảng trống để nhảy qua `0x0800..0x0AFF`, nên chuỗi sẽ đè vùng cố định [ĐO test host]. Board `RSV` = 0 tự khai `CHAIN_START` sau vùng cố định (≥ `0x0B00`); `_Static_assert` chặn nếu khai sai.
- wifi-io dùng `RSV` để các mục sau rơi đúng địa chỉ V3. Sau này thuật toán ổn có thể bỏ `RSV`; bỏ nó làm dời địa chỉ nên phải đi cùng đổi WireProfile và App xác nhận.
- `RSV` nằm trong chữ ký layout và bảng mô tả (mục 7).

### 5.3 ALIGN riêng và cụm Broker [CHỐT điểm 3: cách (a)]
- Timer (`0x0B00..0x0B3F`) và Counter (`0x0B40..0x0B7F`) chung một khoảng `0x100` ở V3. `ALIGN` thuộc từng mục: Counter có `ALIGN` = `0x40`, nên đầu Counter = `ALIGN_0x40(đầu Timer + SPAN Timer)` = `0x0B40`. `ALIGN` đóng băng như `kind_id`.
- Cụm Broker (`0x3800`, 96), Will (`0x3860`, 32), TLS (`0x3880`, 71), Commit (`0x38E0`) là một mục; offset bên trong và `SPAN` tính theo mục 4.8 [CHỐT hướng B]. Với giá trị mặc định cụm nằm trong `0x3800..0x38E6`.

### 5.4 Vùng cố định [CHỐT điểm 1 và 8; ĐỌC `plc_modbus_cfg.c`]
Danh sách riêng, không nằm trong mapping. Chuỗi không được đè lên, kiểm bằng `_Static_assert`:

| Vùng | Nội dung |
|---|---|
| `0x0000..0x00FF` | mô tả thiết bị (`0x0000..0x0009`), `0x0010`, `0x0020..0x0029`, kiểu tag REAL (`0x0080..0x00BF`, khi bật) |
| `0x0800..0x0AFF` | sức khỏe, RTC, system tag, giá trị tag (`0x0900..0x09FF`), lệnh hệ thống, capability `0x0A08`, số cổng `0x0A0A`, chẩn đoán `0x0A20..0x0A24`, bảng mô tả khối V4 (mục 7) |
| `0xA000..0xA001` | lệnh commit Rule (ghi) và phiên bản Rule đang chạy (đọc) |

[ĐỌC] Không có thanh ghi nào dùng `0x0A25..0x0AFF` và `0x0B80..0x0FFF`; các cửa sổ MQTT cũ đã gỡ. [CHƯA XÁC MINH] Tôi chỉ dò hằng hex; địa chỉ tính bằng biểu thức hoặc số thập phân có thể sót.

### 5.5 Rule và vùng truyền Rule [CHỐT điểm 2]
- Bảng đang chạy là mục sinh (Rule, `kind_id` 1). Vùng truyền Rule gồm thanh ghi điều khiển `0x9000..0x9005` và bảng nháp `0x9010..` là mục sinh RULE_XFER (`kind_id` 15), đứng cuối mapping.
- [CHỐT] Board khác wifi-io (`RSV` = 0) luôn khai `CHAIN_START` sau vùng cố định (ví dụ `0x0B00`), không phụ thuộc số rule (mục 5.2); `_Static_assert` báo nếu chuỗi đè lên vùng cố định. Đoạn `0x0100..0x07FF` (112 rule) chỉ còn nghĩa với wifi-io.
- wifi-io giữ bảng nháp ở `0x9000` bằng `RSV`, nên App không phải đổi gì với các thanh ghi này.

### 5.6 Kết quả tính tay cho wifi-io [SUY LUẬN, cần test host xác nhận]

| Mục | Số lượng × stride | SPAN | Đầu mục | RSV |
|---|---|---|---|---|
| Rule | 100 × 16 | `0x640` | `0x0100` | `0x300` |
| Timer | 8 × 8 | `0x40` | `0x0B00` | 0 |
| Counter | 8 × 8 | `0x40` | `0x0B40` | `0x400` |
| MB_READ | 4 × 64 | `0x100` | `0x1000` | 0 |
| MB_WRITE | 4 × 64 | `0x100` | `0x1100` | 0 |
| Pulse | 8 × 16 | `0x80` | `0x1200` | 0 |
| Wi-Fi | 57 | `0x39` | `0x1300` | 0 |
| Bảng cổng | 4 × 16 | `0x40` | `0x1400` | `0x200` |
| Zigbee | 64 | `0x40` | `0x1700` | `0x800` |
| Pub/HTTP | 16 × 320 | `0x1400` | `0x2000` | 0 |
| Sub | 8 × 128 | `0x400` | `0x3400` | 0 |
| Cụm Broker | 1 × 231 | `0xE7` | `0x3800` | 0 |
| Headers | 16 × 48 | `0x300` | `0x3900` | 0 |
| TCP client | 2 × 208 | `0x1A0` | `0x3C00` | `0x5200` |
| RULE_XFER | `0x10 + 100 × 16` | `0x650` | `0x9000` | 0 |

Cách đọc: sau Rule (`0x0740`, làm tròn `0x0800`) cộng `0x300` ra `0x0B00`, nhảy qua `0x0800..0x0AFF`. Sau Counter (`0x0B80`, làm tròn `0x0C00`) cộng `0x400` ra `0x1000`. Sau bảng cổng (`0x1440`, làm tròn `0x1500`) cộng `0x200` ra `0x1700`. Sau Zigbee (`0x1740`, làm tròn `0x1800`) cộng `0x800` ra `0x2000`. Sau TCP (`0x3DA0`, làm tròn `0x3E00`) cộng `0x5200` ra `0x9000`. Chuỗi kết thúc ở `0x9650`, làm tròn `0x9700`, thấp hơn `0xA000`.

### 5.7 Đề xuất cho App (điểm 5) [ĐỀ XUẤT, chờ App xác nhận]

Phần này là đề xuất của firmware. App chưa xác nhận nên chưa là [CHỐT]. Code M1 dùng đúng các giá trị dưới đây và ghi rõ trong code là "đề xuất".

**Hiện trạng** [ĐỌC `plc_device.h`, `plc_modbus_cfg.c`]
- `SPLC_WireProfile` có `V1` = 1, `V2` = 2, `V3` = 3. wifi-io khai V3; các board Zigbee và gateway khai V2.
- Thanh ghi `HARDWARE_CAPABILITIES` (`0x0A08..0x0A09`, 32 bit, word cao trước) đang dùng các bit 0, 1, 4, 5, 7, 8, 9, 10, 11, 12, 14, 15, 16, 17. Còn trống: bit 2, 3, 6, 13 và từ 18 trở lên.

**Đề xuất**
1. **WireProfile V4:** thêm `SPLC_WIRE_PROFILE_V4 = 4`. Mỗi board có đúng một hằng WireProfile; hai nơi báo giá trị đó luôn bằng nhau: `wire_profile` trong resource info và header `+2` của bảng `0x0A40`. Giá trị này nằm trong chữ ký CRC-32 (mục 7).
2. **Bit capability mới:** `SPLC_CAP_LAYOUT_TABLE` = bit 18 (`0x00040000`), nghĩa là "board có bảng mô tả khối `0x0A40`". Chọn bit 18 thay vì bit 2, 3, 6, 13 vì [CHƯA XÁC MINH] không biết App có đang dành riêng các bit đó không.
3. **Cách App nhận biết:** thấy bit 18 thì đọc bảng `0x0A40` (đọc theo chỉ số, mục 7) và tự tính địa chỉ; không thấy thì dùng cách cũ theo V1, V2, V3. Bit capability là tín hiệu chính, vì App cũ không hiểu profile 4 vẫn đọc được thanh ghi này.
4. **wifi-io:** là board V4 và dùng cách tính mới ở mọi mốc (mục 1). Về giá trị WireProfile báo ra, [ĐỀ XUẤT] giữ **3** cho tới khi App xác nhận chấp nhận profile 4, vì [CHƯA XÁC MINH] chưa biết App cũ phản ứng thế nào khi thấy `wire_profile` = 4. Trong thời gian đó bit 18 vẫn được báo, nên App mới đọc được bảng. Chuyển sang 4 chỉ là đổi một hằng của board; chữ ký CRC-32 đổi theo và vector JSON phải sinh lại.
5. **Board khác:** board mới khai 4 ngay từ đầu.

**Việc firmware gửi cho App cùng đề xuất này:** gói ở mục 8 và hai câu hỏi: App có chấp nhận profile 4 không; bit 18 có xung đột với bit App đã dành riêng không.

## 6. Giới hạn kiểm bằng `_Static_assert`

1. `RSV` là bội của `0x100`; mọi đầu mục là bội của `ALIGN` của mục đó.
2. Chuỗi không đè lên các vùng ở mục 5.4; `CHAIN_START` ≥ `0x0100`; chuỗi kết thúc trước `0xA000`. Board không khai `SPLC_CFG_CHAIN_START` thì build báo lỗi (`#error`) [CHỐT].
3. `TMPL_BYTES` là bội của 256; ảnh `SLOTS × TMPL_BYTES` vừa vùng Payload (số sector × 8192 B), kiểm ở `plc_payload_flash.c`.
4. Bản ghi Rule và bản ghi Config vừa sector 8192 B (mục 4.5).
5. Mặt nạ nháp đủ bit cho số khối của từng loại (mục 4.6: MQTT 32 bit, Sub và TCP 8 bit). [CHƯA XÁC MINH] Chưa kiểm mặt nạ của MB_READ, MB_WRITE, Timer, Counter.
6. `MQTT_PUB_TAGS` và `TCP_TAGS` hợp lệ với công thức mục 4.3 và 4.2 (offset không đè nhau, template vừa `TMPL_BYTES`). Không còn điều kiện `≤ 9`.
7. Độ dài chuỗi, `MQTT_PUB_TAGS` và `TCP_TAGS` hợp lệ với công thức mục 4.
8. Bốn độ dài chuỗi của cụm Broker/Will (mục 4.8) đều ≥ 1.

## 7. Bảng mô tả khối và chữ ký layout [CHỐT điểm 6: đọc theo chỉ số; chi tiết ĐỀ XUẤT]

Bảng nằm trong vùng cố định `0x0A40..0x0AFF` (còn trống: [ĐỌC] mục 5.4). Có từ M1, kể cả wifi-io. Chỉ đọc theo chỉ số để số loại khối không bị giới hạn bởi chỗ chứa.

**Header** (`0x0A40..0x0A4B`, 12 thanh ghi) [ĐỀ XUẤT]:
- `+0` phiên bản bảng; `+1` `SPLC_BLOCK_MAPPING_VERSION`; `+2` WireProfile (điểm 5, mục 5.7).
- `+3` số mục; `+4` số thanh ghi mỗi cửa sổ mục (13, để App bỏ qua trường thêm sau); `+5` `CHAIN_START`.
- `+2` bằng `wire_profile` trong resource info; wifi-io giữ báo 3 tới khi App xác nhận profile 4 (mục 5.7).
- `+6..+7` chữ ký CRC-32 (word cao trước, như quy ước V3 cho giá trị 32 bit).
- `+8..+11` dự trữ (bằng 0). `0x0A4C..0x0A4F` cũng dự trữ, đọc ra 0.

**Cửa sổ mục** (`0x0A50..0x0A5C`, 13 thanh ghi) [CHỐT điểm 6b, cách B]: `+0` chỉ số mục (đọc/ghi; thanh ghi chọn, đọc lại cho đúng giá trị đã ghi); `+1..+12` chỉ đọc: `kind_id`, `flags` (bit 0 = khối được build, tắt vẫn giữ chỗ; các bit khác bằng 0), `base` (địa chỉ đầu thật, đã tính `ALIGN` và `RSV`), `count`, `stride`, `max_pins`, `p0..p4` (nghĩa theo `kind_id`), `rsv`. `rsv` là giá trị `RSV` thật của mục (mục 5.2): wifi-io khác 0 để khớp V3 (Rule `0x300`, Counter `0x400`, bảng cổng `0x200`, Zigbee `0x800`, TCP `0x5200`), board khác bằng 0. App cần `rsv` để tính đầu mục kế của wifi-io. Mọi trường vừa 16 bit, `_Static_assert` chặn nếu vượt `0xFFFF`.

Wi-Fi: `p0` = `WIFI_SSID_CHARS`, `p1` = `WIFI_PASS_CHARS`. **Quy ước "0 = mặc định" [TẠM, cách 2, để test]:** với hai tham số này (và mọi tham số thêm sau theo cách 2) ô ghi 0 nghĩa là giá trị mặc định (Wi-Fi: 32 và 64); chỉ ghi số thật khi board dùng giá trị khác mặc định. Chữ ký layout của wifi-io (0xD29A85B7) giữ nguyên vì mặc định ghi 0. Sau này chuyển sang cách 1 (luôn ghi số thật, đổi chữ ký) cần báo team App; chưa làm. Nghĩa `p0..p4`: Pub/HTTP: `MQTT_PUB_TAGS`, `TOPIC_CHARS`, `URL_CHARS`, `TMPL_BYTES`. Sub: `SUB_TOPIC_CHARS`, `SUB_KEY_CHARS`. Cụm Broker: `BROKER_HOST_CHARS`, `BROKER_CRED_CHARS`, `WILL_TOPIC_CHARS`, `WILL_PAYLOAD_CHARS`. Headers: `HDR_CHARS`. TCP client: `TCP_TAGS`, `HOST_CHARS`, `HB_CHARS`, `REG_CHARS`, `TCP_TMPL_CHARS`. Loại khác: 0. `max_pins`: số pin của MB_READ, MB_WRITE và Sub; loại khác bằng 0. [ĐỌC code] Rule: `count` là số rule. RULE_XFER: `count` = 1 và `stride` = `0x10 + 16 × số rule`, nên số rule suy từ `stride`.

**Ghi thanh ghi chọn:** chỉ `0x0A50` ghi được; mọi địa chỉ khác trong `0x0A40..0x0A5C` chỉ đọc. [ĐỀ XUẤT] Chỉ số ≥ số mục bị từ chối bằng Modbus exception "giá trị sai" và thanh ghi chọn giữ nguyên. Chưa ghi lần nào thì thanh ghi chọn đọc ra 0.

**Cách App đọc:** đọc header; ghi chỉ số `i` vào `0x0A50`; đọc 13 thanh ghi; nếu `+0` khác `i` thì bỏ kết quả và đọc lại; lặp cho `i` = 0..(số mục − 1).

**Chữ ký:** CRC-32/ISO-HDLC trên header (trừ chữ ký `+6..+7`) và 12 trường dữ liệu `+1..+12` của mọi mục (không gồm thanh ghi chọn `+0`), mỗi thanh ghi serialize 2 byte big-endian. Gồm cả `rsv`, `CHAIN_START`, `SPLC_BLOCK_MAPPING_VERSION`.

**Phạm vi M1 và cách kiểm** [ĐỀ XUẤT]: `splc_layout_table.h` là thư viện thuần logic (sinh dữ liệu bảng, hàm đọc theo địa chỉ, hàm ghi thanh ghi chọn, CRC-32), chưa nối vào `plc_modbus_cfg.c`; việc nối là một bước firmware riêng để chủ dự án build và nạp. Board khai thêm `SPLC_CFG_WIRE_PROFILE`; `flags` mặc định 1, board tắt khối bằng `SPLC_LT_FLAGS_<TÊN>` = 0 [ĐỀ XUẤT]. Kiểm bằng `test/layout_table.py` (bản Python tham chiếu độc lập, chữ ký bằng `zlib.crc32`) và `test/test_layout_table_host.py` (dịch bản C, so từng thanh ghi cho wifi-io và các profile khác).

**Nối vào firmware (bước cuối của M1):** `plc_modbus_cfg.c` phục vụ bảng và khai bit 18 khi build khai `SPLC_BOARD_PROFILE_H`; board không khai thì như cũ. Ghi `0x0A50` mỗi lần 1 thanh ghi; ghi nhiều hơn, hoặc ghi chỗ khác trong bảng: exception `0x02`. Cờ khối suy từ `SPLC_*_ENABLE`. Cho tới khi M2/M3 xong, `_Static_assert` khóa các tham số ở giá trị firmware đang phục vụ (riêng số rule theo `MAX_RULES`). Kiểm trên host: `test/test_layout_modbus_host.py`.

**Lưới an toàn:** App so chữ ký board báo với chữ ký mình tính từ hai file và profile; lệch thì cảnh báo thay vì đọc sai âm thầm. Board lạ thì đọc bảng.

**Đã chốt (điểm 6b):** mã lỗi `LAYOUT_MISMATCH` = 8 (thêm vào `SPLC_ErrorCode` trong `plc_error.h`, [ĐỌC] enum hiện có 0..7); thanh ghi chọn chỉ số là thanh ghi đầu cửa sổ mục, có echo; giữ `rsv` mỗi mục. Thanh ghi chọn `0x0A50` là thanh ghi ghi duy nhất trong vùng này, cần một trình xử lý ghi chỉ chấp nhận địa chỉ đó. `SPLC_ERROR_LAYOUT_MISMATCH` = 8 đã thêm vào `plc_error.h` (không đổi giá trị cũ). `SPLC_WIRE_PROFILE_V4` = 4 đã thêm vào enum ở `plc_device.h`; `SPLC_CAP_LAYOUT_TABLE` (bit 18) định nghĩa trong `splc_layout_table.h`. Cả hai còn là đề xuất của điểm 5 (mục 11); wifi-io vẫn báo 3.

## 8. Đồng bộ với App

Gói bàn giao: hai file `splc_locate_block_mapping.h` và `splc_config_block.h` (thuật toán App cài); `splc_layout_table.h` là phần của firmware, App chỉ cần biết bố cục bảng ở mục 7; board profile từng board; bộ vector kiểm thử JSON `test/vectors/splc_layout_vectors.json` (5 profile mẫu: header, chữ ký, 15 mục đủ 12 trường, cuối chuỗi, offset trong khối), sinh bằng `test/gen_layout_vectors.py` từ bản C thật và đối chiếu bản Python tham chiếu; `--check` so file với bản sinh lại; mô tả thuật toán bằng lời.
- App viết bằng ngôn ngữ nào là việc của họ; họ cài thuật toán và đối chiếu vector, không phải chia sẻ mã.
- Vòng phản hồi: App thấy profile không hợp lý thì báo lại, firmware sửa và gửi bản mới.
- Tin gửi App chỉ dựa trên log, test và tài liệu đã chốt; không nêu cấu trúc code của App.

## 9. Các mốc thực hiện [ĐỀ XUẤT]

Cả bốn mốc thuộc V4. wifi-io dùng cách tính mới ở mọi mốc, giá trị bằng V3. Sang mốc sau chỉ khi mốc trước cho kết quả giống hệt (địa chỉ, offset, Flash record) trên wifi-io.

- **M1, nền tảng** [CHỐT điểm 7, phạm vi (i)]: ba file thư viện (mapping, công thức, bảng mô tả), thuật toán sinh địa chỉ, công thức stride và offset của mọi khối có tham số (mục 4.7), profile mặc định wifi-io, bảng mô tả `0x0A40` (đọc theo chỉ số, cửa sổ 13 thanh ghi), chữ ký CRC-32, mã lỗi `LAYOUT_MISMATCH` = 8, WireProfile V4 và bit capability 18 theo mục 5.7 (giá trị đề xuất), test host, vector JSON. Thuật toán, bảng mô tả và vector chấp nhận `MQTT_PUB_TAGS` và `TCP_TAGS` > 8. Firmware chạy thật với số tag > 8 chưa nằm trong M1. [ĐÃ LÀM 17/12/2026, chờ chủ dự án duyệt và commit] Mọi hạng mục M1 đã có code và test host; điểm 5 vẫn chờ App.
- **M2, firmware dùng offset từ công thức** [CHỐT 17/12/2026]: thay struct cố định bằng offset ở mục 4.7 và 4.8, từng loại một (TCP client trước). `_Static_assert` so với `offsetof` của struct cũ. Với loại có số tag (Pub/HTTP, TCP client), M2 của loại đó gồm luôn phần số tag: mảng tĩnh theo số tag (mục 4.6), bộ phân tích template nhiều chữ số, `SPLC_MQTT_FMT_MAX_TAGS` theo hai macro số tag. Firmware không include header mới khi còn hằng khóa cứng 8.
- **M3, kích thước theo tham số:** phần còn lại: số khối, mặt nạ nháp, Flash record, số sector Payload, độ dài chuỗi cụm Broker/Will (mục 4.8) theo tham số.
- **M4, lớp board người dùng:** `SPLC_BOARD_USER`, số tag sinh từ layout, mặt nạ nháp 64 bit. Khi có nhu cầu.

Địa chỉ, stride, offset theo tham số đã đúng từ M1. Để firmware chạy thật: board đổi số khối hoặc số pin cần M3; board đổi số tag cần M2 (đã gồm phần số tag); board đổi độ dài chuỗi cần M2 và M3.

[CHỐT] Không có assert tạm "số tag ≤ 8": số tag là tham số, thư viện phải xử lý đúng số block và số tag mà board khai (mục 4.3). Số 8 chỉ là hằng đang gõ cứng; phần số tag đi cùng M2 của loại đó nên không có khoảng hở giữa M2 và M3.

## 10. Kiểm thử

1. Test host (gcc, không build ARM): thuật toán ra đúng bảng 5.6 cho wifi-io; mọi `_Static_assert` có ca vi phạm kiểm được.
2. Vector JSON cho ít nhất: wifi-io; một profile `RSV` = 0 với số khối khác; một profile có `CHAIN_START` khác (nhiều rule); một profile có số tag khác 8 (ví dụ `MQTT_PUB_TAGS` = 13), từ M1 ở mức địa chỉ và bảng mô tả (`gen_layout_vectors.py --check`); firmware chạy thật khi phần số tag của M2 xong.
3. Mỗi loại đổi ở M2: build ARM wifi-io (chủ dự án tự build, nạp), so địa chỉ và bản ghi Flash với trước.
4. Chữ ký layout: đổi một giá trị thì chữ ký đổi; cùng giá trị thì giống (`test_layout_table_host.py`, kiểm với `zlib.crc32`).
5. Bản sao thuật toán phía App lệch: chặn bằng vector và `SPLC_BLOCK_MAPPING_VERSION` trong chữ ký.

## 11. Điểm còn mở

Chỉ còn một điểm.

| Điểm | Nội dung | Trạng thái |
|---|---|---|
| 5 | Số hiệu WireProfile V4, bit capability | [ĐỀ XUẤT] đã viết ở mục 5.7 (V4 = 4, bit 18; wifi-io giữ báo 3 tới khi App xác nhận); chờ App, báo sau khi thiết kế chạy đúng trên wifi-io |

- [CHỐT] Số tag không có assert tạm ≤ 8; phần số tag làm cùng M2 (mục 9).
- [CHỐT] Cụm Broker/Will/TLS/Commit: tham số hóa bốn độ dài chuỗi, TLS giữ cố định (mục 4.8).
- [CHỐT] Điểm treo `CHAIN_START`/`RSV`: `RSV` ≠ 0 chỉ của wifi-io; board khác `RSV` = 0 và khai `CHAIN_START` sau vùng cố định, không ở `0x0100` (mục 5.2, 5.5).

Đã chốt: điểm 1 (mapping chỉ liệt kê khối sinh), 2 (`CHAIN_START` tham số, RULE_XFER), 3 (`ALIGN` riêng), 4 (mọi chuỗi là tham số), 6 và 6b (bảng đọc theo chỉ số, cửa sổ 13 thanh ghi, `LAYOUT_MISMATCH` = 8), 7 (hai macro số tag `MQTT_PUB_TAGS` và `TCP_TAGS`, phạm vi M1 cách (i), kết quả đọc ở mục 4.6), 8 (vùng cố định đã dò).