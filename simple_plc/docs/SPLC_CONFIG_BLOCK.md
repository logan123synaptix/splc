# SimplePLC — Cơ chế khối cấu hình (splc_config_block)

Trạng thái: **bản nháp [ĐỀ XUẤT], soạn lại 16/12/2026 cho nhánh `v4` (tách từ `main`, local của chủ dự án). Chưa có code `splc_config_block.h` và `splc_locate_block_mapping.h`.** **Mục 11 đến 16 là thiết kế v4 và được ưu tiên khi mâu thuẫn với mục 1 đến 10.** Mục 1 đến 10 giữ làm nền: mục 2 đến 4 đọc từ code splc `main` `f228c9e` (đã có TCP client, Headers HTTP, Commit 7 thanh ghi, `SPLC_CONFIG_FLASH_VER` = 3), mục 5 đến 10 là đề xuất ngày 14/12/2026 và thư phản hồi của App, đã chỉnh cho TCP client. Bản trao đổi và quyết định ngày 16/12/2026 ghi trong mục 11 đến 16.

Nhãn: [ĐỌC] đã đọc trong code firmware; [ĐO] đã đo; [SUY LUẬN] tính từ số đã đọc, chưa đo; [ĐỀ XUẤT]; [CHỐT] chủ dự án hoặc App đã chốt; [CHƯA XÁC MINH].

Phạm vi: thư viện splc (`simple_plc/`). Wire hiện hành là WireProfile 3 (wifi-io) và 2 (ba board còn lại); tài liệu này không đổi byte nào của chúng.

## 1. Vấn đề cần giải

Số khối, số pin và địa chỉ thanh ghi của từng loại khối đang nằm rải rác trong header module và `.c`. Một board nặng kết nối (DTU) cần nhiều khối hơn wifi-io. Nếu chỉ nâng số khối, địa chỉ của khối này đè lên khối kế tiếp (mục 5.5 có ba ví dụ tính ra). Mục tiêu: một file `splc_config_block.h` gom số khối, số pin, kích thước; địa chỉ từng khối sinh nối tiếp theo công thức; board hiện tại cho kết quả giống hệt V3.

## 2. Hiện trạng các khối [ĐỌC]

| Khối | Địa chỉ | Số khối | Stride (reg) | Cấu trúc một khối | Cờ build |
|---|---|---|---|---|---|
| Rule | `0x0100..0x073F` | 100 | 16 | 32 B/rule | `MAX_RULES` (100) |
| Timer | `0x0B00..0x0B3F` | 8 | 8 | không pin | không có cờ riêng |
| Counter | `0x0B40..0x0B7F` | 8 | 8 | không pin | không có cờ riêng |
| MB_READ | `0x1000..0x10FF` | 4 | 64 | 16 đầu + 4 pin × 12 | `SPLC_MBM_ENABLE` |
| MB_WRITE | `0x1100..0x11FF` | 4 | 64 | 16 đầu + 4 pin × 12 | `SPLC_MBW_ENABLE` (nằm trong MBM) |
| Pulse | `0x1200..0x127F` (cửa sổ tới `0x12FF`, phần sau đọc 0) | 8 | 16 | không pin, 16 thanh ghi cố định | `SPLC_PULSE_ENABLE` |
| Wi-Fi | `0x1300..0x1338` (cửa sổ tới `0x13FF`) | 1 | 57 | một ảnh 57 thanh ghi | `SPLC_WIFI_ENABLE` |
| Cổng RS-485 | `0x1400..0x143F` | 4 (dung lượng wire) | 16 | một bản ghi cổng | `SPLC_MBM_ENABLE` |
| Zigbee | `0x1700..0x173F` (Flash lưu `0x1700..0x171F`) | 1 | 32 | một ảnh 32 thanh ghi | `SPLC_ZIGBEE_ENABLE` (mặc định 0) |
| Pub / HTTP | `0x2000..0x33FF` | 16 | 320 (`0x140`) | 64 đầu + 256 vùng chuỗi | `SPLC_MQTT_ENABLE` |
| Sub | `0x3400..0x37FF` | 8 | 128 (`0x80`) | 24 đầu + 4 pin × 16 = 88 dùng, 40 dự trữ phải bằng 0 | `SPLC_MQTT_SUB_ENABLE` |
| Broker | `0x3800..0x385F` | 1 | 96 | 84 cấu hình + 12 chỉ đọc | `SPLC_MQTT_ENABLE` |
| Last Will | `0x3860..0x387F` | 1 | 32 | | `SPLC_MQTT_ENABLE` |
| TLS | `0x3880..0x38C6` | 1 | | cửa sổ chunk + trạng thái | `SPLC_MQTT_TLS_CERT_ENABLE` |
| Commit | `0x38E0..0x38E5` (`0x38E6` khi `SPLC_TCP_ENABLE=1`) | 1 | 6 (7 với TCP) | magic, Status, mã lỗi, ActivePub, ActiveSub, ActiveHttp, (+6 ActiveTcp, chỉ đọc) | `SPLC_MQTT_ENABLE` |
| Headers HTTP | `0x3900..0x3BFF` | 16 | 48 (`0x30`) | một chuỗi 95 ký tự + NUL mỗi slot; Flash: Config, bit `0x0200`, 96 B/slot | trong khối `#if SPLC_MQTT_ENABLE` của bảng block [ĐỌC] |
| TCP client | `0x3C00..0x3D9F` | 2 | 208 (`0xD0`) | 80 đầu (cờ, tag, host, heartbeat, registration) + 128 template (255 ký tự); Flash: Config, bit `0x0400`, 416 B/khối | `SPLC_TCP_ENABLE` (mặc định 0 trong `splc_opt.h`) |

Số pin tối đa [ĐỌC]: MB_READ 4, MB_WRITE 4, Sub 4. Pulse không có pin (`PLC_PULSE_MAX_PIN` = 7 là chỉ số chân DO đích). Một khối Pub có tối đa 8 tag (`SPLC_MQTT_MAX_TAGS_PER_BLOCK`); một slot HTTP có 8 field × 12 thanh ghi nằm trong vùng chuỗi (hiện trạng code `75df1a1`; từ 14/12/2026 slot HTTP đổi sang template 512 B và 8 tag như Pub, mục 10).

Kiểm công thức `stride = đầu + max_pins × pin_regs + dự_trữ` với số đã đọc: MB_READ 16 + 4×12 = 64; MB_WRITE 16 + 4×12 = 64; Sub 24 + 4×16 + 40 = 128. Cả ba khớp. Pub/HTTP không áp công thức này (stride 320 cố định, pin/field nằm trong vùng chuỗi).

Vùng cố định, không thuộc khối lặp [ĐỌC bảng block của `plc_modbus_cfg.c`]:

- `0x0000..0x0009` mô tả thiết bị; `0x0010` thông tin bảng rule; `0x0020..0x0029` thông tin tài nguyên.
- `0x0080..0x00BF` bảng kiểu tag (cờ `SPLC_REAL_ENABLE`).
- `0x0800..0x0809` sức khỏe; `0x0810..0x0813` RTC; `0x0820..0x0827` System Tags (cờ `SPLC_SYSTAG_ENABLE`).
- `0x0900..0x09FF` giá trị tag: 128 tag, cố định trên wire.
- `0x0A01..0x0A02` kết quả lệnh; `0x0A08..0x0A09` capability; `0x0A0A` số cổng RS-485 (khi có MBM); `0x0A20..0x0A24` chẩn đoán.
- `0x9000..0x9005` trạng thái cấu hình; `0x9010..0x964F` bảng rule staging (1.600 thanh ghi); `0xA001` phiên bản rule.

Địa chỉ firmware hiện chưa phục vụ [ĐỌC bảng block]: `0x1440..0x16FF`, `0x1740..0x1FFF`, `0x38C7..0x38DF`, `0x38E6` (chỉ phục vụ khi `SPLC_TCP_ENABLE=1`), `0x3DA0..0x8FFF`. Riêng `0x1640..0x167F` và `0x1680..0x16BF` có ghi trong header wire DTU của firmware (`99_splc_dtu_wire.h`) nhưng chưa có code phục vụ. TCP client không dùng vùng này: đã chốt ở `0x3C00..0x3D9F` (App 15/12/2026, đã có code, `docs/firmware/SPLC_LAYOUT_TCP_CLIENT.md`). `0x1640..0x16BF` chỉ còn giữ chỗ cho DTU [CHỐT cũ, giữ nguyên].

Bản đồ Modbus Slave phục vụ SCADA (`plc_mbs`, cờ `SPLC_MODBUS_SLAVE_ENABLE`, mặc định 0) là bản đồ cố định riêng của cổng RS-485 ở vai Slave, không nằm trong bảng block cấu hình ở trên. Cơ chế này không đụng tới nó [ĐỌC].

## 3. Chi phí Flash và RAM mỗi khối

Flash [ĐỌC macro]. RAM [SUY LUẬN từ khai báo mảng tĩnh, chưa đo bằng map file]; mỗi khối cấu hình giữ hai bản: RUNNING và nháp (draft).

| Khối | Flash mỗi khối | RAM mỗi khối | Mặt nạ nháp |
|---|---|---|---|
| Pub / HTTP (slot) | 128 B ở Config + 512 B ở Payload | 1.280 B (640 chạy + 640 nháp) | `uint32_t`, có `_Static_assert` (số slot + 1 < 32) |
| HTTP Headers (mới 14/12/2026) | 96 B ở Config, section riêng (mục 10) | 192 B (96 chạy + 96 nháp) [SUY LUẬN, chưa đo] | đi theo cờ nháp của slot [ĐỀ XUẤT, chưa đọc `plc_mqtt.c`] |
| TCP client (mới 15/12/2026) | 416 B ở Config (template 255 ký tự nằm trong Config, không dùng slot Payload) | ≈ 2 KB cho 2 khối (832 chạy + 832 nháp + đệm payload 256 + trạng thái) [SUY LUẬN từ `SPLC_LAYOUT_TCP_CLIENT.md` §9, chưa đo] | [CHƯA XÁC MINH] |
| Sub | 176 B ở Config | 916 B (176 chạy + 256 nháp + 484 hàng đợi, `SPLC_MQTT_SUB_FIFO_DEPTH` = 1) | `uint8_t`, có assert ≤ 8 |
| MB_READ | 128 B ở Config | 256 B (128 + 128) | `uint8_t`, chưa thấy assert số khối ≤ 8 |
| MB_WRITE | 128 B ở Config | 256 B (128 + 128) | `uint8_t`, chưa thấy assert |
| Pulse | 32 B ở Rule | 64 B (32 + 32) | `uint8_t`, có assert ≤ 8 |
| Timer + Counter | 128 B tổng ở Rule | chưa đo | `uint16_t` (8 + 8 bit), chưa thấy assert |

Tổng các mảng tĩnh đã đọc của wifi-io (MQTT 20.944 B gồm broker và Will, MB_READ 1.088 B gồm bảng cổng 1 cổng, MB_WRITE 1.024 B, Pulse 512 B, Sub 7.328 B) là khoảng **30.896 B** [SUY LUẬN]. Con số này chưa gồm trạng thái chạy của từng khối (`block_rt_t`), Timer/Counter và bộ đệm HTTP. So với RAM bản build ARM gần nhất 115.144 B (41,34% của 272 KB) [ĐO, số do chủ dự án báo], các mảng này chiếm khoảng 27%. Flash cùng bản đó: 185.544 B (90,60% của 200 KB), còn 19.256 B [ĐO]. So bản trước (180.088 B, 112.736 B) tăng 5.456 B Flash và 2.408 B RAM, nguyên nhân [CHƯA XÁC MINH]. Khoản lớn nhất là 16 slot Pub/HTTP (20.480 B hai bản).

## 4. Flash: sức chứa còn lại [ĐỌC]

Flash 256 KB, firmware 200 KB, sector 8 KB. Phần dữ liệu có 6 vùng (Rule, Payload, Retain, Retain backup, Cert, Config) và 1 sector Security, tổng 7 sector = 56 KB. Số sector của Rule, Payload, Config là tùy chọn (`SPLC_FLASH_STORE_*_NUM`); Retain bắt buộc 1.

**Bản ghi Config** (một bản, header 16 B ghi sau cùng, mỗi phần có một bit cờ):

| Phần | Bit | Byte |
|---|---|---|
| Header | | 16 |
| MB_READ (4 × 128 + bảng cổng 128) | `0x0001` | 640 |
| MB_WRITE | `0x0002` | 512 |
| Kiểu tag | `0x0004` | 128 |
| Zigbee | `0x0008` | 64 |
| Last Will | `0x0010` | 64 |
| Wi-Fi | `0x0020` | 114 |
| Broker | `0x0040` | 192 |
| Outbound (payload_seq 4 + payload_crc32 4 + 16 × 128) | `0x0080` | 2.056 |
| Sub | `0x0100` | 1.408 |
| Headers HTTP (16 × 96) [ĐỌC macro `splc_flash_define.h`] | `0x0200` | 1.536 |
| **Tổng, bật hết, chưa tính TCP** | | **6.730** |
| TCP client (2 × 416) [ĐỌC macro] | `0x0400` | 832 |
| **Tổng, bật hết, gồm TCP** | | **7.562** |

Sector Config là 8.192 B. Hiện trạng code `f228c9e` [ĐỌC macro; số khớp `SPLC_LAYOUT_TCP_CLIENT.md` §2]: bật hết khi tắt TCP là 6.730 B (còn 1.462 B); bật TCP thêm 832 B thành **7.562 B, còn 630 B**. Build không có Zigbee dư thêm 64 B [SUY LUẬN]. `SPLC_CONFIG_FLASH_VER` đã là 3 trong code [ĐỌC], bit lạ vẫn bị từ chối. Firmware từ chối bản ghi có bit lạ, `ver` lạ hoặc `body_len` không khớp cờ; kích thước từng phần được `_Static_assert` đối chiếu với header module.

**Bản ghi Rule**: 8 + 100 × 32 + 128 (Timer/Counter) + 4 + 256 (Pulse) = 3.596 B trong 8.192 B, còn 4.596 B.

**Vùng Payload**: 16 slot × 512 B = 8.192 B, đúng một sector, **không còn dư**. Thêm slot Pub/HTTP hay nới body quá 512 B đều cần thêm sector Payload (firmware mất 8 KB, còn 192 KB) [SUY LUẬN].

## 5. Đề xuất cơ chế [ĐỀ XUẤT]

### 5.1 Bộ mô tả một loại khối

Mỗi loại khối có một mô tả:

`{ base, count, stride, header_regs, pin_regs, max_pins, reserved_regs, flash_bytes, flash_section }`

- Địa chỉ khối `k` = `base + k × stride`.
- Khối có pin: `stride = header_regs + max_pins × pin_regs + reserved_regs`.
- Pin khác nhau theo loại (MB 12 thanh ghi, Sub 16, field HTTP 12), nên `pin_regs` thuộc từng loại.
- Timer, Counter, Pulse không có pin: `max_pins = 0`.
- Pub/HTTP giữ stride cố định 320 (pin/field nằm trong vùng chuỗi).

### 5.2 Một nguồn hằng số

Firmware khai ở `splc_config_block.h`; App lấy cùng giá trị từ **bảng mô tả chỉ đọc** firmware trả khi kết nối, kèm WireProfile mới (V4). Với board hiện tại, V4 phải cho đúng các giá trị V3 đang dùng; test host so từng loại khối.

### 5.3 Quy tắc xếp địa chỉ

- Các vùng cố định ở mục 2 không sinh tự động.
- Các loại khối có pin và khối kết nối (MB_READ, MB_WRITE, Pub/HTTP, Sub, TCP client) được xếp nối tiếp từ một địa chỉ đầu đã định, theo thứ tự cố định trong header.
- Timer, Counter, Rule: nghiêng về giữ nguyên chỗ cũ ở giai đoạn đầu, chưa vào cơ chế. Cần App cho ý kiến (mục 7).
- Pulse, Wi-Fi, bảng cổng RS-485: nội dung và Flash giữ nguyên, nhưng **cửa sổ địa chỉ** vào chuỗi để không bị khối đứng trước đè (mục 5.6).

### 5.4 Ràng buộc kiểm lúc build

- Mặt nạ nháp: số khối ≤ số bit; nâng kiểu `uint8_t` lên 16/32 bit khi cần, đồng thời thêm `_Static_assert` cho MB_READ, MB_WRITE, Timer/Counter hiện chưa có.
- Tổng bản ghi Config ≤ `SPLC_FLASH_CONFIG_SIZE`; bản ghi Rule ≤ vùng Rule; Payload ≤ vùng Payload.
- Tổng tag ≤ 128 (cửa sổ `0x0900..0x09FF`).
- Các cửa sổ địa chỉ sinh ra không đè nhau và không đè vùng cố định (assert theo từng cặp).
- RAM: in tổng kích thước mảng khối lúc build để người dùng thấy trước khi nạp.

### 5.5 Ví dụ cho thấy vì sao cần xếp tự động [SUY LUẬN từ số ở mục 2]

- MB_READ từ 4 lên 8 khối: cửa sổ thành `0x1000..0x11FF`, **đè MB_WRITE ở `0x1100`**. Flash +512 B (Config bật hết 5.706 B), RAM +1.024 B.
- Pub/HTTP từ 16 lên 32 slot: cửa sổ thành `0x2000..0x47FF`, **đè Sub ở `0x3400`**; mặt nạ `uint32_t` hết chỗ (32 slot + broker + Will = 34 bit); Payload cần 2 sector.
- Sub từ 8 lên 16 khối: cửa sổ thành `0x3400..0x3BFF`, **đè Broker ở `0x3800`**.

### 5.6 Khai báo từng loại khối và sinh địa chỉ [ĐỀ XUẤT]

**Khai báo** trong `splc_config_block.h`. Mỗi giá trị bọc `#ifndef` để `splcopts.h` ghi đè; mặc định bằng hiện tại.

| Loại khối | Tham số khai báo (mặc định) | Dẫn xuất |
|---|---|---|
| MB_READ | `BLOCKS` 4, `HDR` 16, `PIN_REGS` 12, `MAX_PINS` 4, `RSV` 0 | `STRIDE` = 64, `SPAN` = 4 × 64, Flash mỗi khối = `STRIDE` × 2 = 128 B |
| MB_WRITE | `BLOCKS` 4, `HDR` 16, `PIN_REGS` 12, `MAX_PINS` 4, `RSV` 0 | `STRIDE` = 64, Flash mỗi khối 128 B |
| Pulse | `BLOCKS` 8, `BLOCK_REGS` 16, `WINDOW` 256 | `SPAN` = `WINDOW`, Flash = 8 × 32 = 256 B (ở Rule) |
| Wi-Fi | `REGS` 57, `WINDOW` 256 | `SPAN` = `WINDOW`, Flash 114 B |
| Bảng cổng RS-485 | `PORTS_WIRE` 4, `PORT_REGS` 16 | `SPAN` = 64, Flash 128 B (nằm trong phần MB_READ) |
| Pub / HTTP | `SLOTS` 16, `HDR` 64, `TMPL` 256 | `STRIDE` = 320, Flash 128 B (Config) + 512 B (Payload) mỗi slot; HTTP thêm 96 B Headers ở Config (mục 10) |
| Sub | `BLOCKS` 8, `HDR` 24, `PIN_REGS` 16, `MAX_PINS` 4, `RSV` 40 | `STRIDE` = 128, Flash mỗi khối = (`HDR` + `MAX_PINS` × `PIN_REGS`) × 2 = 176 B |
| Broker, Will, TLS, Commit | độ lệch cố định so với đầu cụm: `+0x00`, `+0x60`, `+0x80`, `+0xE0` | cụm 0x100 thanh ghi |
| Headers HTTP | `SLOT_REGS` 48 (wire, cố định); số slot = `SLOTS` của Pub/HTTP | `SPAN` = `SLOTS` × 48, Flash 96 B/slot (Config) |
| TCP client | `BLOCKS` 2, `BLOCK_REGS` 208 (wire, cố định) | `SPAN` = 2 × 208 = 416, Flash 416 B/khối (Config) |

Công thức dẫn xuất (một chỗ duy nhất, mọi module dùng lại):

- `STRIDE = HDR + MAX_PINS × PIN_REGS + RSV` (Pub/HTTP: `HDR + TMPL`).
- Độ lệch pin `i` trong khối = `HDR + i × PIN_REGS`; địa chỉ khối `k` = `BASE + k × STRIDE`; địa chỉ pin = địa chỉ khối + độ lệch pin. Các độ lệch này hiện còn nằm tay trong từng header module, sau này đọc từ đây.
- `ALIGN(x)` = làm tròn lên bội của `0x100`.

**Chuỗi sinh địa chỉ.** Chuỗi 1 bắt đầu ở `0x1000`, chuỗi 2 bắt đầu ở `0x2000`. Mỗi mục bắt đầu tại `ALIGN(cuối mục trước)`:

| Chuỗi | Thứ tự | Công thức đầu mục |
|---|---|---|
| 1 | MB_READ, MB_WRITE, Pulse, Wi-Fi, bảng cổng | `0x1000`; mục sau = `ALIGN(đầu + SPAN)` của mục trước |
| 2 | Pub/HTTP, Sub, cụm Broker/Will/TLS/Commit, cửa sổ Headers HTTP, TCP client [ĐO 16/12/2026 bằng script, mục 13.6] | `0x2000`; mục sau = `ALIGN(đầu + SLOTS × STRIDE)` của mục trước |

Mốc cố định, không sinh: `0x1640..0x16BF` giữ chỗ DTU [CHỐT], Zigbee `0x1700`, và các vùng cố định ở mục 2. `_Static_assert`: cuối chuỗi 1 ≤ `0x1640`, cuối chuỗi 2 ≤ `0x8FFF`, không chạm mốc cố định.

**Kiểm bằng script tạm trên PC [ĐO]** (Python, chưa phải test C của firmware): với mặc định, chuỗi sinh ra đúng bản đồ hiện hành cho cả 13 địa chỉ đầu mục (`0x1000`, `0x1100`, `0x1200`, `0x1300`, `0x1400`, `0x2000`, `0x3400`, `0x3800`, `0x3860`, `0x3880`, `0x38E0`, và từ 16/12/2026 thêm Headers `0x3900`, TCP `0x3C00`; số liệu chi tiết ở mục 13.6). Ví dụ cấu hình khác:

| Cấu hình | Kết quả |
|---|---|
| DTU-A: MB_READ 8, MB_WRITE 8 | MB_WRITE `0x1200`, Pulse `0x1400`, Wi-Fi `0x1500`, bảng cổng `0x1600..0x163F`; vừa khít trước `0x1640`. Chuỗi 2 không đổi. |
| DTU-B: Sub 16 | Sub `0x3400..0x3BFF`; Broker `0x3C00`, Will `0x3C60`, TLS `0x3C80`, Commit `0x3CE0`, Headers `0x3D00..0x3FFF`, **TCP `0x4000..0x419F`** (không còn ở `0x3C00`) [ĐO 16/12/2026]. |
| MB_READ 16, MB_WRITE 8 | Bảng cổng sang `0x1800`, vượt `0x1640`: **assert lúc build chặn**. |

Hệ quả: với DTU-A và DTU-B, địa chỉ Pulse, Wi-Fi, bảng cổng hoặc Broker, Will, TLS, Commit, Headers, TCP client **khác V3** (DTU-A giữ nguyên chuỗi 2 nên Headers và TCP không đổi). Vì vậy cần bảng mô tả chỉ đọc và V4 (mục 5.2): App không được ghi cứng các địa chỉ này cho board đã đổi số khối. Với board giữ mặc định (wifi-io) mọi địa chỉ giữ nguyên V3.

### 5.7 Phiên bản layout

Bản ghi Config đã có `ver`, cờ phần và `body_len` để từ chối cấu hình không khớp (mục 4). Đề xuất thêm một "chữ ký layout" 32 bit sinh từ bảng mô tả, lưu trong header Config, để cấu hình ghi với layout khác bị từ chối rõ ràng thay vì đọc sai. Cần bàn: có đổi `ver` hay dùng 4 byte dự trữ trong header.

## 6. Lớp board người dùng [ĐỀ XUẤT; giai đoạn 3, mục 11.2]

Hiện tại mỗi `board_<sku>.c` cài `board_hw_init()`, `board_get_tag_layout()`, `board_get_modbus_transport()`, khai `g_device_resource_info` (gồm `wire_profile` đặt tay), `SPLC_BOARD_CHECK_SELECTED`, `SPLC_BOARD_CHECK_TAG_COUNT` [ĐỌC]. Điểm "đóng" cho board mới [ĐỌC]:

- Danh sách `SPLC_BOARD` 1..7 trong `splc_opt.h`, các cờ `BOARD_*` trong `board_config.h`.
- `MAX_TAGS` sửa tay từng board trong `board_tag_define.h` (112, 128, 128, 112, 104 cho năm board có mục; Datalogger và DTU_WIFI không có mục `MAX_TAGS`).
- Bảng 7 dòng trong `cmake_modules/splc_select.cmake`; chỉ 4 file board khớp tên bảng (zigbee_io, ethernet_wifi_gateway, wifi_io, dtu_zigbee). `board_dtu.c` rỗng (0 dòng) và không khớp tên `dtu_wifi`.

Đề xuất:

- Thêm `SPLC_BOARD_USER` và `board_user.c` mẫu, người dùng tự cài bốn hàm trên và khai bảng mô tả.
- `MAX_TAGS` sinh từ `SPLC_TagLayout`; capability và `wire_profile` sinh từ các cờ cấu hình thay vì viết tay.
- Giữ 7 board hiện có làm ví dụ, kết quả wire không đổi.

Rule tham chiếu theo **chỉ số tag**, không theo địa chỉ khối [ĐỌC], nên đổi số khối không làm rule lệch. Rule chỉ lệch khi đổi bố cục tag của board hoặc `rule_ref` của Timer.

## 7. Phản hồi của team App (thư 14/12/2026)

Cột "Firmware" ghi trạng thái phía firmware; chưa mục nào chuyển thành [CHỐT] chỉ vì App đề nghị.

| App trả lời / đề nghị | Firmware |
|---|---|
| Đọc bảng mô tả mỗi lần kết nối. Một địa chỉ cố định, ≤ 80..100 thanh ghi, đọc trong 1 request (FC `0x64` tối đa 105 thanh ghi) | [ĐỀ XUẤT] mục 9: 64 thanh ghi (13 mục, có TCP) |
| V4 song song V3; wifi-io và board hiện hành giữ WireProfile 3 | Khớp đề xuất firmware. Lưu ý: ba board còn lại đang là V2 [ĐỌC] |
| TCP_CLIENT và DTU bàn riêng sau | TCP client đã làm xong theo bảng App 15/12/2026 (`0x3C00`, 2 × 208, bit 17); chỉ DTU còn giữ chỗ `0x1640..0x16BF` [CHỐT] |
| Timer, Counter, Rule giữ địa chỉ cố định | Khớp đề xuất firmware |
| Số khối App hỗ trợ (V3): Rule 100, Timer 8, Counter 8, Pulse 8, MB_READ 4, MB_WRITE 4 (4 pin), Pub + HTTP 16 (8 tag/field), Sub 8 (4 pin) | Trùng số đã đọc ở mục 2 |
| Mã lỗi riêng khi lệch layout, ví dụ 9 = LAYOUT_MISMATCH | [ĐỀ XUẤT] mục 9.3 |
| Bảng trả base của cả 5 loại chuỗi 1 và của Sub, Broker, Will, TLS, Commit; cấu trúc trong khối giữ cố định | [ĐỀ XUẤT] mục 9.2 |
| Chốt Pub/HTTP chung hay tách, mặt nạ, độ dài từng trường chuỗi | [ĐỀ XUẤT] mục 9.4; độ dài trường HTTP [CHỐT chủ dự án 14/12/2026] mục 10 |
| Giữ preset mặc định để vẽ offline. Trần 128 tag, 100 rule có thể hết trước số khối | Ghi nhận; trần không đổi |

## 8. Chưa xác minh

- RAM thật của từng khối: chưa đo bằng map file; chưa tính `block_rt_t`, `timer_cfg_t`, `counter_cfg_t`, bộ đệm HTTP. [CHƯA XÁC MINH]
- Có `_Static_assert` số khối ≤ 8 cho MB_READ, MB_WRITE, Timer/Counter hay không: chưa thấy trong `.c`; chưa tìm hết các file. [CHƯA XÁC MINH]
- Tổng Config 5.130 B của wifi-io tính từ macro, chưa đo trên board. [CHƯA XÁC MINH]
- Chuỗi sinh địa chỉ ở mục 5.6 và 12 mới kiểm bằng script Python trên PC (mô hình tham chiếu, chưa lưu vào repo); chưa có code `splc_config_block.h`, chưa có test C, chưa build ARM, chưa chạy trên board. [CHƯA XÁC MINH]
- Cờ build của cửa sổ Headers: bảng block đặt trong `#if SPLC_MQTT_ENABLE`; chưa đọc xem module HTTP có cờ riêng không. [CHƯA XÁC MINH]
- Quy tắc căn `0x100` và thứ tự trong chuỗi là lựa chọn của firmware, chưa bàn với App. [ĐỀ XUẤT]
- Địa chỉ `0x0A40`: đã tìm trong bảng block và `.c`/`.h` của thư viện, chưa thấy ai dùng; chưa thử trên board. [CHƯA XÁC MINH]
- Địa chỉ `0x3900..0x3BFF` (cửa sổ Headers): từ `f228c9e` bảng block có dòng này (trong `#if SPLC_MQTT_ENABLE`) [ĐỌC 16/12/2026]; chưa thử trên board bằng số liệu của tài liệu này, chưa thử qua secure link FC `0x64`. [CHƯA XÁC MINH]
- Bảng mô tả, mã lỗi 9, cửa sổ Headers và slot HTTP mới (mục 10): chưa có code. [CHƯA XÁC MINH]
- Chỗ lưu chữ ký trong header Config (4 byte dự trữ hay tăng `ver`): chưa kiểm header. [CHƯA XÁC MINH]

## 9. Bảng mô tả khối [ĐỀ XUẤT; giai đoạn 1, mục 11.2]

### 9.1 Địa chỉ và đầu bảng

Vùng `0x0A40..0x0AA3` (100 thanh ghi), chỉ đọc, địa chỉ không đổi ở mọi cấu hình. Đang dùng `0x0A40..0x0A7F` (64 thanh ghi, 13 mục có TCP client), phần còn lại đọc 0 để dự phòng. Có trên cả board V3. Giá trị 32 bit: word cao trước.

| Offset | Nội dung | Mặc định |
|---|---|---|
| +0 | Magic | `0x5342` |
| +1 | Phiên bản bảng | 1 |
| +2..+3 | Chữ ký layout (32 bit) | tính từ bảng |
| +4 | Số mục | 13 |
| +5 | Số thanh ghi mỗi mục | 4 |
| +6 | Url HTTP tối đa (ký tự) | 79 |
| +7 | CustomHeaders tối đa | 95 |
| +8 | Body Custom của HTTP tối đa | 512 |
| +9 | CustomTemplate của MQTT_PUB tối đa | 512 |
| +10..+11 | Dự trữ | 0 |

### 9.2 Các mục (từ +12, mỗi mục `base, count, max_pins, stride`)

Thứ tự mục cố định. Loại khối bị tắt khi build: cả `base` và `count` bằng 0.

| Mục | Offset | Khối | base | count | max_pins | stride |
|---|---|---|---|---|---|---|
| 0 | +12 | MB_READ | `0x1000` | 4 | 4 | 64 |
| 1 | +16 | MB_WRITE | `0x1100` | 4 | 4 | 64 |
| 2 | +20 | Pulse | `0x1200` | 8 | 0 | 16 |
| 3 | +24 | Wi-Fi | `0x1300` | 1 | 0 | 57 |
| 4 | +28 | Cổng RS-485 (dung lượng wire; số cổng thật ở `0x0A0A`) | `0x1400` | 4 | 0 | 16 |
| 5 | +32 | Pub / HTTP | `0x2000` | 16 | 8 | 320 |
| 6 | +36 | Sub | `0x3400` | 8 | 4 | 128 |
| 7 | +40 | Broker | `0x3800` | 1 | 0 | 96 |
| 8 | +44 | Last Will | `0x3860` | 1 | 0 | 32 |
| 9 | +48 | TLS | `0x3880` | 1 | 0 | 71 |
| 10 | +52 | Commit | `0x38E0` | 1 | 0 | 6 |
| 11 | +56 | Cửa sổ Headers HTTP | `0x3900` | 16 | 0 | 48 |
| 12 | +60 | TCP client | `0x3C00` | 2 | 0 | 208 |

Cửa sổ Headers nằm ngay sau cụm Commit và TCP client là mục cuối của chuỗi 2 (đứng ngay sau Headers): với mặc định V3, `ALIGN(0x38E6)` = `0x3900`, 16 × 48 = `0x300` thanh ghi, tới `0x3BFF`. `_Static_assert`: cuối chuỗi 2 ≤ `0x8FFF`. Ví dụ DTU-B (Sub 16): Commit `0x3CE0`, Headers `0x3D00`, TCP `0x4000` [ĐO bằng script 16/12/2026].

### 9.3 Chữ ký layout và mã lỗi 9

- Chữ ký = CRC-32/ISO-HDLC của các thanh ghi +0..+1 và +4..+63, byte cao trước.
- Firmware lưu chữ ký cùng bản ghi Config. Lúc khởi động, chữ ký lưu khác chữ ký hiện tại: không nạp cấu hình, Commit +1 = 3 (ERROR), +2 = **9 (LAYOUT_MISMATCH)**, giữ tới khi có commit thành công.
- App đọc chữ ký trong bảng để biết preset đang dùng có khớp board không. Firmware không nhận chữ ký từ App trong đợt này.

### 9.4 Pub và HTTP: chung một bảng

Giữ chung 16 slot, stride 320, phân biệt bằng BlockKind. Tách bảng sẽ tốn thêm địa chỉ, RAM và đường code trong khi Flash firmware chỉ còn 19.256 B. MQTT_PUB đã dùng CustomTemplate 512 ký tự từ V3 [ĐỌC]. Mặt nạ nháp `uint32_t` chứa được tối đa 30 slot (cộng broker và Will) [ĐỌC assert]; trên 30 slot phải đổi sang 64 bit. Vùng Payload hiện hết chỗ ở 16 slot (mục 4).

## 10. Slot HTTP với body 512 B [CHỐT chủ dự án 14/12/2026; App xác nhận a, b, c, phần còn lại chờ App]

Thay hoàn toàn "phương án 2" của bản trước (cửa sổ mở rộng `0x6000`, capability bit 18), đã lỗi thời. Tài liệu chuẩn là `firmware/SPLC_LAYOUT_HTTP.md` (mục 3 đến 8); mục này tóm tắt phần ảnh hưởng tới cơ chế khối.

Slot chính (`0x2000 + k × 0x140`):

| Offset | Nội dung |
|---|---|
| +0..+5 | ControlFlags, trig, interval, timeout, busy, status |
| +6 | TagCount (0..8 với HTTP, 0 = webhook tĩnh; Pub giữ 1..8 đến V4) |
| +7..+14 | TagIndices[8], `0xFFFF` nếu không dùng |
| +15, +16 | done, error |
| +17 | TagDecimals, như Pub (App ghi 0) |
| +18..+23 | dành riêng, phải 0 |
| +24..+63 | Url: 79 ký tự + NUL (40 thanh ghi), nằm trong Config |
| +64..+319 | CustomTemplate: 512 ký tự (256 thanh ghi), nằm trong Payload |

Cửa sổ Headers: slot k ở `0x3900 + 0x30 × k`, 48 thanh ghi = 95 ký tự + NUL, 16 slot tới `0x3BFF`; lưu ở section Config mới (cờ `0x0200`, 16 × 96 B = 1.536 B).

- Mã PayloadMode: chỉ nhận 2 = Custom; vị trí bit 4..5 giữ nguyên (bit 6..7 của HTTP là mTLS và CaSource). Raw và bảng Fields bỏ hẳn.
- Body: tối đa 512 byte sau khi thay token, quá thì mã 4. `{val1}..{val8}` lấy theo TagIndices (+7..+14), số tag theo TagCount (0 tag thì không có giá trị để thay).
- Content-Type: firmware tự thêm `application/json` khi Headers không có dòng Content-Type.
- Không thêm bit capability và không đổi WireProfile; App và firmware đi cùng phiên bản. `ver` Config tăng 2 lên 3; board nạp firmware mới phải Deploy lại qua đường cục bộ.
- Với cơ chế khối (V4): stride Pub/HTTP vẫn 320; cửa sổ Headers là mục 11 của bảng mô tả (mục 9.2); Config thêm section Headers (mục 4); Payload vẫn đúng 8.192 B.
## 11. Mục tiêu và phạm vi

### 11.1 Mục tiêu [CHỐT, chủ dự án 16/12/2026]

Board khác wifi-io phải **đổi layout dễ dàng**: số khối, số pin, số tag mỗi khối, độ dài chuỗi, mà không bị kẹt mãi ở layout wifi-io (V3). Địa chỉ Modbus là địa chỉ logic, không phụ thuộc Flash; dev khai tham số trong một file, địa chỉ được tính, giới hạn chỉ là "vừa Flash" và các giới hạn kiểm lúc build (13.5). Firmware và App phát triển song song, nên mỗi board mới firmware gửi trước cho App tham số layout của board đó; App tính được địa chỉ bằng cùng thuật toán, báo lại nếu không hợp lý.

### 11.2 Ba giai đoạn [CHỐT 16/12/2026: wifi-io là board V4 với giá trị bằng V3, không phải dùng lại V3]

| Giai đoạn | Nội dung | Điều kiện làm |
|---|---|---|
| **G1, bản đầu v4** | Hai file thư viện (`splc_locate_block_mapping.h`, `splc_config_block.h`), thuật toán sinh địa chỉ, board profile của wifi-io = **mặc định**. Bảng mô tả `0x0A40`, chữ ký layout CRC-32, mã lỗi 9 `LAYOUT_MISMATCH`, WireProfile V4. Giá trị số khối, số tag, độ dài chuỗi bằng V3 nên địa chỉ và layout trong khối **giống hệt V3**. Test host và vector kiểm thử cho App. | Làm ngay trên nhánh `v4` |
| **G2, board đầu tiên đổi layout trong khối** | Module đọc offset và kích thước từ file thay cho struct cố định (số tag, độ dài chuỗi); bộ phân tích template nhiều chữ số; mảng tĩnh, mặt nạ nháp và Flash theo tham số. | Có một board thật sự cần số tag hoặc độ dài chuỗi khác mặc định |
| **G3** | Lớp board người dùng (`SPLC_BOARD_USER`, `MAX_TAGS` sinh từ layout), nâng mặt nạ nháp lên 64 bit. | Khi có nhu cầu |

Bảng `0x0A40` và chữ ký layout **bắt buộc và nằm trong G1** [CHỐT 16/12/2026]: wifi-io là board V4, nên báo bảng và chữ ký như mọi board V4; App so chữ ký board báo với chữ ký mình tính từ hai file và profile. Số hiệu WireProfile V4 chốt cùng App.

### 11.3 Ràng buộc bất biến của G1 [ĐỀ XUẤT]

- Nội dung các khối cấu hình trên wire (địa chỉ và offset trong khối) không đổi so với V3, và Flash record không đổi (`SPLC_CONFIG_FLASH_VER` = 3, bit cờ, kích thước từng phần). Khác V3: wifi-io thêm bảng `0x0A40`, chữ ký và báo WireProfile V4.
- Mặc định mọi tham số bằng cấu hình wifi-io đã chạy ổn: MB_READ 4 khối × 4 pin, MB_WRITE 4 × 4, Pulse 8, Pub/HTTP 16 slot × 8 tag, Sub 8 × 4 pin, TCP client 2 khối × 8 tag; `RSV` Sub 40, MB 0; topic 64, Url 87, Headers 95, template Pub/HTTP 512, template TCP 255 ký tự.
- [ĐỌC `splcopts.h` mesh_wf `non_os` `ae295f9`] wifi-io bật `SPLC_MQTT_ENABLE`, `SPLC_MQTT_SUB_ENABLE`, `SPLC_MQTT_TLS_CERT_ENABLE`, `SPLC_TCP_ENABLE`, `SPLC_MBM_ENABLE`, `SPLC_MBW_ENABLE`, `SPLC_WIFI_ENABLE`, `SPLC_PULSE_ENABLE`, `SPLC_REAL_ENABLE`, `SPLC_SYSTAG_ENABLE`; Zigbee không đặt (tắt).
- Nghiệm thu: test host ALL PASS (mục 15.1); build ARM wifi-io (mesh_wf `non_os`) do **chủ dự án** tự chạy, so FLASH/RAM và md5 `.bin` với bản trước [SUY LUẬN: hằng sinh ra bằng giá trị cũ thì mã máy không đổi]. Các board khác trong `splc` (Zigbee_IO, DTU_Zigbee) dùng cùng mặc định, build lại một lần để chắc địa chỉ không đổi.
- Cấu hình DTU-A, DTU-B, board lớn ở 13.6 chỉ minh họa khả năng của công thức, không phải tiêu chí nghiệm thu.

## 12. Ba thành phần

### 12.1 `config/splc_locate_block_mapping.h`: thứ tự các loại khối [ĐỀ XUẤT; ý tưởng và tên của chủ dự án]

Trả lời câu hỏi **có những loại khối nào, theo thứ tự nào**. Thuộc thư viện, người dùng không port và không sửa. Mỗi loại có `kind_id` cố định, không bao giờ đánh lại hay tái dùng, và thuộc một nhóm: `FIXED` (địa chỉ cố định, thuật toán không sinh), `CHAIN1` hoặc `CHAIN2` (thuật toán sinh). Phác thảo:

```c
#define SPLC_BLOCK_MAPPING_VERSION  1u     /* tăng khi thêm loại mới */
/*      id  tên             nhóm    */
X( 1, RULE,          FIXED)   /* 0x0100..0x073F */
X( 2, TIMER,         FIXED)   /* 0x0B00..0x0B3F */
X( 3, COUNTER,       FIXED)   /* 0x0B40..0x0B7F */
X( 4, MB_READ,       CHAIN1)
X( 5, MB_WRITE,      CHAIN1)
X( 6, PULSE,         CHAIN1)
X( 7, WIFI,          CHAIN1)
X( 8, MB_PORTS,      CHAIN1)
X( 9, PUB_HTTP,      CHAIN2)
X(10, SUB,           CHAIN2)
X(11, MQTT_CLUSTER,  CHAIN2)   /* Broker, Will, TLS, Commit */
X(12, HTTP_HEADERS,  CHAIN2)
X(13, TCP_CLIENT,    CHAIN2)
```

Quy tắc cứng:
- **Chỉ thêm cuối, không đổi chỗ, không xóa, không đánh lại số.** Thứ tự trong mỗi nhóm CHAIN chính là thứ tự xếp địa chỉ; đổi thứ tự là đảo địa chỉ của mọi board đã giao.
- Loại mới luôn nối vào cuối chuỗi của nó (DTU sau này nối cuối chuỗi 2). Mỗi lần thêm thì tăng `SPLC_BLOCK_MAPPING_VERSION`.
- Loại tắt bằng cờ `SPLC_*_ENABLE` **vẫn có mặt và vẫn giữ chỗ** (13.3).
- Danh sách trên là phác thảo; cách đặt id, có liệt kê thêm các vùng cố định khác (mô tả thiết bị, tag, `0x9000`...) hay không là việc chủ dự án chốt khi viết file.
- [ĐỌC] Rule `0x0100..0x073F`, Timer `0x0B00`, Counter `0x0B40` là vùng cố định; App đã đồng ý giữ cố định (mục 7).

### 12.2 `config/splc_config_block.h`: tham số và công thức [ĐỀ XUẤT]

Trả lời câu hỏi **mỗi loại to bao nhiêu**. Thuộc thư viện. Ba phần theo thứ tự: (1) tham số ghi đè được trong `splcopts.h`, mỗi giá trị bọc `#ifndef`; (2) công thức dẫn xuất và địa chỉ đầu từng mục; (3) `_Static_assert`. Giá trị không định nghĩa thì lấy **bảng mặc định** trong file, bằng cấu hình wifi-io hiện hành (11.3). Không cần file `.c`: mọi địa chỉ là hằng ở thời điểm biên dịch.

### 12.3 Board profile [ĐỀ XUẤT]

Mỗi sản phẩm có một **board profile**: tập các giá trị ghi đè (phần liên quan tới layout của `splcopts.h`), lưu trong repo của sản phẩm. Wifi-io: profile rỗng, nghĩa là toàn bộ mặc định. Test host biến profile thành **vector địa chỉ** (JSON) giao cho App (mục 14). Địa chỉ Modbus không phụ thuộc Flash, nên profile chỉ chứa tham số layout; Flash chỉ dùng để kiểm hợp lệ lúc build (13.5).

### 12.4 Cách ba thành phần ghép với nhau

`mapping` (thứ tự) + `config_block` (kích thước, mặc định) + `profile` (giá trị khác mặc định) cho ra mọi địa chỉ. Firmware và App chạy cùng thuật toán trên cùng ba đầu vào thì ra cùng địa chỉ.

## 13. Thuật toán và tham số

Đơn vị: thanh ghi 16 bit. Ký hiệu `ceil` làm tròn lên.

### 13.1 Tham số từng loại [ĐỀ XUẤT; mặc định = wifi-io]

| Loại | Tham số board được đổi (mặc định) | Hằng wire |
|---|---|---|
| MB_READ, MB_WRITE | `BLOCKS` (4), `MAX_PINS` (4), `RSV` (0) | `HDR` 16, `PIN_REGS` 12 |
| Pulse | `BLOCKS` (8) | `BLOCK_REGS` 16, `WINDOW` 256 |
| Wi-Fi, bảng cổng | không có | Wi-Fi `REGS` 57, `WINDOW` 256; cổng 4 × 16 |
| Pub / HTTP | `SLOTS` (16), `MAX_TAGS` (8), `TOPIC_CHARS` (64), `URL_CHARS` (87), `TMPL_CHARS` (512) | điều khiển trước danh sách tag: 7 thanh ghi (`+0..+6`) |
| Headers HTTP | `HEADERS_CHARS` (95); số slot = `SLOTS` | không có |
| Sub | `BLOCKS` (8), `MAX_PINS` (4), `RSV` (40), `SUB_TOPIC_CHARS` (32), `SUB_KEY_CHARS` (24) | điều khiển 8 thanh ghi, pin = 4 + key |
| Broker, Will, TLS, Commit | không có | cụm 0x100, độ lệch `+0x00`, `+0x60`, `+0x80`, `+0xE0` |
| TCP client | `BLOCKS` (2), `MAX_TAGS` (8), `TCP_TMPL_CHARS` (255) | phần đầu 72 thanh ghi cố định ngoài danh sách tag |

Ghi chú: `SUB_TOPIC_CHARS` và `SUB_KEY_CHARS` là đề xuất cho nhất quán với quyết định "độ dài chuỗi là tham số"; mặc định 32 và 24 ký tự tương ứng 16 và 12 thanh ghi [SUY LUẬN, giả định 2 ký tự mỗi thanh ghi, từ `SPLC_MQTT_SUB_TOPIC_REGS` 16 và `KEY_REGS` 12]. Url mặc định 87 là giá trị code hiện tại; con số 79 chỉ nằm trong layout 14/12 chưa cài (mục 10, 14).

### 13.2 Công thức dẫn xuất

- `STRIDE` (MB_READ, MB_WRITE, Sub) = `HDR + MAX_PINS × PIN_REGS + RSV`. Với Sub: `HDR` = `8 + ceil(SUB_TOPIC_CHARS / 2)`, `PIN_REGS` = `4 + ceil(SUB_KEY_CHARS / 2)`.
- **Danh sách tag của Pub/HTTP/TCP** (một "pin" ở đây là một thanh ghi chỉ số tag): `DEC_REGS` = `ceil(MAX_TAGS / 8)` (mỗi thanh ghi chứa 2 bit số chữ số thập phân cho 8 tag).
- **Pub:** các trường sau danh sách tag dịch theo `N` = `MAX_TAGS`: tag báo xong `+7+N`, tag báo lỗi `+8+N`, số chữ số thập phân từ `+9+N`, rồi dự trữ. `CTRL_PUB` = `max(32, 9 + N + DEC_REGS)` (mặc định 32; phần dự trữ 14 thanh ghi co lại khi `N` tăng).
- **HTTP:** cùng quy tắc, `CTRL_HTTP` = `max(20, 9 + N + DEC_REGS)` (mặc định 20), rồi Url.
- `HDR_REGS` = `max(CTRL_PUB + ceil(TOPIC_CHARS / 2), CTRL_HTTP + ceil((URL_CHARS + 1) / 2))`. Mặc định `max(32 + 32, 20 + 44)` = 64.
- `STRIDE` Pub/HTTP = `HDR_REGS + TMPL_REGS`, `TMPL_REGS` = `ceil(TMPL_CHARS / 2)`. Template bắt đầu ở `+HDR_REGS`. Mặc định 64 + 256 = 320.
- Headers: mỗi slot `ceil((HEADERS_CHARS + 1) / 2)` thanh ghi (mặc định 48).
- **TCP:** `BLOCK_REGS` = `72 + N + ceil((TCP_TMPL_CHARS + 1) / 2)` (mặc định 72 + 8 + 128 = 208). [ĐỌC `splc_tcp_wire.h`] 72 = 11 thanh ghi trước danh sách tag (`+0..+10`) + 61 sau nó (dự trữ 1, host 32, heartbeat 8, registration 16, dự trữ 4); với `N` = 8 ra đúng 80. Các chuỗi host, heartbeat, registration giữ cố định ở G1.
- `SPAN(loại)` = `max(BLOCKS × STRIDE, WINDOW)`; `WINDOW` = 0 nếu loại không có cửa sổ riêng.

### 13.3 Xếp địa chỉ

- `ALIGN(x)` = làm tròn lên bội của `0x100`.
- Chuỗi 1 bắt đầu `0x1000`, chuỗi 2 bắt đầu `0x2000`. Đầu mục đầu tiên = đầu chuỗi; đầu mục kế = `ALIGN(đầu mục trước + SPAN mục trước)`. Thứ tự mục trong chuỗi = thứ tự `kind_id` trong file mapping.
- Chuỗi 1: MB_READ, MB_WRITE, Pulse, Wi-Fi, bảng cổng. Chuỗi 2: Pub/HTTP, Sub, cụm Broker/Will/TLS/Commit (`SPAN` 0x100 cố định), Headers, TCP client.
- Địa chỉ khối `k` = đầu mục + `k × STRIDE`; địa chỉ trong cụm = đầu cụm + độ lệch cố định.
- **Khối tắt vẫn giữ chỗ** [ĐỌC: hiện tại đã như vậy, địa chỉ là hằng, cờ `SPLC_*_ENABLE` chỉ bỏ dòng khỏi bảng block trong `plc_modbus_cfg.c`]: `SPAN` tính từ `BLOCKS` của layout, không phụ thuộc cờ enable. Ngoại lệ phải giữ nguyên: MB_WRITE và bảng cổng RS-485 nằm trong `#if SPLC_MBM_ENABLE`, tắt MBM thì cả hai biến mất theo. Zigbee `0x1700` và các mốc `0x0000..0x0B7F`, `0x9000..0xA001` nằm ngoài chuỗi.

### 13.4 Chuỗi tag, quy tắc mở rộng

Đổi `MAX_TAGS` khỏi 8 là đổi **layout bên trong khối**, không chỉ đổi địa chỉ khối (offset các trường sau danh sách tag dịch). Vì vậy: ở G1 `MAX_TAGS` được khai báo và assert bằng 8; từ G2 cho đổi, khi module đã đọc offset từ file này và bảng `0x0A40` mang `MAX_TAGS` của từng loại. [ĐỌC `utils/mqtt_fmt/splc_mqtt_fmt.c`] bộ phân tích chỉ đọc **một chữ số** sau `val`/`tag` (`{val1}` đến `{val9}`, hoặc `{valK:N}`); `{val10}` bị từ chối. Hằng `SPLC_MQTT_FMT_MAX_TAGS` = 8 là kích thước mảng `tag[]`, `val[]` và có trong `_Static_assert` kích thước tối đa của `{vals}`. Vậy tối đa 9 tag mà không đổi cú pháp; trên 9 phải sửa bộ phân tích (nhiều chữ số) và cho `SPLC_MQTT_FMT_MAX_TAGS` lấy từ tham số. [CHƯA XÁC MINH] Chưa tìm hết các mảng tĩnh khác dùng `SPLC_MQTT_MAX_TAGS_PER_BLOCK`, `SPLC_HTTP_MAX_TAGS`, `SPLC_TCP_MAX_TAGS`.

### 13.5 Giới hạn kiểm bằng `_Static_assert`

1. Cuối chuỗi 1 ≤ `0x163F` (mốc DTU `0x1640`); cuối chuỗi 2 ≤ `0x8FFF`.
2. Mọi cửa sổ sinh ra không đè nhau (kiểm cặp liền kề, đủ vì chuỗi tăng dần) và không đè vùng cố định ở mục 2.
3. Mặc định: `STRIDE` Pub/HTTP = 320, Headers = 48, TCP = 208, MB = 64, Sub = 128.
4. **Flash** [SUY LUẬN từ mục 4, chưa kiểm bằng code mới]: tổng bản ghi Config ≤ `SPLC_FLASH_STORE_CONFIG_NUM` × 8.192 B (hiện còn 630 B khi bật TCP); `SLOTS × TMPL_CHARS` ≤ `SPLC_FLASH_STORE_PAYLOAD_NUM` × 8.192 B (hiện đầy ở 16 slot × 512 B). Flash mỗi khối: Pub/HTTP Config `HDR_REGS × 2` và Payload `TMPL_CHARS`; Sub `(HDR + MAX_PINS × PIN_REGS) × 2` (`RSV` không tốn Flash); TCP `BLOCK_REGS × 2`; Headers `SLOTS × (HEADERS_CHARS + 1)`.
5. Số khối ≤ số bit mặt nạ nháp của module (Pub/HTTP ≤ 30, Sub ≤ 8, Pulse ≤ 8 hiện có; MB_READ, MB_WRITE, Timer/Counter chưa có assert, mục 8).
6. Độ dài chuỗi hợp lệ theo công thức 13.2; ở G1: `MAX_TAGS` = 8.
7. In tổng RAM các mảng khối lúc build (mỗi khối giữ hai bản chạy và nháp); chưa chặn.

### 13.6 Kết quả đo mô hình tham chiếu [ĐO 16/12/2026, Python trên PC, `cb_model.py` chưa lưu vào repo]
**Mặc định (khớp bản đồ hiện hành, gồm TCP client):**

| Mục | Vùng sinh ra | Khớp code `f228c9e` |
|---|---|---|
| MB_READ | `0x1000..0x10FF` | khớp |
| MB_WRITE | `0x1100..0x11FF` | khớp |
| Pulse | `0x1200..0x12FF` | khớp (cửa sổ 256) |
| Wi-Fi | `0x1300..0x13FF` | khớp (cửa sổ 256) |
| Bảng cổng RS-485 | `0x1400..0x143F` | khớp |
| Pub/HTTP | `0x2000..0x33FF` | khớp |
| Sub | `0x3400..0x37FF` | khớp |
| Cụm Broker/Will/TLS/Commit | `0x3800..0x38FF` | khớp (Broker `0x3800`, Will `0x3860`, TLS `0x3880`, Commit `0x38E0`) |
| Headers HTTP | `0x3900..0x3BFF` | khớp |
| TCP client | `0x3C00..0x3D9F` | khớp |

Cuối chuỗi 1 = `0x143F`, cuối chuỗi 2 = `0x3D9F`, đều trong giới hạn. [ĐỌC] "khớp" so với bảng block và các `_Static_assert` literal trong `plc_modbus_cfg.c`, `splc_mqtt_wire.h`, `splc_tcp_wire.h`, `plc_mbm.h`, `plc_mbw.h`, `plc_pulse.h`, `plc_wifi.h`.

**Cấu hình mẫu khác:**

| Cấu hình | Kết quả |
|---|---|
| DTU-A: MB_READ 8, MB_WRITE 8 | MB_WRITE `0x1200`, Pulse `0x1400`, Wi-Fi `0x1500`, cổng `0x1600..0x163F` (vừa khít). Chuỗi 2 không đổi, TCP vẫn `0x3C00`. |
| DTU-B: Sub 16 | Sub `0x3400..0x3BFF`; cụm `0x3C00..0x3CFF` (Broker `0x3C00`); Headers `0x3D00..0x3FFF`; **TCP `0x4000..0x419F`**. |
| Board lớn: template 2.048 ký tự, còn lại mặc định | `STRIDE` Pub/HTTP = 1088 (`0x440`); Pub/HTTP `0x2000..0x63FF`, Sub `0x6400`, cụm Broker `0x6800`, Headers `0x6900`, TCP `0x6C00..0x6D9F` (≤ `0x8FFF`). Payload cần 16 × 2.048 B = 32 KB = 4 sector [SUY LUẬN từ mục 4]. |
| Pub/HTTP 16 tag mỗi khối, còn lại mặc định | `DEC_REGS` = 2, `CTRL_HTTP` = 27, `HDR_REGS` = 71 (HTTP chi phối vì Url dài 44 thanh ghi), `STRIDE` = 327. Pub/HTTP `0x2000..0x346F`, Sub bắt đầu `0x3500`. [ĐO mô hình] |
| MB_READ 16, MB_WRITE 8 | cuối chuỗi 1 = `0x183F` vượt `0x163F`: assert phải chặn lúc build. |

Hệ quả cho App [SUY LUẬN]: với DTU-B, TCP client không còn ở `0x3C00`, và `0x3C00` trở thành Broker. App không được ghi cứng `0x3C00` cho board đã đổi số khối; chỉ board giữ mặc định mới an toàn. Đây là lý do bảng mô tả `0x0A40` (mục 9) vẫn cần, nhưng không nằm trong bản đầu.


## 14. Đồng bộ với App

**Gói bàn giao cho mỗi board** [ĐỀ XUẤT]: (1) `splc_locate_block_mapping.h` và `splc_config_block.h`, kèm mô tả thuật toán ở 13 bằng lời để App cài đặt bằng ngôn ngữ của họ, không cần include header C; (2) board profile của board đó (12.3); (3) **vector địa chỉ** (JSON) do test host của firmware sinh ra từ profile: danh sách mỗi loại với đầu mục, số khối, stride, cuối chuỗi. App cài thuật toán và đối chiếu với vector là đồng bộ, không phải chia sẻ mã nguồn.

**Quy trình:** firmware gửi trước profile và vector cho App; App tính địa chỉ, nếu cấu hình không hợp lý (đè, vượt giới hạn, App chưa hỗ trợ) thì báo lại, firmware chỉnh và gửi bản mới. Tích hợp bên App là việc của App.

**Lưới an toàn khi kết nối (G1):** bảng mô tả `0x0A40` (mục 9) mang địa chỉ thật và các tham số layout (gồm `MAX_TAGS`, độ dài chuỗi từng loại); chữ ký layout CRC-32 tính trên `SPLC_BLOCK_MAPPING_VERSION` và các giá trị trong bảng. App so chữ ký board báo với chữ ký tự tính; lệch (mã lỗi 9) hoặc board lạ thì đọc bảng `0x0A40` thay vì tin phép tính. Chữ ký phải chứa `SPLC_BLOCK_MAPPING_VERSION`, nếu không hai bản sao file thứ tự lệch nhau mà không ai biết.

**Với wifi-io ở G1:** wifi-io là board V4 với giá trị bằng V3: địa chỉ và layout trong khối y hệt V3, Flash record giữ nguyên, profile rỗng, vector là 13 địa chỉ ở 13.6. Khác V3 ở chỗ có bảng `0x0A40`, chữ ký và WireProfile V4, nên App đi theo đường V4 (tính địa chỉ, so chữ ký). Số hiệu WireProfile V4 chốt cùng App.

**Việc cần báo App** [ĐỀ XUẤT]: giá trị mặc định `URL_CHARS` là 87 (code hiện tại), không phải 79 như layout 14/12. [CHƯA XÁC MINH] Chưa kiểm App đang giới hạn Url ở số nào.

## 15. Kiểm thử, thay đổi dự tính, rủi ro

### 15.1 Kiểm thử [ĐỀ XUẤT]

Test Python (theo quy tắc dự án: test viết bằng Python, và phải phá cố ý code để kiểm test bắt được):
1. **Mô hình tham chiếu** trong test tính địa chỉ độc lập với C.
2. **Thăm dò C:** `test/config_block_host.c` include `splc_config_block.h`, in địa chỉ đầu/cuối từng mục; test Python biên dịch bằng gcc trên host (không ARM), so với mô hình tham chiếu **và** với bảng literal V3 + TCP ở 13.6.
3. **Cấu hình mẫu:** biên dịch lại với `-D` ghi đè (DTU-A, DTU-B), so địa chỉ; cấu hình `MB_READ 16 / MB_WRITE 8` phải **không biên dịch được** (assert).
4. **Chống literal sót:** quét các header module, không còn hằng địa chỉ gán tay ngoài `splc_config_block.h`.
5. **Đột biến cố ý** (mỗi cái phải bị test bắt): `ALIGN` đổi `0x100` thành `0x80`; bỏ `WINDOW` của Pulse; Headers dùng 16 cố định thay `SLOTS`; bỏ TCP khỏi chuỗi 2; stride Sub 128 thành 120; đổi thứ tự MB_WRITE và Pulse; bỏ assert cuối chuỗi 1.
6. Test host sinh luôn **vector địa chỉ JSON** (14) cho profile mặc định và các profile mẫu.
7. Build ARM wifi-io (mesh_wf `non_os`) do **chủ dự án** tự chạy theo 11.3; các board còn lại trong `splc` build lại một lần.
8. Bảng `0x0A40` và chữ ký: test host đọc bảng, tính lại CRC-32 từ giá trị trong bảng, đối chiếu chữ ký; đổi một giá trị trong bảng thì chữ ký phải lệch.

### 15.2 Thay đổi dự tính theo file [ĐỀ XUẤT, số dòng đọc từ `f228c9e`]

| File | Thay đổi |
|---|---|
| `config/splc_locate_block_mapping.h` (mới) | Thứ tự các loại khối (12.1). |
| `config/splc_config_block.h` (mới) | Tham số, công thức, assert (12.2, 13). |
| `config/splc_opt.h`, `config/splcopts_template.h` | Thêm các tham số số khối nếu cho phép ghi đè (theo mẫu `#ifndef` hiện có). |
| `services/plc_mqtt/splc_mqtt_wire.h` | `SPLC_MODBUS_REG_MQTT_PUB_BASE` (`0x2000`), `_SUB_BASE` (`0x3400`), `_BROKER_BASE` (`0x3800`), `_WILL_BASE` (`0x3860`), `_TLS_BASE` (`0x3880`), `_COMMIT_BASE` (`0x38E0`) lấy từ file mới. |
| `services/plc_mqtt/plc_mqtt.h` | `PLC_MQTT_HEADERS_BASE` (`0x3900U`) lấy từ file mới. |
| `services/plc_tcp_client/splc_tcp_wire.h` | `SPLC_MODBUS_REG_TCP_BASE` (`0x3C00`) lấy từ file mới; các `_Static_assert` cuối file giữ để bắt lệch. |
| `services/plc_mbm/plc_mbm.h`, `services/plc_mbw/plc_mbw.h` | `PLC_MBM_BASE` (`0x1000U`), `PLC_MBM_PORT_BASE` (`0x1400U`), `PLC_MBW_BASE` (`0x1100U`) lấy từ file mới. |
| `services/plc_pulse/plc_pulse.h`, `services/plc_wifi/plc_wifi.h` | `PLC_PULSE_BASE` (`0x1200U`), `PLC_WIFI_BASE` (`0x1300U`) lấy từ file mới. |
| `services/plc_modbus_cfg/plc_modbus_cfg.c` | Bảng block (khoảng dòng 1516 đến 1578): đổi các cặp `{đầu, cuối}` literal của khối cấu hình sang macro. Các dòng cố định (`0x0000..0x0A24`, `0x0B00`, `0x9000..0xA001`) giữ nguyên. `_Static_assert` literal (khoảng dòng 1585 đến 1604) chuyển thành kiểm tra so sánh với macro, hoặc giữ làm lưới an toàn V3. |
| `services/plc_zigbee/plc_zigbee.h` | **Không đổi** (`0x1700` cố định, ngoài chuỗi). |
| `docs/firmware/SPLC_LAYOUT_TCP_CLIENT.md` §3 | Câu "Layout động V4: chưa làm" trỏ sang tài liệu này. |
| `docs/architecture.md`, `docs/handoff.md` | Một đoạn về `splc_config_block.h` và quyết định 16/12/2026. |
| `test/config_block_host.c`, `test/test_config_block_host.py` (mới) | Mục 15.1. |

**Không đổi trong bản đầu:** `plc_tcp_client.c`, `plc_http`, `plc_mqtt_sub`, `splc_flash_define.h` (kích thước Flash), `plc_config_flash.c`, code host của mesh_wf và App.

### 15.3 Việc cần sửa và rủi ro

1. **Lệch Url HTTP:** layout 14/12 ghi 79 ký tự, code 87 (`SPLC_HTTP_URL_MAX_CHARS`) [ĐỌC]. Không ảnh hưởng stride 320 nên không chặn v4, nhưng phải chốt với App trước khi ghi vào spec V4. Giá trị mặc định của `URL_CHARS` là 87 (code) khi board không định nghĩa, cần báo App (14); với 87 hay 79 thì `HDR_REGS` đều là 64 vì topic quyết định.
2. **Test khóa số hiện có đang hỏng** [ĐỌC ghi chú bàn giao 16/12/2026]: `test_mqtt_v3_host.py` FAIL 5 ca, `test_mqtt_map_host.py` FileNotFoundError. Chúng không dùng được làm lưới an toàn khi đổi hằng địa chỉ; hoặc sửa trước, hoặc dựa vào test mới ở 15.1. `SPLC_MQTT_COMMIT_REGS` phải giữ 6 vì `test_mqtt_map_host` khóa số này [ĐỌC `SPLC_LAYOUT_TCP_CLIENT.md` §8]; thuật toán dùng kích thước cụm 0x100, không dùng số thanh ghi Commit.
3. **Đổi hằng cũ sang macro mà quên một chỗ** làm địa chỉ lệch âm thầm: bước quét "không còn literal" (15.1) và `_Static_assert` cuối `splc_tcp_wire.h`, `plc_modbus_cfg.c` là lưới chặn.
4. **Số khối khác mặc định chưa chạy thật** (11.2): mảng tĩnh, mặt nạ nháp, Payload còn gắn số 16/8/2. Không bật cấu hình khác mặc định trên board khi chưa làm phần đó.
5. **Mốc `0x1640` và Zigbee `0x1700`:** với MB_READ 16 / MB_WRITE 8, chuỗi 1 chạm `0x1700` của Zigbee; assert cuối chuỗi 1 ≤ `0x163F` phải có từ đầu.
6. **App ghi cứng địa chỉ:** bản đầu không đổi địa chỉ nào của board mặc định, nên `paa_bot` không phải sửa. Chỉ board đã đổi số khối (DTU-A, DTU-B) mới khác, và những board đó chưa có.
7. **Ngoài phạm vi nhưng còn treo** (ghi lại để không bị quên, không sửa trong v4): comment cũ `plc_mqtt.c:179` ("513 = 512 chars + NUL", mặc định thực tế 256); T2 đến T11 của TCP client chưa chạy; tag Conn vẫn giữ 1 khi tắt khối TCP đang nối; bản OS chưa có bản sửa reset; ngân sách kết nối chưa đo với client Modbus nối vào.
8. **Khối tắt bằng cờ `SPLC_*_ENABLE` vẫn phải chiếm chỗ trong chuỗi** [ĐỌC 16/12/2026: hiện tại đã như vậy. Địa chỉ là hằng literal, cờ `SPLC_*_ENABLE` chỉ bỏ dòng tương ứng khỏi bảng block (`plc_modbus_cfg.c`), nên khối tắt để lại vùng trống và không làm khối khác dời. Thuật toán mới phải giữ hành vi này]. Nếu khối tắt có `SPAN` = 0 thì mọi mục phía sau dời lên và địa chỉ của các board tắt khối (ví dụ Zigbee-IO không có Pulse hay MQTT) khác V3. Quy tắc: cờ enable chỉ quyết định có dòng trong bảng block và có code hay không; `BLOCKS` của layout không phụ thuộc cờ. Bảng mô tả `0x0A40` (mục 9.2) vẫn ghi `base` và `count` bằng 0 cho khối tắt.
9. **Hai bản sao thuật toán (firmware C, App ngôn ngữ khác) có thể lệch nhau.** Chặn bằng vector địa chỉ (14) và chữ ký có `SPLC_BLOCK_MAPPING_VERSION` (G2).
10. **Thứ tự trong file mapping là hợp đồng với mọi board đã giao:** sửa nhầm thứ tự phá địa chỉ hàng loạt. Test host so file mapping với một bản chụp thứ tự đã khóa; thêm loại mới thì cập nhật bản chụp có chủ ý.
11. **`HTTP` chi phối `HDR_REGS` khi tăng số tag** (Url dài 44 thanh ghi), nên stride Pub/HTTP đổi sớm hơn người dùng tưởng (13.6, ví dụ 16 tag). Stride lẻ (327) không sao vì chỉ đầu mục được căn `0x100`.

## 16. Thứ tự thực hiện và điểm còn mở

Từng bước, chủ dự án duyệt từng bước; tôi không commit hay push thay:
1. Duyệt tài liệu này.
2. Lưu mô hình tham chiếu và test Python (15.1, mục 1, 3, 5), kèm bản chụp thứ tự mapping. Chưa có C.
3. Viết `splc_locate_block_mapping.h`, `splc_config_block.h` và `test/config_block_host.c`; test host ALL PASS cùng bộ đột biến; sinh vector JSON cho wifi-io.
4. Đổi từng nhóm hằng trong module sang macro (chuỗi 1 trước, rồi chuỗi 2), mỗi nhóm một lần build ARM do chủ dự án chạy, so FLASH/RAM/md5.
5. Đổi bảng block và `_Static_assert` trong `plc_modbus_cfg.c`; thêm bảng mô tả `0x0A40`, chữ ký layout, mã lỗi 9 và WireProfile V4 cho wifi-io (giá trị bằng V3), thống nhất số hiệu WireProfile với App.
6. Quét "không còn literal", đồng bộ `architecture.md`, `handoff.md`, `SPLC_LAYOUT_TCP_CLIENT.md`, gửi gói bàn giao (14) cho App.
7. G2 khi có board đầu tiên đổi layout trong khối: offset theo số tag và độ dài chuỗi, bộ phân tích template nhiều chữ số, mảng tĩnh, mặt nạ nháp, Flash theo tham số.

**Điểm còn mở:**
- [CHỐT 16/12/2026] Wifi-io là board V4 với giá trị bằng V3, nên bảng `0x0A40` và chữ ký layout thuộc G1 (11.2). Còn mở: số hiệu WireProfile V4 chốt với App.
- Cách đặt `kind_id` và có liệt kê thêm vùng cố định khác vào file mapping hay không (12.1).
- Số tag trên 9: sửa bộ phân tích template và `SPLC_MQTT_FMT_MAX_TAGS` (13.4), thuộc G2.
- `SUB_TOPIC_CHARS`, `SUB_KEY_CHARS` có đưa vào tham số ở G1 hay không (13.1).
- Giá trị `RSV` của board khác wifi-io: thống nhất với App sau.
- Việc ngoài phạm vi nhưng còn treo: T2 đến T11 của TCP client, tag Conn vẫn giữ 1 khi tắt khối đang nối, bản OS chưa có bản sửa reset, `test_mqtt_v3_host.py` FAIL 5 ca, `test_mqtt_map_host.py` FileNotFoundError.