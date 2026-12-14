# SPLC – Flash Layout v2.2 & Phương pháp lưu Payload MQTT/HTTP

Trạng thái: **bản nháp thiết kế.** Cập nhật 10/12/2026 theo layout **v2.2** (chia vai trò Rule / Config / Payload) và bản đồ thanh ghi **V3**. Cập nhật 14/12/2026: body HTTP 512 B (Payload chỉ chứa template, Url vào Config, Headers thành section Config mới, `ver` Config 3); code chưa sửa theo. Một số mục cũ ở §8 chưa rà lại (đánh dấu ở §8).
Căn cứ: `splc` HEAD `38e81bc`, `mesh_wf` HEAD `429d711`, `paa_bot` HEAD `096862f` (bản trước dựa `a78304a` / `2bc99ae` / `e6c2b92`), chip STM32H5 (flash 256 KB, sector 8 KB, 2 bank × 128 KB).
Thay thế: bản v2 của tài liệu này và `SPLC_Flash_Layout_Design.md` (v1, có backup A/B cho Rule/Payload; tài liệu v1 sẽ bị xóa). Bảng bản đồ Flash chuẩn và thứ tự ghi nằm ở `SPLC_Flash_Layout_New.md` mục 1 và 3.1; bản đồ thanh ghi ở `SPLC_REGISTER_SYSTEM_FIRMWARE.md`. Khi có chỗ lệch, hai tài liệu đó là chuẩn.

Quy ước đánh dấu: **[ĐỌC]** = lấy từ `#define`/code; **[ĐO]** = đo trên board hoặc build; **[ƯỚC]** = ước lượng; **[SUY LUẬN]**; **[ĐỀ XUẤT]**; **[CHỐT]** = chủ dự án đã chốt; **[CHƯA XÁC MINH]** = chưa đối chiếu với code hay datasheet.

---

## 1. Quyết định từ cuộc họp

1. Bỏ backup cho Rule và Payload. Hỏng thì user tự nạp lại.
2. `DATA_BASE` giữ `0x08040000` (cuối flash); các vùng tính từ cuối xuống.
3. Retain gồm `RETAIN_NUM` sector; Retain backup **luôn đúng 1 sector**, bất kể `RETAIN_NUM`. Hai bên đổi vai nhau, không còn cơ chế "gom vào RAM rồi ghi lại".
4. Thêm vùng **Config** gom mọi cấu hình. Chấp nhận đổi một config là phải Deploy lại Rule.
5. Firmware **200 KB**: sector bảo mật 8 KB (`0x08032000`, khối khóa thiết bị) nằm ngay dưới Config và không thuộc macro vùng dữ liệu (bản trước ghi 208 KB, nay không còn đúng) [CHỐT, ICD 15 bản splc].
6. Tối đa **16 khối** dùng chung cho MQTT publish và HTTP: x + y ≤ 16. Sub tính riêng, ≤ 8.
7. App giới hạn template **512 B**. Sector Payload chỉ chứa template.
8. Mã nguồn phải kế thừa được: số sector mỗi vùng là macro.
9. **Ưu tiên cao nhất cho Retain: PVD hiện hoạt động đúng (rút nguồn vẫn lưu được); thiết kế đổi vai mới không được làm yếu điều đó.** Mọi thay đổi ở §6 được đánh giá theo tiêu chí này.
10. **Chia vai trò v2.2 [CHỐT 10/12/2026]:** Config = cấu hình *kết nối/cổng* (Broker, cấu hình 128 B của 16 slot Outbound và Sub; Sub chuyển từ Rule sang Config ngày 10/12/2026 theo chủ dự án); Rule = *logic* (rule, FB, Pulse); Payload = template thuần dữ liệu, không header.
11. **Bản đồ thanh ghi V3, phương án A [CHỐT 10/12/2026]:** 16 slot Outbound liền từ `0x2000`; Sub `0x3400`, Broker `0x3800`, Will `0x3860`, TLS `0x3880`, Commit `0x38E0`.
12. **Không migrate:** board lên v2.2 phải Deploy lại.
13. **Body HTTP 512 B [CHỐT 14/12/2026, chủ dự án; App xác nhận bỏ bảng Fields và Raw, các điểm còn lại chờ App]:** sector Payload chỉ chứa CustomTemplate 512 B của từng slot (như Pub). Url HTTP (79 ký tự + NUL) nằm trong 128 B Config của slot (`+24..+63`). Headers (95 ký tự + NUL, 16 × 96 B) là section Config mới, cờ `0x0200`, cửa sổ thanh ghi `0x3900..0x3BFF`. `ver` Config tăng 2 lên 3; board nạp firmware mới phải Deploy lại qua đường cục bộ. Chi tiết: `SPLC_LAYOUT_HTTP.md`.

## 2. Layout v2.2

### 2.1 Bản đồ mặc định (H523, 256 KB)

| Vùng | Địa chỉ | Số sector |
|---|---|---|
| Rule | `0x0803E000–0x0803FFFF` | 1 |
| Payload | `0x0803C000–0x0803DFFF` | 1 |
| Retain | `0x0803A000–0x0803BFFF` | 1 |
| Retain backup | `0x08038000–0x08039FFF` | 1 |
| Cert (mqtt-cert) | `0x08036000–0x08037FFF` | 1 |
| Config | `0x08034000–0x08035FFF` | 1 |
| **Bảo mật** | `0x08032000–0x08033FFF` | 1 (ngoài macro vùng dữ liệu) |
| Firmware | `0x08000000–0x08031FFF` | 200 KB |

Kiểm: 6 sector dữ liệu × 8 KB = 48 KB; + sector bảo mật 8 KB = 56 KB; 256 − 56 = 200 KB.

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
| `SPLC_FLASH_SECURITY_ADDR` | địa chỉ sector bảo mật (= Config − 1 sector) | `0x08032000` |

Địa chỉ các vùng tính từ `DATA_BASE` xuống theo thứ tự: Rule, Payload, Retain, Retain backup, Cert, Config. Sector bảo mật nằm ngay dưới Config; firmware kết thúc ngay dưới sector bảo mật.
Tổng sector dữ liệu = `RULE + PAYLOAD + RETAIN_NUM + 1 + CERT + CONFIG` (số `1` là Retain backup).
Vùng Retain chiếm `RETAIN_NUM` sector liền nhau; Retain backup là 1 sector nằm ngay dưới nó.

### 2.3 Ràng buộc kiểm lúc biên dịch (`_Static_assert`)

- `PAYLOAD_NUM × SECTOR_SIZE ≥ SPLC_MAX_PAYLOAD_BLOCKS × SPLC_PAYLOAD_SLOT_BYTES`.
- Kích thước tối đa bản ghi Rule ≤ `RULE_NUM × SECTOR_SIZE` (3.596 B); tương tự Config (bật hết, có Sub và Headers: 6.730 B, §3.1).
- Section Headers = 16 × 96 B = 1.536 B [ĐỀ XUẤT, chưa có code]; mỗi slot 96 B phải bằng cỡ cửa sổ Headers của slot (48 thanh ghi).
- Section Outbound = 8 + `SPLC_MAX_PAYLOAD_BLOCKS` × 128 B = 2.056 B; 128 B mỗi slot phải bằng `SPLC_MQTT_PUB_HEADER_BYTES`.
- Mọi vùng dữ liệu nằm trọn trong bank 2 và căn theo sector.
- `RETAIN_NUM ≥ 1`. Số sector Retain backup cố định bằng 1.
- Firmware kết thúc ≤ `SPLC_FLASH_SECURITY_ADDR`.

Đổi sang chip lớn hơn chỉ cần sửa các macro trên. Ví dụ 32 khối: `SPLC_MAX_PAYLOAD_BLOCKS = 32`, `PAYLOAD_NUM = 2`, và section Outbound thành 4.104 B (Config tối đa khoảng 5.834 B, vẫn vừa một sector).

### 2.4 Lưu ý bank

Mọi sector dữ liệu nằm trong bank 2. Firmware 200 KB vượt 128 KB của bank 1 nên một phần code chạy trong bank 2. Ghi/xoá bank 2 khi code đang chạy từ bank 2 có thể làm CPU đứng. **[CHƯA XÁC MINH]** – cần đo, liên quan rủi ro R2 trong `SPLC_Watchdog_Design.md`.

## 3. Nội dung từng vùng

| Vùng | Chứa |
|---|---|
| **Rule** | rule, FB, PULSE. Header 8 B. Sub đã chuyển sang Config (10/12/2026) và không còn section MQTT (bit 13 không dùng). `deploy_id` không nằm ở Rule: nó nằm ở header Config và bằng `seq_num` của bản ghi Rule |
| **Config** | MB_READ (kèm bảng RS-485), MB_WRITE, TYPES, Zigbee, Last Will, Wi-Fi, **Broker** (mới, cờ `0x40`), **Outbound** (mới, cờ `0x80`: `payload_seq` + `payload_crc32` + 16 × 128 B cấu hình slot), **Sub** (cờ `0x0100`), **Headers HTTP** (mới 14/12/2026, cờ `0x0200`, 16 × 96 B), header 16 B mang `deploy_id`, `ver = 3` |
| **Payload** | 16 slot × 512 B, chỉ chứa nội dung template (Pub: template; HTTP: CustomTemplate); không header, không magic, không CRC, không seq |

### 3.1 Dự toán dung lượng

**Rule (8192 B)** [ĐỌC `plc_rule_flash.h`, `splc_flash_define.h`]

| Mục | Byte | Nguồn |
|---|---|---|
| Header bản ghi (seq, rule_count, crc16) | 8 | [ĐỌC] |
| 100 rule × 32 B | 3200 | `MAX_RULES = 100`, `SPLC_RULE_FLASH_RECORD_WIRE_SIZE = 32` |
| FB | 128 | [ĐỌC] |
| PULSE (EXT, chỉ khi có nội dung) | 260 | [ĐỌC] |
| **Tổng tối đa** | **3596 (≈ 44%)** | còn dư ≈ 4,5 KB; cấu hình mặc định (không Pulse) là 3336 B. Sub nay ở Config (14/12/2026 sửa: bản trước còn tính Sub 1408 B vào Rule, tổng 5004 B) |

**Config (8192 B)** [ĐỌC `plc_config_flash.h`; offset đầy đủ ở `SPLC_Flash_Layout_New.md` mục 3.1]

| Mục | Byte | Nguồn |
|---|---|---|
| Header bản ghi (magic `0x4346`, `ver`, `deploy_id`, crc, flags, len) | 16 | [ĐỌC] |
| MB_READ (kèm RS-485) | 640 | [ĐỌC] |
| MB_WRITE | 512 | [ĐỌC] |
| TYPES (1 B/tag × 128) | 128 | [ĐỌC] |
| Zigbee | 64 | [ĐỌC] |
| Last Will | 64 | [ĐỌC] (tùy chọn) |
| Wi-Fi | 114 | [ĐỌC] |
| **Broker** | 192 | [ĐỌC] kích thước ảnh broker; mới ở Config |
| **Outbound** (4 + 4 + 16 × 128) | 2056 | v2.2 |
| **Sub** (8 × 176) | 1408 | [ĐỌC] `SPLC_CONFIG_FLASH_BIT_SUB` `0x0100`; chuyển từ Rule sang Config 10/12/2026 |
| **Headers HTTP** (16 × 96) | 1536 | [ĐỀ XUẤT] mới 14/12/2026, cờ `0x0200` |
| **Tổng tối đa** | **6730 (≈ 82%)** | còn dư 1462 B [SUY LUẬN, cộng từ số đã đọc, chưa đo]. wifi-io không bật Zigbee: 6666 B, còn 1526 B. Bản trước ghi 3786 B vì chưa tính Sub và Headers |

Cấu hình HTTP của từng khối nằm **trong slot Outbound** (`BlockKind = 1`, layout ở `SPLC_LAYOUT_HTTP.md` mục 3) cộng section **Headers** riêng (1.536 B); không có section "HTTP chung". Ước lượng cũ "HTTP chung ≈ 1500 B" không còn cần.

**Payload:** 16 × 512 B = 8192 B, đúng bằng một sector, dư 0. Vì thế mọi siêu dữ liệu (`payload_seq`, `payload_crc32`) đặt ở Config.

## 4. Phương pháp lưu và nhận biết payload

### 4.1 Mô hình slot

- Mỗi slot trên dây có 320 thanh ghi: `+0..+63` (128 B) là cấu hình, `+64..+319` (512 B) là payload.
- Cấu hình của slot k nằm ở Config, section Outbound, byte `8 + 128·k` (128 B). Payload của slot k nằm ở sector Payload, `PAYLOAD_BASE + 512·k`.
- Slot không có nhãn riêng: ý nghĩa của slot k nằm ngay trong `CONTROL_FLAGS` (`+0`) của nó.

### 4.2 Loại khối và độ dài template

| Trường | Vị trí | Ý nghĩa |
|---|---|---|
| Enable | `+0` bit 0 | bật/tắt |
| `BlockKind` | `+0` bit 8..10 (`0x0700`) | 0 = `MQTT_PUB`, 1 = `HTTP_CLIENT`, 2..7 dành riêng [CHỜ XÁC NHẬN] |

Bản trước đề xuất thêm `type` (1 B) và `tmpl_len` (2 B) vào vùng reserved của header. **Thay bằng `BlockKind` trong `CONTROL_FLAGS`** vì bit 8..15 của thanh ghi này đang trống và App đã dùng giá trị đó. Độ dài template của Pub **không lưu**: firmware quét tới byte NUL hoặc tối đa 512 ký tự (template đủ 512 ký tự thì không có NUL) [ĐỌC `splc_mqtt_wire.h`]. Vùng `+17` của header Pub là `tag_decimals` chứ không phải trống [ĐỌC], `+18..+31` là reserved phải bằng 0, nên không còn chỗ cho `type`/`tmpl_len` ở đó.

Url của HTTP (`+24..+63`, 79 ký tự + NUL) nằm trọn trong 128 B Config của slot, không vắt qua ranh `+64` như layout cũ. Payload của slot HTTP chỉ có CustomTemplate (`+64..+319`). Headers không nằm trong slot: chúng ở section Config riêng, cửa sổ thanh ghi `0x3900 + 0x30 × k` [CHỐT 14/12/2026, chủ dự án; chờ App].

### 4.3 Phân loại MQTT/HTTP

- Mỗi slot chỉ có một `BlockKind`, nên **x + y ≤ 16 tự động đúng**.
- Khi khởi động, module MQTT duyệt các slot có `BlockKind = 0`; module HTTP (chưa tồn tại trong firmware) duyệt `BlockKind = 1`.
- Hiện `plc_mqtt.c` giữ **cả 320 thanh ghi của mỗi slot trong RAM** (`s_tel[BLOCKS][320]` và bản nháp `s_tel_draft` cùng cỡ) [ĐỌC]. Với 16 slot mỗi mảng là 10.240 B, hai mảng 20.480 B (thêm 10.240 B so với 8 slot). Headers thêm khoảng 3.072 B (16 × 96 B × 2 bản) [SUY LUẬN, chưa đo]. Phương án thay thế: đọc template trực tiếp từ flash (flash STM32 ánh xạ bộ nhớ) bằng con trỏ để không chép sang RAM [ĐỀ XUẤT, chưa chốt]; việc này đổi cách render và cách kiểm COMMIT.
- Lúc commit vẫn kiểm x + y ≤ 16 và độ dài xấu nhất ≤ 512 để App nhận mã lỗi rõ ràng.

## 5. Deploy và khởi động

### 5.1 Thứ tự ghi một lần Deploy

1. Xoá và ghi sector **Payload** (chỉ khi template đổi; ghi theo khối nhỏ, căn 16 B): `payload_seq` tăng 1, tính `payload_crc32` (CRC-32 của cả 8192 B).
2. Ghi **Rule**; header + CRC của bản ghi ghi **sau cùng**. `seq_num` mới = 1 + max(`seq_num` Rule, `deploy_id` Config hiện có).
3. Ghi **Config**: `deploy_id` = `seq_num` của Rule vừa ghi, mang `payload_seq` và `payload_crc32` mới; header + CRC ghi sau cùng. Config là bản ghi chốt.

Mất điện giữa chừng thì vùng đang ghi có header trống hoặc CRC sai, tức "không hợp lệ", không bao giờ là dữ liệu dở dang được dùng.
Không ghi lại cùng một ô flash hai lần mà chưa xoá (H5 có ECC theo quad-word 16 B) **[CHƯA XÁC MINH với datasheet]**.

### 5.2 Kiểm khi khởi động

| Điều kiện | Kết quả |
|---|---|
| CRC bản ghi Rule sai / trống | Không có rule; mọi dịch vụ phụ thuộc Config bị tắt [SUY LUẬN: Config không thể khớp `deploy_id` khi Rule trống] |
| Rule hợp lệ nhưng Config trống / CRC sai / `deploy_id` ≠ `seq_num` Rule | Mọi section Config về mặc định; Broker, Pub, HTTP và Sub **tắt**; logic rule vẫn chạy [ĐỌC hành vi hiện tại ở `plc_config_flash.h`] |
| Config hợp lệ nhưng CRC-32 của Payload ≠ `payload_crc32` | Broker, Pub, HTTP và Sub tắt; logic rule vẫn chạy [ĐỀ XUẤT: bước CRC-32 là mới] |
| Mất điện giữa bước 1 và 3 (Payload mới, Config cũ) | CRC không khớp nên truyền thông tắt đến lần Deploy sau; chấp nhận như hiện nay (không có bản sao dự phòng) |

Payload không có header riêng, nên liên kết với Rule/Config chỉ qua `payload_crc32` lưu ở Config. `payload_seq = 0` nghĩa là mọi template rỗng, không có Payload để đọc.

## 6. Retain / Retain backup (đổi vai, backup luôn 1 sector) – giữ nguyên hành vi PVD

Gọi N = `RETAIN_NUM`. Vùng Retain có N sector, Retain backup có 1 sector.

### 6.1 Hiện trạng PVD (đọc từ `plc_retain.c`, `stm32h5_pwd.c`, HEAD `a78304a`)

**Người dùng xác nhận: PVD hiện hoạt động đúng, rút nguồn vẫn lưu được.** (Một nghi vấn lỗi PVD trước đó hóa ra do rule lập trình sai, không phải do firmware; mục này vì thế mô tả cơ chế, không phải danh sách lỗi.)

Cơ chế hiện tại (1 sector, 56 trang, 54 trang chính + 2 trang dự phòng PVD): ISR PVD ghi snapshot vào trang trống đầu tiên, kể cả 2 trang dự phòng, không bao giờ xoá, không log. Cấu hình: `PWR_PVDLEVEL_4`, ngắt cả hai cạnh, ưu tiên NVIC 0, ghi qua `sx_flash_write_quiet` rồi đọc lại kiểm CRC + `seq_num`.

Các giới hạn **có thể xảy ra trong tình huống hiếm**, suy từ code (chưa gặp trên phần cứng): `retain_emergency_snapshot()` đẩy việc sang vòng lặp chính khi (1) hết trang trống, (2) vòng lặp chính đang trong thao tác Flash (`s_flash_op_depth != 0`), (4) ghi xong nhưng đọc lại không khớp. Khi đó thay đổi sau lần ghi cuối có thể mất nếu nguồn sụt hết. Các trường hợp 3 (chống dội 5000 ms) và 5 (không có thay đổi) là chủ đích.

Mọi nơi ghi Flash thật hiện có (`plc_rule_flash.c`, `plc_payload_flash.c`) đã bọc `retain_flash_op_begin/end`. **Vùng Config và Cert mới phải bọc tương tự**, nếu không ISR có thể chen vào lúc đang ghi.

Điểm yếu có sẵn của thiết kế 1 sector (ghi trong comment code): từ lúc bắt đầu xoá đến khi ghi xong trang 0, sector không có trang hợp lệ; mất điện đúng lúc đó mất giá trị đã lưu. Đây là lý do chính để đổi vai (§6.2), không phải vì PVD hỏng.

### 6.2 Cơ chế đổi vai

- Trang Retain: 144 B, có `seq_num` tăng dần và CRC-16 mỗi trang (`plc_retain.c`). Mỗi sector 56 trang: 54 trang chính + 2 trang dự phòng PVD (`SPLC_RETAIN_PVD_RESERVE_PAGES`).
- Khi khởi động: quét **tất cả** sector (N Retain + 1 backup), chọn trang hợp lệ có `seq_num` cao nhất. Phía chứa trang đó là phía hoạt động. Vai trò được suy ra, không lưu.
- Phía hoạt động hết trang chính: ghi snapshot (1 trang, `seq_num` tiếp nối) vào trang 0 của phía kia, **xác nhận đọc lại**, rồi mới xoá phía cũ. Từ đó phía kia là phía hoạt động.
- Mỗi phía có trang dự phòng PVD riêng ở cuối sector của nó, kể cả khi phía hoạt động là backup (1 sector).
- Mất điện sau khi ghi snapshot mà trước khi xoá: cả hai phía có trang hợp lệ, `seq_num` cao hơn thắng.
- **Không còn khoảng "không có trang hợp lệ"**: phía cũ chỉ bị xoá khi phía mới đã có snapshot đã xác nhận. Đây là điểm cải thiện so với thiết kế 1 sector.
- Mài mòn: trong một chu kỳ (Retain đầy, rồi backup đầy), mỗi sector, kể cả backup, bị xoá đúng 1 lần.

### 6.3 Nguyên tắc giữ hành vi PVD (không thoái lùi)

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

### 6.4 Kiểm thử cho thiết kế mới

PVD hiện đã đúng, nên bộ test dưới đây là **kiểm hồi quy**: thiết kế đổi vai phải cho kết quả không kém hiện tại.
1. Rút nguồn khi chạy bình thường (còn nhiều trang trống).
2. Rút nguồn khi phía hoạt động chỉ còn trang dự phòng.
3. Rút nguồn đúng lúc đang chuyển vai (ghi snapshot, và lúc xoá phía cũ).
4. Rút nguồn đúng lúc đang Deploy (Rule/Payload/Config).
5. Nguồn chập chờn nhiều lần liên tiếp.

Cần đo: năng lượng/thời gian hold-up so với thời gian ghi một trang (9 quad-word) và thời gian xoá một sector. Nên xuất một chân GPIO khi vào/ra ISR để có số đo thật.

### 6.5 Chưa xác minh

- Thời gian xoá sector H5 và thời gian hold-up của board chưa đo.
- Chưa biết flash H5 có hỗ trợ tạm dừng lệnh xoá để ISR ghi chen vào hay không; thiết kế này **không dựa vào** khả năng đó.
- Số trang mỗi sector (56 = 8192 / 144) và 2 trang dự phòng lấy từ code hiện tại.

## 7. Điều khoản vận hành

- Mọi thay đổi Config, Rule hay Payload đều đi qua Deploy đầy đủ ba vùng.
- Ghi/xoá flash làm CPU đứng (R2): thời gian xoá sector chưa đo, phải bảo đảm watchdog được nuôi hoặc gia hạn trong lúc xoá.

## 8. Điểm mở / cần chốt

Đã đóng: (a) header pub đủ chỗ cho `type` + `tmpl_len`: **thay bằng `BlockKind`** (§4.2); (b) 32 B/rule, Zigbee 64 B, Last Will 64 B đã [ĐỌC]; (c) kích thước header pub và bản đồ thanh ghi: **chốt 10/12/2026**, header 64 thanh ghi = 128 B, 320 thanh ghi/khối, bản đồ V3 (thỏa thuận cũ 304 thanh ghi/khối tại `0x2980`, `0x2D80`, `0x2DE0`, `0x2E00`, `0x2E60` không còn dùng); (d) `deploy_id` Rule ≠ Config: truyền thông tắt, rule vẫn chạy (§5.2) [ĐỌC]; (e) khối Sub: giữ 8 khối riêng trong Rule, 88 thanh ghi mỗi khối = 1408 B [CHỐT 10/12/2026].

1. **Khối HTTP** (14/12/2026): module `plc_http.c` đã chạy với layout cũ [ĐO 11/12/2026]; layout mới (body 512 B, `TagIndices[8]`, Headers section riêng) đã chốt nhưng chưa có code. Còn mở: HTTPS/TLS (giai đoạn 2). Bearer token nằm Flash dạng rõ, Upload ngược khôi phục nguyên vẹn, không che [CHỐT 11/12/2026]. Chi tiết: `SPLC_LAYOUT_HTTP.md`.
2. **Pub dùng slot 8..15 hay giới hạn Pub ≤ 8** (HTTP lấy phần còn lại). Mở 16 slot cần thêm 10.240 B RAM cho `s_tel` + `s_tel_draft` (5.120 B nếu chỉ một ảnh) [ĐỌC kích thước mảng trong `plc_mqtt.c`]. RAM hiện 91.264 B (32,77%) [ĐO].
3. **`s_draft_mask` trong `plc_mqtt.c` là `uint16_t`** và có `_Static_assert(BLOCKS + 1 < 16)` [ĐỌC]: với 16 slot cộng broker và Will không còn đủ bit, phải nâng lên 32 bit. Cũng phải gấp đôi `s_rt` và `s_pulse_tag`.
4. **Scratch của `plc_config_flash.c` chỉ 640 B** (`CFG_SCRATCH_SIZE`) [ĐỌC], nhỏ hơn section Outbound 2056 B: phải đọc/ghi theo từng slot 128 B hoặc tăng scratch.
5. **`payload_crc32`**: CRC-32/ISO-HDLC (cùng đa thức với khối bảo mật) hay CRC-16/MODBUS như các bản ghi khác. Chưa chốt.
6. Thời gian xoá sector và ảnh hưởng của firmware chạy trong bank 2 chưa đo.
7. Khi `RETAIN_NUM > 1`: xoá lười từng sector (đề xuất ở §6.3 P3) hay xoá hết ngay sau khi chuyển vai?
8. Giá trị cuối của `SPLC_RETAIN_PVD_RESERVE_PAGES` (hiện 2) và ngưỡng để chuyển vai sớm (P1).
9. (Đã đóng) Hiện tượng PVD "về 0" do rule lập trình sai, không phải lỗi firmware.
10. Flash firmware: 185.544 B (90,60% của 200 KB), còn 19.256 B; RAM 115.144 B trên 272 KB [ĐO, số do chủ dự án báo 14/12/2026; mục 2 và 4 ở trên còn số RAM và Flash cũ]. Module HTTP đã có; layout mới 14/12/2026 cần ước lượng Flash trước khi cam kết (thêm code Headers, bỏ code Fields và Raw).

## 9. Công việc kéo theo (chưa làm)

- Sửa `splc_flash_define.h`: bỏ A/B Rule/Payload, thêm Config, Retain backup, `SPLC_FLASH_SECURITY_ADDR` và macro ở §2.2; cờ section Config `0x40` (Broker), `0x80` (Outbound) và `0x0200` (Headers HTTP, 14/12/2026), `ver = 3`. Hiện còn `_Static_assert(SPLC_FLASH_RETAIN_SECTORS == 1U)` và công thức `2 × RULE + 2 × PAYLOAD` ở `SPLC_FLASH_DATA_SECTORS` cần gỡ/sửa; các địa chỉ `RULE_TABLE_A/B`, `PAYLOAD_BACKUP` phải bỏ. Sửa linker `FLASH LENGTH` còn `0x32000`.
- Sửa `plc_retain.c`: đổi vai N + 1 sector, chuyển vai sớm theo P1, ghi snapshot trước thao tác Flash dài (P3), quét N + 1 sector ở khởi động.
- Mọi đường ghi Flash mới (Config, Cert) phải bọc `retain_flash_op_begin/end` (§6.1).
- `plc_mqtt.c/.h`: tách Broker khỏi `plc_mqtt_export()`, Pub 8 -> 16 slot (mặt nạ nháp 32 bit), BlockKind, `plc_mqtt_tmpl_export()` 8192 B; `plc_config_flash.c/.h`: hai section mới, ghi/đọc theo slot; `plc_payload_flash.c/.h`: bỏ header, ảnh 8192 B, kiểm CRC-32 theo `payload_crc32`; `plc_rule_flash.c/.h`: bỏ section MQTT (bit 13), giữ Sub và Pulse; `plc_system_clear.c`; `splc_mqtt_wire.h` (hai bản: `services/plc_mqtt/` và bản trong mesh_wf `docs/firmware/`) sang V3; `plc_modbus_cfg.c` (định tuyến các cửa sổ), `plc_mqtt_sub.c`, `plc_mqtt_tls.c` (đổi gốc địa chỉ).
- Body HTTP 512 B (14/12/2026): `splc_http_wire.h` (struct slot mới), `plc_http.c` (Url 79, TagCount, TagIndices, bỏ Fields và Raw, kiểm body xấu nhất ≤ 512), `plc_mqtt.c` (mảng Headers và bản nháp, ghi/đọc/commit/export/import), `plc_modbus_cfg.c` (cửa sổ `0x3900..0x3BFF`: dòng bảng block, nhánh ghi, `_Static_assert`), `plc_config_flash.c` và `splc_flash_define.h` (section Headers, `KNOWN_BITS`, tổng tối đa, `ver`); chép giống hệt sang `mesh_wf/SynaptixSDK/libs/simple_plc/`; test `test/test_http_post.py`, `test/test_mqtt_v3_host.py`; App (`paa_bot`) theo bố cục mới.
- Cập nhật ICD: `SPLC_SPEC_MQTT_001/002/003/004` (đã sang V3 ở bản 10/12/2026) và bản đồ Modbus.
- Test cần đồng bộ: `test/flash_layout_host.c`, `test/test_flash_layout_host.py`, `check_flash_layout.py`; và các test MQTT theo địa chỉ cũ (`test/test_mqtt.py`, `test_mqtt_sub.py`, `test_mqtt_tls.py`, `test_mqtt_8pub_8sub.py`, `test_mqtt_map_host.py`, `mqtt_cid_test.py`) [SUY LUẬN từ tên file; chưa đọc nội dung].
- App (`paa_bot`): giới hạn 16 khối dùng chung; chọn `BlockKind` khi tạo khối; đọc cờ năng lực bit 17 trước khi ghi cấu hình truyền thông [ĐỀ XUẤT]; hiển thị lỗi commit.