# SimplePLC — Cơ chế khối cấu hình (splc_config_block)

Trạng thái: **bản nháp [ĐỀ XUẤT] để bàn với team App, 14/12/2026. Chưa có code.** Mục 2, 3, 4 là số liệu đọc từ code firmware (splc `main` `cedbf24`). Mục 5, 6, 7 là đề xuất, chưa chốt. Không mục nào ở đây đã được App xác nhận.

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
| Commit | `0x38E0..0x38E5` | 1 | 6 | magic, Status, mã lỗi, ActivePub, ActiveSub, ActiveHttp | `SPLC_MQTT_ENABLE` |

Số pin tối đa [ĐỌC]: MB_READ 4, MB_WRITE 4, Sub 4. Pulse không có pin (`PLC_PULSE_MAX_PIN` = 7 là chỉ số chân DO đích). Một khối Pub có tối đa 8 tag (`SPLC_MQTT_MAX_TAGS_PER_BLOCK`); một slot HTTP có 8 field × 12 thanh ghi nằm trong vùng chuỗi.

Kiểm công thức `stride = đầu + max_pins × pin_regs + dự_trữ` với số đã đọc: MB_READ 16 + 4×12 = 64; MB_WRITE 16 + 4×12 = 64; Sub 24 + 4×16 + 40 = 128. Cả ba khớp. Pub/HTTP không áp công thức này (stride 320 cố định, pin/field nằm trong vùng chuỗi).

Vùng cố định, không thuộc khối lặp [ĐỌC bảng block của `plc_modbus_cfg.c`]:

- `0x0000..0x0009` mô tả thiết bị; `0x0010` thông tin bảng rule; `0x0020..0x0029` thông tin tài nguyên.
- `0x0080..0x00BF` bảng kiểu tag (cờ `SPLC_REAL_ENABLE`).
- `0x0800..0x0809` sức khỏe; `0x0810..0x0813` RTC; `0x0820..0x0827` System Tags (cờ `SPLC_SYSTAG_ENABLE`).
- `0x0900..0x09FF` giá trị tag: 128 tag, cố định trên wire.
- `0x0A01..0x0A02` kết quả lệnh; `0x0A08..0x0A09` capability; `0x0A0A` số cổng RS-485 (khi có MBM); `0x0A20..0x0A24` chẩn đoán.
- `0x9000..0x9005` trạng thái cấu hình; `0x9010..0x964F` bảng rule staging (1.600 thanh ghi); `0xA001` phiên bản rule.

Địa chỉ firmware hiện chưa phục vụ [ĐỌC bảng block]: `0x1440..0x16FF`, `0x1740..0x1FFF`, `0x38C7..0x38DF`, `0x38E6..0x8FFF`. Riêng `0x1640..0x167F` và `0x1680..0x16BF` có ghi trong header wire DTU của firmware (`99_splc_dtu_wire.h`) nhưng chưa có code phục vụ. TCP client đã quyết định để sau, giữ chỗ `0x1640..0x16BF` [CHỐT].

Bản đồ Modbus Slave phục vụ SCADA (`plc_mbs`, cờ `SPLC_MODBUS_SLAVE_ENABLE`, mặc định 0) là bản đồ cố định riêng của cổng RS-485 ở vai Slave, không nằm trong bảng block cấu hình ở trên. Cơ chế này không đụng tới nó [ĐỌC].

## 3. Chi phí Flash và RAM mỗi khối

Flash [ĐỌC macro]. RAM [SUY LUẬN từ khai báo mảng tĩnh, chưa đo bằng map file]; mỗi khối cấu hình giữ hai bản: RUNNING và nháp (draft).

| Khối | Flash mỗi khối | RAM mỗi khối | Mặt nạ nháp |
|---|---|---|---|
| Pub / HTTP (slot) | 128 B ở Config + 512 B ở Payload | 1.280 B (640 chạy + 640 nháp) | `uint32_t`, có `_Static_assert` (số slot + 1 < 32) |
| Sub | 176 B ở Config | 916 B (176 chạy + 256 nháp + 484 hàng đợi, `SPLC_MQTT_SUB_FIFO_DEPTH` = 1) | `uint8_t`, có assert ≤ 8 |
| MB_READ | 128 B ở Config | 256 B (128 + 128) | `uint8_t`, chưa thấy assert số khối ≤ 8 |
| MB_WRITE | 128 B ở Config | 256 B (128 + 128) | `uint8_t`, chưa thấy assert |
| Pulse | 32 B ở Rule | 64 B (32 + 32) | `uint8_t`, có assert ≤ 8 |
| Timer + Counter | 128 B tổng ở Rule | chưa đo | `uint16_t` (8 + 8 bit), chưa thấy assert |

Tổng các mảng tĩnh đã đọc của wifi-io (MQTT 20.944 B gồm broker và Will, MB_READ 1.088 B gồm bảng cổng 1 cổng, MB_WRITE 1.024 B, Pulse 512 B, Sub 7.328 B) là khoảng **30.896 B** [SUY LUẬN]. Con số này chưa gồm trạng thái chạy của từng khối (`block_rt_t`), Timer/Counter và bộ đệm HTTP. So với RAM bản build ARM gần nhất 112.736 B [ĐO, số do chủ dự án báo], các mảng này chiếm khoảng 27%. Khoản lớn nhất là 16 slot Pub/HTTP (20.480 B hai bản).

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
| **Tổng, bật hết** | | **5.194** |

Sector Config là 8.192 B, còn 2.998 B khi bật hết. wifi-io không bật Zigbee nên tổng 5.130 B, còn 3.062 B [SUY LUẬN từ macro `RESERVE`]. Firmware từ chối bản ghi có bit lạ, `ver` lạ hoặc `body_len` không khớp cờ; kích thước từng phần được `_Static_assert` đối chiếu với header module.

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
- Các loại khối có pin và khối kết nối (MB_READ, MB_WRITE, Pub/HTTP, Sub, sau này TCP client) được xếp nối tiếp từ một địa chỉ đầu đã định, theo thứ tự cố định trong header.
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
| Pub / HTTP | `SLOTS` 16, `HDR` 64, `TMPL` 256 | `STRIDE` = 320, Flash 128 B (Config) + 512 B (Payload) mỗi slot |
| Sub | `BLOCKS` 8, `HDR` 24, `PIN_REGS` 16, `MAX_PINS` 4, `RSV` 40 | `STRIDE` = 128, Flash mỗi khối = (`HDR` + `MAX_PINS` × `PIN_REGS`) × 2 = 176 B |
| Broker, Will, TLS, Commit | độ lệch cố định so với đầu cụm: `+0x00`, `+0x60`, `+0x80`, `+0xE0` | cụm 0x100 thanh ghi |

Công thức dẫn xuất (một chỗ duy nhất, mọi module dùng lại):

- `STRIDE = HDR + MAX_PINS × PIN_REGS + RSV` (Pub/HTTP: `HDR + TMPL`).
- Độ lệch pin `i` trong khối = `HDR + i × PIN_REGS`; địa chỉ khối `k` = `BASE + k × STRIDE`; địa chỉ pin = địa chỉ khối + độ lệch pin. Các độ lệch này hiện còn nằm tay trong từng header module, sau này đọc từ đây.
- `ALIGN(x)` = làm tròn lên bội của `0x100`.

**Chuỗi sinh địa chỉ.** Chuỗi 1 bắt đầu ở `0x1000`, chuỗi 2 bắt đầu ở `0x2000`. Mỗi mục bắt đầu tại `ALIGN(cuối mục trước)`:

| Chuỗi | Thứ tự | Công thức đầu mục |
|---|---|---|
| 1 | MB_READ, MB_WRITE, Pulse, Wi-Fi, bảng cổng | `0x1000`; mục sau = `ALIGN(đầu + SPAN)` của mục trước |
| 2 | Pub/HTTP, Sub, cụm Broker/Will/TLS/Commit | `0x2000`; mục sau = `ALIGN(đầu + SLOTS × STRIDE)` của mục trước |

Mốc cố định, không sinh: `0x1640..0x16BF` giữ chỗ DTU/TCP client [CHỐT], Zigbee `0x1700`, và các vùng cố định ở mục 2. `_Static_assert`: cuối chuỗi 1 ≤ `0x1640`, cuối chuỗi 2 ≤ `0x8FFF`, không chạm mốc cố định.

**Kiểm bằng script tạm trên PC [ĐO]** (Python, chưa phải test C của firmware): với mặc định, chuỗi sinh ra đúng bản đồ V3 hiện tại cho cả 11 địa chỉ đầu mục (`0x1000`, `0x1100`, `0x1200`, `0x1300`, `0x1400`, `0x2000`, `0x3400`, `0x3800`, `0x3860`, `0x3880`, `0x38E0`). Ví dụ cấu hình khác:

| Cấu hình | Kết quả |
|---|---|
| DTU-A: MB_READ 8, MB_WRITE 8 | MB_WRITE `0x1200`, Pulse `0x1400`, Wi-Fi `0x1500`, bảng cổng `0x1600..0x163F`; vừa khít trước `0x1640`. Chuỗi 2 không đổi. |
| DTU-B: Sub 16 | Sub `0x3400..0x3BFF`; Broker `0x3C00`, Will `0x3C60`, TLS `0x3C80`, Commit `0x3CE0`. |
| MB_READ 16, MB_WRITE 8 | Bảng cổng sang `0x1800`, vượt `0x1640`: **assert lúc build chặn**. |

Hệ quả: với DTU-A và DTU-B, địa chỉ Pulse, Wi-Fi, bảng cổng hoặc Broker, Will, TLS, Commit **khác V3**. Vì vậy cần bảng mô tả chỉ đọc và V4 (mục 5.2): App không được ghi cứng các địa chỉ này cho board đã đổi số khối. Với board giữ mặc định (wifi-io) mọi địa chỉ giữ nguyên V3.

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

## 7. Câu hỏi cho team App

1. Chấp nhận đọc bảng mô tả khối chỉ đọc mỗi lần kết nối không? Firmware chưa chọn địa chỉ cho bảng này.
2. V4 chạy song song với V3 (wifi-io giữ V3), hay thay hẳn?
3. Chỗ trong bản đồ cho khối TCP client và DTU: App dự kiến vùng địa chỉ và kích thước khối nào? Firmware đang giữ `0x1640..0x16BF`.
4. Timer, Counter, Rule có cần vào cơ chế cấu hình không? Firmware nghiêng về không ở giai đoạn đầu.
5. App hiện hỗ trợ tối đa bao nhiêu khối mỗi loại, và số đó lấy từ đâu?
6. Khi layout lệch phiên bản (chữ ký không khớp), App muốn nhận mã lỗi nào và hiển thị ra sao?

## 8. Chưa xác minh

- RAM thật của từng khối: chưa đo bằng map file; chưa tính `block_rt_t`, `timer_cfg_t`, `counter_cfg_t`, bộ đệm HTTP. [CHƯA XÁC MINH]
- Có `_Static_assert` số khối ≤ 8 cho MB_READ, MB_WRITE, Timer/Counter hay không: chưa thấy trong `.c`; chưa tìm hết các file. [CHƯA XÁC MINH]
- Tổng Config 5.130 B của wifi-io tính từ macro, chưa đo trên board. [CHƯA XÁC MINH]
- Chuỗi sinh địa chỉ ở mục 5.6 mới kiểm bằng script Python trên PC; chưa có code `splc_config_block.h`, chưa có test C, chưa build ARM, chưa chạy trên board. [CHƯA XÁC MINH]
- Quy tắc căn `0x100` và thứ tự trong chuỗi là lựa chọn của firmware, chưa bàn với App. [ĐỀ XUẤT]