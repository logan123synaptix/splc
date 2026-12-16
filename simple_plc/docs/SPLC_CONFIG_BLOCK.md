# SimplePLC — Cơ chế khối cấu hình (splc_config_block)

Trạng thái: **bản nháp [ĐỀ XUẤT], cập nhật 16/12/2026 cho nhánh `v4` (tách từ `main`, local của chủ dự án). Chưa có code `splc_config_block.h`.** Mục 2 đến 4 đọc lại từ code splc `main` `f228c9e` (đã có khối TCP client, cửa sổ Headers HTTP, Commit 7 thanh ghi, `SPLC_CONFIG_FLASH_VER` = 3). Mục 5 đến 10 giữ từ bản 14/12/2026, đã chỉnh cho TCP client. **Mục 11 đến 15 là phương án thiết kế bản đầu của v4** [mục tiêu do chủ dự án chốt 16/12/2026: một bản thuật toán dùng trong nhánh v4, sinh đúng địa chỉ đang chạy, kể cả TCP client; công thức được phép chỉnh lại sau]. App đã đồng thuận hướng V4 chạy song song V3 (mục 7); bố cục bảng mô tả (mục 9) là đề xuất của firmware, App chưa xác nhận.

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
| 2 | Pub/HTTP, Sub, cụm Broker/Will/TLS/Commit, cửa sổ Headers HTTP, TCP client [ĐO 16/12/2026 bằng script, mục 12.4] | `0x2000`; mục sau = `ALIGN(đầu + SLOTS × STRIDE)` của mục trước |

Mốc cố định, không sinh: `0x1640..0x16BF` giữ chỗ DTU [CHỐT], Zigbee `0x1700`, và các vùng cố định ở mục 2. `_Static_assert`: cuối chuỗi 1 ≤ `0x1640`, cuối chuỗi 2 ≤ `0x8FFF`, không chạm mốc cố định.

**Kiểm bằng script tạm trên PC [ĐO]** (Python, chưa phải test C của firmware): với mặc định, chuỗi sinh ra đúng bản đồ hiện hành cho cả 13 địa chỉ đầu mục (`0x1000`, `0x1100`, `0x1200`, `0x1300`, `0x1400`, `0x2000`, `0x3400`, `0x3800`, `0x3860`, `0x3880`, `0x38E0`, và từ 16/12/2026 thêm Headers `0x3900`, TCP `0x3C00`; số liệu chi tiết ở mục 12.4). Ví dụ cấu hình khác:

| Cấu hình | Kết quả |
|---|---|
| DTU-A: MB_READ 8, MB_WRITE 8 | MB_WRITE `0x1200`, Pulse `0x1400`, Wi-Fi `0x1500`, bảng cổng `0x1600..0x163F`; vừa khít trước `0x1640`. Chuỗi 2 không đổi. |
| DTU-B: Sub 16 | Sub `0x3400..0x3BFF`; Broker `0x3C00`, Will `0x3C60`, TLS `0x3C80`, Commit `0x3CE0`, Headers `0x3D00..0x3FFF`, **TCP `0x4000..0x419F`** (không còn ở `0x3C00`) [ĐO 16/12/2026]. |
| MB_READ 16, MB_WRITE 8 | Bảng cổng sang `0x1800`, vượt `0x1640`: **assert lúc build chặn**. |

Hệ quả: với DTU-A và DTU-B, địa chỉ Pulse, Wi-Fi, bảng cổng hoặc Broker, Will, TLS, Commit, Headers, TCP client **khác V3** (DTU-A giữ nguyên chuỗi 2 nên Headers và TCP không đổi). Vì vậy cần bảng mô tả chỉ đọc và V4 (mục 5.2): App không được ghi cứng các địa chỉ này cho board đã đổi số khối. Với board giữ mặc định (wifi-io) mọi địa chỉ giữ nguyên V3.

### 5.7 Phiên bản layout

Bản ghi Config đã có `ver`, cờ phần và `body_len` để từ chối cấu hình không khớp (mục 4). Đề xuất thêm một "chữ ký layout" 32 bit sinh từ bảng mô tả, lưu trong header Config, để cấu hình ghi với layout khác bị từ chối rõ ràng thay vì đọc sai. Cần bàn: có đổi `ver` hay dùng 4 byte dự trữ trong header.

## 6. Lớp board người dùng [ĐỀ XUẤT]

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

## 9. Bảng mô tả khối [ĐỀ XUẤT]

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
## 11. Phạm vi bản đầu của nhánh v4 [ĐỀ XUẤT; mục tiêu CHỐT bởi chủ dự án 16/12/2026]

**Mục tiêu [CHỐT]:** một phiên bản thuật toán dùng trong nhánh `v4`, với cấu hình mặc định sinh ra **đúng các địa chỉ đang chạy**, gồm cả TCP client (13 địa chỉ đầu mục, mục 12.4). Công thức và tham số được phép chỉnh lại khi có nhu cầu; điều không đổi là bản đầu khớp wire hiện hành để test host dùng làm chuẩn.

**Ràng buộc bất biến của bản đầu** [ĐỀ XUẤT]:
- Không đổi byte nào trên wire (WireProfile 3 và 2 giữ nguyên); không đổi Flash record (`SPLC_CONFIG_FLASH_VER` = 3, các bit cờ, kích thước từng phần).
- Mặc định sinh ra giá trị đúng bằng các hằng đang nằm tay trong module (mục 13). Build ARM mặc định phải cho cùng kích thước và, nếu được, cùng md5 `.bin` trước khi đổi [SUY LUẬN: hằng sinh ra bằng giá trị cũ thì mã máy không đổi; chủ dự án tự build và báo].

**Có trong bản đầu:**
- File `config/splc_config_block.h`: khai báo từng loại khối, công thức dẫn xuất, `_Static_assert` chống đè nhau.
- Hai chuỗi địa chỉ nối tiếp (mục 12.3), gồm Headers HTTP và TCP client.
- Mô hình tham chiếu Python và test host (mục 12.5).
- Đổi các hằng địa chỉ trong module sang macro lấy từ file trên (mục 13).

**Không có trong bản đầu (để sau, cần App hoặc cần nhu cầu thật):**
- Bảng mô tả `0x0A40`, chữ ký layout, mã lỗi 9, WireProfile V4 (mục 5.7, 9).
- Lớp board người dùng `SPLC_BOARD_USER`, `MAX_TAGS` sinh từ layout (mục 6).
- Chạy thật với số khối khác mặc định: mảng tĩnh, mặt nạ nháp, Flash của từng module chưa đổi theo. Bản đầu chỉ chứng minh **địa chỉ** sinh đúng cho cấu hình mẫu (mục 12.4).
- Nâng mặt nạ nháp lên 64 bit, thêm `_Static_assert` cho MB_READ, MB_WRITE, Timer/Counter (mục 8): làm khi một board thật sự đổi số khối.
- Tham số Payload/template động (xem 12.2).

## 12. Phương án thiết kế bản đầu

### 12.1 Một file nguồn: `config/splc_config_block.h`

Ba phần theo thứ tự:
1. **Tham số cho phép ghi đè** trong `splcopts.h`, mỗi giá trị bọc `#ifndef` (cùng kiểu `splc_opt.h`): số khối của MB_READ, MB_WRITE, Pulse, Pub/HTTP, Sub, TCP client; số pin tối đa (`MAX_PINS`) của MB_READ, MB_WRITE, Sub; `RSV` của Sub và MB.
2. **Hằng wire** (cố định theo spec, không cho board ghi đè): `HDR`, `PIN_REGS`, `RSV`, độ dài từng trường chuỗi, kích thước cụm Broker/Will/TLS/Commit (0x100). Lấy từ header wire sẵn có (`splc_mqtt_wire.h`, `splc_tcp_wire.h`, `splc_http_wire.h`), không khai lại.
3. **Dẫn xuất và assert:** `STRIDE`, `SPAN`, địa chỉ đầu từng mục, địa chỉ cuối từng chuỗi, `_Static_assert`.

### 12.2 Cái gì là tham số, cái gì là hằng [ĐỀ XUẤT, chờ chủ dự án chốt]

| Loại | Tham số board được đổi | Hằng wire (không đổi) |
|---|---|---|
| MB_READ, MB_WRITE | `BLOCKS` (4), `MAX_PINS` (4), `RSV` (0) | `HDR` 16, `PIN_REGS` 12 |
| Pulse | `BLOCKS` (8) | `BLOCK_REGS` 16, `WINDOW` 256 |
| Wi-Fi, bảng cổng | không có | Wi-Fi `REGS` 57, `WINDOW` 256; cổng `PORTS_WIRE` 4 × 16 |
| Pub / HTTP | `SLOTS` (16) | `HDR` 64, `TMPL` 256 thanh ghi, stride 320 |
| Headers HTTP | đi theo `SLOTS` của Pub/HTTP | `SLOT_REGS` 48 |
| Sub | `BLOCKS` (8), `MAX_PINS` (4), `RSV` (40) | `HDR` 24, `PIN_REGS` 16 |
| Broker/Will/TLS/Commit | không có | cụm 0x100, độ lệch `+0x00`, `+0x60`, `+0x80`, `+0xE0` |
| TCP client | `BLOCKS` (2) | `BLOCK_REGS` 208 |

**Số khối và số pin do dev board khai, giới hạn chỉ là "vừa" Flash và các assert ở 12.3** [CHỐT, chủ dự án 16/12/2026]. `STRIDE` tính thẳng `HDR + MAX_PINS × PIN_REGS + RSV`, không làm tròn.

**`RSV`** (số thanh ghi dự trữ cuối khối, ghi 0) là tham số có mặc định, không tốn Flash (Flash mỗi khối chỉ tính `HDR + MAX_PINS × PIN_REGS`), chỉ tốn địa chỉ Modbus [ĐỌC mục 3]. [CHỐT, chủ dự án 16/12/2026] Board wifi-io đã biết rõ giới hạn nên đặt **Sub 40, MB 0** để sinh đúng địa chỉ hiện hành. Board khác: giá trị `RSV` thống nhất với App sau, chưa tính trong bản đầu.

Hai điểm đã **đổi so với bản trao đổi trong chat cùng ngày**, vì đọc code cho thấy:
- Url, Headers, template **không** là tham số theo ký tự. Phần đầu slot Pub/HTTP là 64 thanh ghi cố định theo wire; trong slot HTTP, `+0..+19` là điều khiển và `+20..+63` là Url (44 thanh ghi, 87 ký tự + NUL) [ĐỌC `splc_http_wire.h`]. Ghi chú: `SPLC_LAYOUT_HTTP.md` (layout 14/12) ghi Url 79 ký tự tại `+24..+63`, code vẫn là 87 (đã có trong `SPLC_LAYOUT_TCP_CLIENT.md` §7). Việc chia ba phần trong 64 thanh ghi **không ảnh hưởng stride**, nên không thuộc thuật toán địa chỉ.
- `TMPL` (template Pub/HTTP) là 256 thanh ghi cố định. Bản đầu **khai báo** nó nhưng `_Static_assert` bắt bằng 256, vì Payload (8.192 B, một sector, không dư) và mặt nạ nháp chưa được dẫn xuất theo (mục 4, 11). Cho phép đổi khi làm phần Flash.

### 12.3 Thuật toán

Đơn vị: thanh ghi 16 bit.

- `ALIGN(x)` = làm tròn lên bội của `0x100`.
- `SPAN(loại)` = `max(BLOCKS × STRIDE, WINDOW)`; `WINDOW` = 0 nếu loại đó không có cửa sổ riêng (Pulse và Wi-Fi có 256).
- `STRIDE` = `HDR + MAX_PINS × PIN_REGS + RSV`; Pub/HTTP: `HDR + TMPL`; Headers: 48; TCP: 208.
- Chuỗi 1 từ `0x1000`; chuỗi 2 từ `0x2000`. Đầu mục đầu tiên = đầu chuỗi; đầu mục kế = `ALIGN(đầu mục trước + SPAN mục trước)`.
- Thứ tự chuỗi 1: MB_READ, MB_WRITE, Pulse, Wi-Fi, bảng cổng RS-485. Thứ tự chuỗi 2: Pub/HTTP, Sub, cụm Broker/Will/TLS/Commit (SPAN = 0x100 cố định), Headers HTTP, TCP client.
- Địa chỉ khối `k` = đầu mục + `k × STRIDE`; địa chỉ trong cụm = đầu cụm + độ lệch cố định.

`_Static_assert`:
1. Cuối chuỗi 1 ≤ `0x163F` (mốc DTU `0x1640`); cuối chuỗi 2 ≤ `0x8FFF`.
2. Cửa sổ sinh ra không đè nhau và không đè vùng cố định ở mục 2 (kiểm từng cặp liền kề, đã đủ vì chuỗi tăng dần).
3. Giá trị mặc định: `TMPL` = 256 (12.2); `STRIDE` Pub/HTTP = 320.
4. Giới hạn Flash [SUY LUẬN từ mục 4, chưa kiểm bằng code mới]: tổng bản ghi Config ≤ `SPLC_FLASH_STORE_CONFIG_NUM` × 8.192 B (hiện còn 630 B khi bật TCP); `SLOTS × 512 B` ≤ `SPLC_FLASH_STORE_PAYLOAD_NUM` × 8.192 B (hiện đầy ở 16 slot). In tổng RAM của các mảng khối lúc build, chưa chặn.
5. Số khối ≤ số bit mặt nạ nháp của module tương ứng (chỉ ghi lại số hiện có: Pub/HTTP ≤ 30, Sub ≤ 8, Pulse ≤ 8; MB_READ/MB_WRITE/Timer/Counter chưa có assert, mục 8).

### 12.4 Kết quả đo mô hình tham chiếu [ĐO 16/12/2026, Python trên PC, `cb_model.py` chưa lưu vào repo]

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
| MB_READ 16, MB_WRITE 8 | cuối chuỗi 1 = `0x183F` vượt `0x163F`: assert phải chặn lúc build. |

Hệ quả cho App [SUY LUẬN]: với DTU-B, TCP client không còn ở `0x3C00`, và `0x3C00` trở thành Broker. App không được ghi cứng `0x3C00` cho board đã đổi số khối; chỉ board giữ mặc định mới an toàn. Đây là lý do bảng mô tả `0x0A40` (mục 9) vẫn cần, nhưng không nằm trong bản đầu.

### 12.5 Cách kiểm [ĐỀ XUẤT]

Test Python (theo quy tắc dự án: test viết bằng Python, và phải phá cố ý code để kiểm test bắt được):
1. **Mô hình tham chiếu** trong test tính địa chỉ độc lập với C.
2. **Thăm dò C:** `test/config_block_host.c` include `splc_config_block.h`, in địa chỉ đầu/cuối từng mục; test Python biên dịch bằng gcc trên host (không ARM), so với mô hình tham chiếu **và** với bảng literal V3 + TCP ở mục 12.4.
3. **Cấu hình mẫu:** biên dịch lại với `-D` ghi đè (DTU-A, DTU-B), so địa chỉ; cấu hình `MB_READ 16 / MB_WRITE 8` phải **không biên dịch được** (assert).
4. **Chống literal sót:** quét các header module, không còn hằng địa chỉ gán tay ngoài `splc_config_block.h`.
5. **Đột biến cố ý** (mỗi cái phải bị test bắt): `ALIGN` đổi `0x100` thành `0x80`; bỏ `WINDOW` của Pulse; Headers dùng 16 cố định thay `SLOTS`; bỏ TCP khỏi chuỗi 2; stride Sub 128 thành 120; đổi thứ tự MB_WRITE và Pulse; bỏ assert cuối chuỗi 1.
6. Build ARM mặc định do **chủ dự án** tự chạy: so FLASH/RAM, và md5 `.bin` nếu có bản trước.

## 13. Thay đổi dự tính theo file [ĐỀ XUẤT, số dòng đọc từ `f228c9e`]

| File | Thay đổi |
|---|---|
| `config/splc_config_block.h` (mới) | Toàn bộ mục 12.1 đến 12.3. |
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
| `test/config_block_host.c`, `test/test_config_block_host.py` (mới) | Mục 12.5. |

**Không đổi trong bản đầu:** `plc_tcp_client.c`, `plc_http`, `plc_mqtt_sub`, `splc_flash_define.h` (kích thước Flash), `plc_config_flash.c`, code host của mesh_wf và App.

## 14. Việc cần sửa và rủi ro

1. **Lệch Url HTTP:** layout 14/12 ghi 79 ký tự, code 87 (`SPLC_HTTP_URL_MAX_CHARS`) [ĐỌC]. Không ảnh hưởng stride 320 nên không chặn v4, nhưng phải chốt với App trước khi ghi vào spec V4. Việc riêng, không nằm trong thuật toán địa chỉ.
2. **Test khóa số hiện có đang hỏng** [ĐỌC ghi chú bàn giao 16/12/2026]: `test_mqtt_v3_host.py` FAIL 5 ca, `test_mqtt_map_host.py` FileNotFoundError. Chúng không dùng được làm lưới an toàn khi đổi hằng địa chỉ; hoặc sửa trước, hoặc dựa vào test mới ở 12.5. `SPLC_MQTT_COMMIT_REGS` phải giữ 6 vì `test_mqtt_map_host` khóa số này [ĐỌC `SPLC_LAYOUT_TCP_CLIENT.md` §8]; thuật toán dùng kích thước cụm 0x100, không dùng số thanh ghi Commit.
3. **Đổi hằng cũ sang macro mà quên một chỗ** làm địa chỉ lệch âm thầm: bước quét "không còn literal" (12.5) và `_Static_assert` cuối `splc_tcp_wire.h`, `plc_modbus_cfg.c` là lưới chặn.
4. **Số khối khác mặc định chưa chạy thật** (mục 11): mảng tĩnh, mặt nạ nháp, Payload còn gắn số 16/8/2. Không bật cấu hình khác mặc định trên board khi chưa làm phần đó.
5. **Mốc `0x1640` và Zigbee `0x1700`:** với MB_READ 16 / MB_WRITE 8, chuỗi 1 chạm `0x1700` của Zigbee; assert cuối chuỗi 1 ≤ `0x163F` phải có từ đầu.
6. **App ghi cứng địa chỉ:** bản đầu không đổi địa chỉ nào của board mặc định, nên `paa_bot` không phải sửa. Chỉ board đã đổi số khối (DTU-A, DTU-B) mới khác, và những board đó chưa có.
7. **Ngoài phạm vi nhưng còn treo** (ghi lại để không bị quên, không sửa trong v4): comment cũ `plc_mqtt.c:179` ("513 = 512 chars + NUL", mặc định thực tế 256); T2 đến T11 của TCP client chưa chạy; tag Conn vẫn giữ 1 khi tắt khối TCP đang nối; bản OS chưa có bản sửa reset; ngân sách kết nối chưa đo với client Modbus nối vào.

## 15. Thứ tự thực hiện và điểm cần chốt

Từng bước, chủ dự án duyệt từng bước; tôi không commit/push thay:
1. Duyệt tài liệu này.
2. Lưu mô hình tham chiếu và test Python (12.5, mục 1, 3, 5). Chưa có C.
3. Viết `splc_config_block.h` và `config_block_host.c`; test host ALL PASS cùng bộ đột biến.
4. Đổi từng nhóm hằng trong module sang macro (chuỗi 1 trước, rồi chuỗi 2), mỗi nhóm một lần build ARM do chủ dự án chạy, so FLASH/RAM/md5.
5. Đổi bảng block và `_Static_assert` trong `plc_modbus_cfg.c`.
6. Quét "không còn literal", đồng bộ `architecture.md`, `handoff.md`, `SPLC_LAYOUT_TCP_CLIENT.md`.

**Cần chốt trước bước 2** [ĐỀ XUẤT, chưa chốt]:
- (a) Url, Headers, template là hằng wire, không phải tham số board (12.2).
- (b) `TMPL` chỉ khai báo, assert bằng 256 trong bản đầu (12.2).
- (c) Tham số số khối và số pin khai báo trong bản đầu nhưng chỉ kiểm địa chỉ, chưa chạy thật khác mặc định (mục 11).
- (e) [CHỐT 16/12/2026] `RSV` là tham số có mặc định: wifi-io Sub 40, MB 0; board khác thống nhất với App sau (12.2).
- (d) Tên và chỗ đặt `config/splc_config_block.h`; test đặt ở `test/` gốc repo.