# SPLC – Flash Layout v2 & Phương pháp lưu Payload MQTT/HTTP

Trạng thái: **bản nháp thiết kế, chưa có code.**
Căn cứ: `splc` HEAD `93f77a9`, `mesh_wf` HEAD `a95de0c`, chip STM32H5 (flash 256 KB, sector 8 KB, 2 bank × 128 KB).
Thay thế một phần: `SPLC_Flash_Layout_Design.md` (v1, có backup A/B cho Rule/Payload).

Quy ước đánh dấu: **[ĐO]** = lấy từ `#define`/code; **[ƯỚC]** = ước lượng; **[CHƯA XÁC MINH]** = chưa đối chiếu với code hay datasheet.

---

## 1. Quyết định từ cuộc họp

1. Bỏ backup cho Rule và Payload. Hỏng thì user tự nạp lại.
2. `DATA_BASE` giữ `0x08040000` (cuối flash); các vùng tính từ cuối xuống.
3. Retain gồm `RETAIN_NUM` sector; Retain backup **luôn đúng 1 sector**, bất kể `RETAIN_NUM`. Hai bên đổi vai nhau, không còn cơ chế "gom vào RAM rồi ghi lại".
4. Thêm vùng **Config** gom mọi cấu hình. Chấp nhận đổi một config là phải Deploy lại Rule.
5. Firmware mở rộng lên 208 KB (dùng sector Wi-Fi cũ).
6. Tối đa **16 khối** dùng chung cho MQTT publish và HTTP: x + y ≤ 16.
7. App giới hạn template **512 B**. Sector Payload chỉ chứa template.
8. Mã nguồn phải kế thừa được: số sector mỗi vùng là macro.
9. **Ưu tiên cao nhất cho Retain: ghi PVD phải phản ứng ngay khi mất nguồn**, như thời còn dùng 3 sector xoay vòng. Thiết kế §6 lấy yêu cầu này làm gốc.

## 2. Layout v2

### 2.1 Bản đồ mặc định (H523, 256 KB)

| Vùng | Địa chỉ | Số sector |
|---|---|---|
| Rule | `0x0803E000–0x0803FFFF` | 1 |
| Payload | `0x0803C000–0x0803DFFF` | 1 |
| Retain | `0x0803A000–0x0803BFFF` | 1 |
| Retain backup | `0x08038000–0x08039FFF` | 1 |
| Cert (mqtt-cert) | `0x08036000–0x08037FFF` | 1 |
| Config | `0x08034000–0x08035FFF` | 1 |
| Firmware | `0x08000000–0x08033FFF` | 208 KB |

Kiểm: 6 sector × 8 KB = 48 KB; 256 − 48 = 208 KB.

### 2.2 Macro (đề xuất, tên có thể đổi cho khớp `splc_flash_define.h`)

| Macro | Ý nghĩa | Mặc định |
|---|---|---|
| `SPLC_FLASH_SECTOR_SIZE` | cỡ sector chip | 8 KB |
| `SPLC_FLASH_STORE_RULE_NUM` | sector vùng Rule | 1 |
| `SPLC_FLASH_STORE_PAYLOAD_NUM` | sector vùng Payload | 1 |
| `SPLC_FLASH_STORE_RETAIN_NUM` | số sector Retain (Retain backup luôn 1 sector, không có macro riêng) | 1 |
| `SPLC_FLASH_STORE_CONFIG_NUM` | sector vùng Config | 1 |
| `SPLC_FLASH_STORE_CERT_NUM` | sector kho chứng chỉ | 1 |
| `SPLC_MAX_PAYLOAD_BLOCKS` | số khối tối đa MQTT + HTTP | 16 |
| `SPLC_PAYLOAD_SLOT_BYTES` | cỡ mỗi slot | 512 |

Địa chỉ các vùng tính từ `DATA_BASE` xuống theo thứ tự: Rule, Payload, Retain, Retain backup, Cert, Config. Firmware kết thúc ngay dưới Config.
Tổng sector dữ liệu = `RULE + PAYLOAD + RETAIN_NUM + 1 + CERT + CONFIG` (số `1` là Retain backup).
Vùng Retain chiếm `RETAIN_NUM` sector liền nhau; Retain backup là 1 sector nằm ngay dưới nó.

### 2.3 Ràng buộc kiểm lúc biên dịch (`_Static_assert`)

- `PAYLOAD_NUM × SECTOR_SIZE ≥ SPLC_MAX_PAYLOAD_BLOCKS × SPLC_PAYLOAD_SLOT_BYTES`.
- Kích thước tối đa bản ghi Rule ≤ `RULE_NUM × SECTOR_SIZE`; tương tự Config.
- Mọi vùng dữ liệu nằm trọn trong bank 2 và căn theo sector.
- `RETAIN_NUM ≥ 1`. Số sector Retain backup cố định bằng 1.

Đổi sang chip lớn hơn chỉ cần sửa các macro trên. Ví dụ 32 khối: `SPLC_MAX_PAYLOAD_BLOCKS = 32`, `PAYLOAD_NUM = 2`.

### 2.4 Lưu ý bank

Mọi sector dữ liệu nằm trong bank 2. Firmware 208 KB vượt 128 KB của bank 1 nên một phần code chạy trong bank 2 (hiện 200 KB cũng đã như vậy). Ghi/xoá bank 2 khi code đang chạy từ bank 2 có thể làm CPU đứng. **[CHƯA XÁC MINH]** – cần đo, liên quan rủi ro R2 trong `SPLC_Watchdog_Design.md`.

## 3. Nội dung từng vùng

| Vùng | Chứa |
|---|---|
| **Rule** | rule, FB, SUB (subscribe), PULSE, **header của 16 khối pub/HTTP**, CRC-32 payload, `deploy_id` |
| **Config** | MB_READ (kèm bảng RS-485), MB_WRITE, TYPES, Zigbee, broker, Last Will, Wi-Fi, cấu hình HTTP chung, `deploy_id` |
| **Payload** | 16 slot × 512 B, chỉ chứa nội dung template (không header, không magic) |

### 3.1 Dự toán dung lượng

**Rule (8192 B)**

| Mục | Byte | Nguồn |
|---|---|---|
| Header bản ghi (seq, rule_count, crc16) | 8 | [ĐO] |
| 100 rule × 32 B | 3200 | `MAX_RULES = 100` [ĐO]; 32 B/rule [CHƯA XÁC MINH] |
| FB | 128 | [ĐO] |
| SUB (8 × 88 thanh ghi × 2 B) | 1408 | [ĐO] |
| PULSE (EXT) | 260 | [ĐO] |
| Header 16 khối (16 × 96 B) | 1536 | [ĐO] cấu trúc wire |
| CRC-32 payload + `deploy_id` | 8 | đề xuất |
| **Tổng** | **≈ 6548 (≈ 80%)** | còn dư ≈ 1,6 KB |

**Config (8192 B)**

| Mục | Byte | Nguồn |
|---|---|---|
| MB_READ (kèm RS-485) | 640 | [ĐO] |
| MB_WRITE | 512 | [ĐO] |
| TYPES (1 B/tag × 128) | 128 | [ĐO] |
| Zigbee | ≈ 64 | [CHƯA XÁC MINH] suy từ comment `0x1700..0x171F` |
| Broker | 192 | [ĐO] |
| Last Will | ≈ 64 | [CHƯA XÁC MINH] theo ICD |
| Wi-Fi (ssid, pass, IP, cờ) | 128 | [ĐO] (slot hiện tại 160 B) |
| HTTP chung | ≈ 1500 | [ƯỚC] của người dùng; chưa có định nghĩa |
| Header bản ghi (magic, ver, `deploy_id`, crc) | ≈ 16 | đề xuất |
| **Tổng** | **≈ 3244** | còn dư > 4 KB |

Tính theo ước lượng thô của người dùng (MB 1,2 KB, Types 0,3 KB, MQTT 1,5 KB, Zigbee 0,5 KB, 485 0,5 KB, Wi-Fi 0,18 KB, HTTP 1,5 KB) thì Config tối đa ≈ 5,7 KB, vẫn vừa. Bảng RS-485 128 B đã nằm trong MB_READ, nên "485 0,5 KB" có thể bị tính hai lần.

**Payload:** 16 × 512 B = 8192 B, đúng bằng một sector, dư 0. Vì thế mọi siêu dữ liệu đều đặt ngoài sector này.

## 4. Phương pháp lưu và nhận biết payload

### 4.1 Mô hình slot

- Sector Payload chia thành 16 slot, mỗi slot 512 B. Slot i nằm ở `PAYLOAD_BASE + i × 512`.
- Slot không có nhãn. Ý nghĩa của slot i nằm trong **header số i** ở vùng Rule.
- Header i đi cùng slot i; kiểu và độ dài của slot nằm ngay trong header đó, không cần bảng phụ.

### 4.2 Các trường liên quan đến slot trong header

| Trường | Kích thước | Ý nghĩa |
|---|---|---|
| `type` | 1 B | 0 = trống, 1 = MQTT publish, 2 = HTTP |
| `tmpl_len` | 2 B | độ dài thật của template, 0..512 (cần vì template đủ 512 B không còn chỗ cho NUL) |
| `enable` | 1 bit | bit trong `control_flags` đã có |

Header pub hiện là 96 B (`SPLC_MqttTelemetryBlock_t`, có `reserved_header` 2 B). **[CHƯA XÁC MINH]** còn đủ chỗ cho 3 B trên hay không; nếu thiếu thì mở rộng header và tính lại dung lượng Rule ở §3.1. Cấu trúc khối HTTP **chưa có** trong code; giả định header HTTP cũng ≈ 96 B và body/template nằm trong slot (xem §8).

### 4.3 Phân loại MQTT/HTTP

- Mỗi header chỉ có một `type`, nên **x + y ≤ 16 tự động đúng**.
- Khi khởi động, module MQTT duyệt các header có `type = 1`, module HTTP duyệt `type = 2`, mỗi module dùng slot tương ứng.
- Template được **đọc trực tiếp từ flash** (flash STM32 ánh xạ bộ nhớ) bằng con trỏ và `tmpl_len`; không chép sang RAM.
- Lúc commit vẫn kiểm x + y ≤ 16 và `tmpl_len ≤ 512` để App nhận mã lỗi rõ ràng.

## 5. Deploy và khởi động

### 5.1 Thứ tự ghi một lần Deploy

1. Xoá và ghi sector **Payload** (ghi theo khối nhỏ, căn 16 B).
2. Ghi **Rule** (chứa CRC-32 của payload và `deploy_id` mới); header + CRC của bản ghi ghi **sau cùng**.
3. Ghi **Config** với cùng `deploy_id`; header + CRC ghi sau cùng. Config là bản ghi chốt.

Mất điện giữa chừng thì vùng đang ghi có header trống hoặc CRC sai, tức "không hợp lệ", không bao giờ là dữ liệu dở dang được dùng.
Không ghi lại cùng một ô flash hai lần mà chưa xoá (H5 có ECC theo quad-word 16 B) **[CHƯA XÁC MINH với datasheet]**.

### 5.2 Kiểm khi khởi động

| Điều kiện | Kết quả |
|---|---|
| CRC bản ghi Rule sai / trống | Không có rule; MQTT/HTTP tắt |
| CRC-32 của Payload ≠ giá trị lưu trong Rule | MQTT/HTTP tắt; Rule vẫn chạy |
| `deploy_id` Rule ≠ Config | **Chưa quyết định** (xem §8) |
| Config trống / CRC sai | Dùng giá trị mặc định / các dịch vụ phụ thuộc Config không khởi động |

Payload không có header riêng, nên liên kết với Rule chỉ qua CRC-32 lưu trong Rule.

## 6. Retain / Retain backup (đổi vai, backup luôn 1 sector) – ưu tiên PVD

Gọi N = `RETAIN_NUM`. Vùng Retain có N sector, Retain backup có 1 sector.

### 6.1 Vì sao PVD hiện chưa phản ứng ngay (đọc từ code `plc_retain.c`, HEAD `93f77a9`)

Hiện tượng "rút nguồn mà PVD không ghi ngay" do người dùng báo; các nguyên nhân dưới đây **suy ra từ việc đọc code, chưa kiểm chứng trên phần cứng**.

Thiết kế 1 sector hiện tại không còn sector pre-erase như bản 3 sector cũ (comment trong `plc_retain.h`: "no pre-erase of another sector any more"). Ngắt PVD chỉ được ghi vào 2 trang dự phòng cuối sector (trang 54–55), không bao giờ xoá. Hàm `retain_emergency_snapshot()` **trì hoãn** (đặt cờ `s_emergency_pending`, chờ vòng lặp chính) trong các trường hợp:

| # | Điều kiện | Hậu quả khi đang mất nguồn |
|---|---|---|
| 1 | Hết trang trống (cần xoá sector) | Không ghi được. Xảy ra khi 2 trang dự phòng đã dùng hết mà chưa gom (compaction là "lười": chỉ làm ở lần ghi chính kế tiếp, hoặc ở boot khi không còn trang trống nào) |
| 2 | Vòng lặp chính đang trong thao tác Flash (`s_flash_op_depth != 0`) | ISR không đụng Flash, chỉ đặt cờ. Thao tác dài nhất là xoá sector khi gom, và xoá/ghi Rule |
| 3 | Ghi PVD kế tiếp trong vòng `RETAIN_EMERGENCY_MIN_INTERVAL_MS` (5000 ms) | Bỏ qua (chống dội, có chủ đích) |
| 4 | Ghi xong nhưng đọc lại không khớp | Đặt cờ chờ vòng lặp chính |
| 5 | `retain_values_changed()` = false | Không ghi (đúng, không có gì mới) |

Các trường hợp 1, 2, 4 đẩy việc sang vòng lặp chính, nhưng khi nguồn đang sụt thì vòng lặp chính gần như không còn thời gian. Nên coi chúng là **mất dữ liệu thay đổi sau lần ghi cuối**.

Thêm một điểm yếu có sẵn trong thiết kế 1 sector (ghi trong comment của code): từ lúc bắt đầu xoá cho đến khi ghi xong trang 0, sector không có trang hợp lệ nào, nên mất điện đúng lúc đó mất toàn bộ giá trị đã lưu.

### 6.2 Cơ chế đổi vai

- Trang Retain: 144 B, có `seq_num` tăng dần và CRC-16 mỗi trang (`plc_retain.c`). Mỗi sector 56 trang: 54 trang chính + 2 trang dự phòng PVD (`SPLC_RETAIN_PVD_RESERVE_PAGES`).
- Khi khởi động: quét **tất cả** sector (N Retain + 1 backup), chọn trang hợp lệ có `seq_num` cao nhất. Phía chứa trang đó là phía hoạt động. Vai trò được suy ra, không lưu.
- Phía hoạt động hết trang chính: ghi snapshot (1 trang, `seq_num` tiếp nối) vào trang 0 của phía kia, **xác nhận đọc lại**, rồi mới xoá phía cũ. Từ đó phía kia là phía hoạt động.
- Mỗi phía có trang dự phòng PVD riêng ở cuối sector của nó, kể cả khi phía hoạt động là backup (1 sector).
- Mất điện sau khi ghi snapshot mà trước khi xoá: cả hai phía có trang hợp lệ, `seq_num` cao hơn thắng.
- **Không còn khoảng "không có trang hợp lệ"**: phía cũ chỉ bị xoá khi phía mới đã có snapshot đã xác nhận. Đây là điểm cải thiện so với thiết kế 1 sector.
- Mài mòn: trong một chu kỳ (Retain đầy, rồi backup đầy), mỗi sector, kể cả backup, bị xoá đúng 1 lần.

### 6.3 Nguyên tắc ưu tiên PVD

**P1 – Luôn có trang trống cho PVD, không cần xoá.**
Bất biến: số trang trống trong sector hoạt động ≥ `SPLC_RETAIN_PVD_RESERVE_PAGES` tại mọi thời điểm, trừ khi ISR vừa dùng. Để giữ bất biến:
- Sau mỗi lần ISR dùng trang dự phòng, vòng lặp chính phải **chuyển vai ngay** (không chờ lần ghi chính kế tiếp như hiện tại) khi số trang trống còn lại thấp hơn ngưỡng.
- Ở khởi động: nếu phía hoạt động còn ít trang trống hơn ngưỡng thì chuyển vai ngay. Việc này an toàn vì đổi vai không có khoảng trống hợp lệ (§6.2). Hiện tại code chỉ gom khi không còn trang trống nào.

**P2 – ISR không xoá, không chờ, không ghi log** (giữ nguyên như hiện tại). Nó ghi vào trang trống đầu tiên của phía hoạt động theo thứ tự tăng dần. ISR không bao giờ khởi động việc chuyển vai.

**P3 – Thu hẹp cửa sổ "Flash đang bận".**
- Trước mọi thao tác Flash dài của vòng lặp chính (xoá phía cũ, Deploy Rule/Payload/Config), ghi một snapshot mới nhất nếu retain đã đổi, rồi mới bắt đầu. Nếu PVD đến lúc đang bận, chỉ mất thay đổi xảy ra *trong* thao tác đó.
- Khi N > 1, xoá phía cũ **lười từng sector**, mỗi lần chỉ bận trong thời gian xoá một sector. Đề xuất chốt phương án này (giải quyết điểm mở 7 ở §8).
- Dữ liệu cũ luôn còn nguyên trong lúc xoá phía cũ (snapshot mới đã nằm ở phía kia), nên PVD trùng lúc xoá chỉ làm mất thay đổi sau snapshot cuối, không mất cả vùng.

**P4 – Chống dội giữ nguyên** (`RETAIN_EMERGENCY_MIN_INTERVAL_MS`). Sự kiện PVD đầu tiên sau khởi động luôn được ghi vì `s_emergency_seen` ban đầu là false.

**P5 – Kích thước dự phòng là tham số, không phải hằng ngầm định.** `SPLC_RETAIN_PVD_RESERVE_PAGES` hiện bằng 2 (đủ cho 2 sự kiện PVD liên tiếp, mỗi sự kiện dùng 1 trang). Cần chốt giá trị cuối sau khi xem nguồn có dội hay không; `_Static_assert` giữ nguyên: dự phòng ≥ 1 và nhỏ hơn số trang mỗi sector.

### 6.4 Quan sát thực tế, cách xác nhận và kiểm thử

**Quan sát từ người dùng (chưa tìm ra nguyên nhân):** một rule đếm bằng counter, ghi vào `vreg0_retain`; bấm đến 8 rồi rút nguồn đột ngột, cắm lại thì giá trị về **0** (bản 3 sector lưu kịp 8). Cấu hình mesh_wf: `PLC_PVD_EMERGENCY_SAVE_ENABLE = 1`, `RETAIN_SNAPSHOT_PERIOD_MS` = 10 phút; mã `plc_retain.c`, `plc_retain.h`, `stm32h5_pwd.c` giống `splc`. Vì chu kỳ định kỳ là 10 phút, trong phép thử chỉ có ngắt PVD mới lưu được giá trị 8.

Hai nhóm nguyên nhân cần phân biệt trước khi sửa:
1. PVD không ghi được (ngắt không kịp chạy, không có trang trống, hoặc bị trì hoãn như §6.1).
2. PVD đã ghi nhưng giá trị bị mất sau khởi động: `retain_boot_init()` nạp lại giá trị, rồi rule counter (bộ đếm trong RAM về 0 sau reset) ghi đè `vreg0_retain`. **[CHƯA XÁC MINH]**

Phép thử đề xuất, theo thứ tự:
- **A.** Tắt rule; ghi tay 8 vào `vreg0_retain` bằng App/Modbus; rút nguồn; đọc lại ngay sau khởi động. Ra 8 thì lỗi ở rule đè giá trị; ra 0 thì lỗi ở lưu/nạp.
- **B.** Đọc log boot: `restored: page X seq=Y next page Z` (có trang hợp lệ) hay `no valid retain data` (không có). So `seq` giữa hai lần khởi động để biết PVD có ghi thêm trang không.
- **C.** Nếu vẫn chưa rõ: đưa một chân GPIO ra khi vào/ra ngắt PVD để biết ngắt có chạy và chạy bao lâu.

Cách xác nhận từng nguyên nhân ở bảng §6.1 bằng cách quan sát `s_emergency_pending`, `s_flash_op_depth` và trang đang ghi lúc rút nguồn. Các kịch bản cần thử sau khi sửa:

Trước khi sửa code, xác nhận từng nguyên nhân ở bảng §6.1 bằng cách quan sát `s_emergency_pending`, `s_flash_op_depth` và trang đang ghi lúc rút nguồn (ví dụ đưa ra một chân GPIO khi vào/ra ISR). Các kịch bản cần thử sau khi sửa:
1. Rút nguồn khi chạy bình thường (còn nhiều trang trống).
2. Rút nguồn khi phía hoạt động chỉ còn trang dự phòng.
3. Rút nguồn đúng lúc đang chuyển vai (ghi snapshot, và lúc xoá phía cũ).
4. Rút nguồn đúng lúc đang Deploy.
5. Nguồn chập chờn nhiều lần liên tiếp.
Cần đo: năng lượng/thời gian hold-up so với thời gian ghi một trang (9 quad-word) và thời gian xoá một sector.

### 6.5 Chưa xác minh

- Thời gian xoá sector H5 và thời gian hold-up của board chưa đo.
- Chưa biết flash H5 có hỗ trợ tạm dừng lệnh xoá để ISR ghi chen vào hay không; thiết kế này **không dựa vào** khả năng đó.
- Số trang mỗi sector (56 = 8192 / 144) và 2 trang dự phòng lấy từ code hiện tại.

## 7. Điều khoản vận hành

- Mọi thay đổi Config, Rule hay Payload đều đi qua Deploy đầy đủ ba vùng.
- Ghi/xoá flash làm CPU đứng (R2): thời gian xoá sector chưa đo, phải bảo đảm watchdog được nuôi hoặc gia hạn trong lúc xoá.

## 8. Điểm mở / cần chốt

1. **Khối HTTP** chưa có định nghĩa: URL, method, header HTTP và body có vừa "96 B header + 512 B template" không? Nếu cần hơn, mô hình slot phải xem lại.
2. `deploy_id` Rule ≠ Config thì Rule có chạy không? (Hiện đề xuất: không chạy MQTT/HTTP; Rule logic chờ quyết định.)
3. Header pub còn đủ chỗ cho `type` + `tmpl_len` không (§4.2)?
4. Khối subscribe giữ 8 khối × 176 B, hay thuộc 16 khối chung? Hiện giả định nằm riêng trong Rule.
5. Số byte mỗi rule (32 B), kích thước Zigbee và Last Will cần đối chiếu trực tiếp với `#define`.
6. Thời gian xoá sector và ảnh hưởng của firmware chạy trong bank 2 chưa đo.
7. Khi `RETAIN_NUM > 1`: xoá lười từng sector (đề xuất ở §6.3 P3) hay xoá hết ngay sau khi chuyển vai?
9. Kích thước khối pub (**đã chốt theo thỏa thuận App/Firmware: 304 thanh ghi = 0x130, header 48 thanh ghi = 96 B, template 256 thanh ghi = 512 B**; PUB `0x2000–0x297F`, SUB `0x2980`, Broker `0x2D80`, Will `0x2DE0`, TLS `0x2E00–0x2E46`, Commit `0x2E60`). `splc` HEAD `93f77a9` khớp đúng. Hai nơi còn lệch cần đồng bộ: `mesh_wf/SynaptixSDK/libs/simple_plc` (header 64 thanh ghi = 128 B, khối 320 = 0x140, SUB `0x2A00`, Commit `0x2EE0`) và `paa_bot` (khối 288). Dự toán Rule ở §3.1 tính theo 96 B nên giữ nguyên (≈ 6548 B).
8. Giá trị cuối của `SPLC_RETAIN_PVD_RESERVE_PAGES` (hiện 2) và ngưỡng để chuyển vai sớm (P1).

## 9. Công việc kéo theo (chưa làm)

- Sửa `splc_flash_define.h`: bỏ A/B Rule/Payload, thêm Config và Retain backup, thêm macro ở §2.2.
- Sửa `plc_retain.c`: đổi vai N + 1 sector, chuyển vai sớm theo P1, ghi snapshot trước thao tác Flash dài (P3), quét N + 1 sector ở khởi động.
- Mở rộng header bản ghi Rule (`deploy_id`, CRC-32 payload) và định nghĩa bản ghi Config.
- Cập nhật ICD MQTT/HTTP và bản đồ Modbus: 16 khối × (header + template 512 B).
- App (`paa_bot`): giới hạn 16 khối dùng chung; chọn `type` khi tạo khối; hiển thị lỗi commit.
- Cập nhật `SPLC_Flash_Layout_Design.md` lên v2 theo tài liệu này; các quyết định cũ D1, D4, D8, D10, D11 bị thay đổi.