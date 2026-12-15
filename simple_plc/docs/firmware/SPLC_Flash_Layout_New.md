# SimplePLC — Thiết kế layout Flash (v2.2 + sector bảo mật)

> **Trạng thái (07/12/2026): TÀI LIỆU NỘI BỘ.** Thay thế bản 30/11/2026 (v1, có Rule A/B và Payload backup).

> **Cập nhật 10/12/2026 (layout v2.2: [CHỐT] việc chia Config/Rule/Payload; các chi tiết kỹ thuật nêu ở cuối tài liệu chưa chốt; chưa có code):** vùng *kết nối và cấu hình khối truyền thông* (Broker, 16 slot Outbound Pub/HTTP và Sub) chuyển từ Rule sang Config; Rule chỉ giữ phần logic (rule, FB, Pulse); Payload bỏ header, CRC và seq do Config giữ. Chi tiết ở mục 3.1. Bản này cũng **sửa lỗi cộng** của bản 07/12: dòng Config từng ghi "... + 192 Broker = 1.538", nhưng 1.538 B là tổng *chưa có* Broker (16+640+512+128+64+64+114), và Broker thực tế nằm trong Rule [ĐỌC `plc_rule_flash.h`, `plc_config_flash.h`, `splc_flash_define.h`]. Số liệu firmware cập nhật theo build đo ngày 09–10/12.
> **Cập nhật 15/12/2026 (khối TCP Client, [CHỐT] template 255 ký tự, chủ dự án; App chưa xác nhận; chưa có code):** thêm section Config `TCP_CLIENT` (832 B, cờ `0x0400` đề xuất), Config tối đa 7.562 B, dư 630 B. Vùng thanh ghi `0x3C00..0x3D9F`. Chi tiết `SPLC_LAYOUT_TCP_CLIENT.md`.


## 1. Bản đồ (chip 256 KB, mọi `NUM` = 1)

`FLASH_BASE = 0x08000000`, kích thước `0x40000`, sector 8 KB, hai bank 128 KB (bank 2 bắt đầu `0x08020000`).

| Vùng | Địa chỉ | Sector | Ghi chú |
|---|---|:-:|---|
| Rule | `0x0803E000–0x0803FFFF` | 1 | một bản |
| Payload | `0x0803C000–0x0803DFFF` | 1 | một bản |
| Retain | `0x0803A000–0x0803BFFF` | 1 | nhật ký trang 144 B |
| Retain backup | `0x08038000–0x08039FFF` | 1 | cố định 1 sector |
| Cert (MQTT) | `0x08036000–0x08037FFF` | 1 | cố định 1 sector |
| Config | `0x08034000–0x08035FFF` | 1 | một bản |
| **Bảo mật** | `0x08032000–0x08033FFF` | 1 | **không nằm trong các macro vùng dữ liệu** (mục 4) |
| Firmware | `0x08000000–0x08031FFF` | 25 | 200 KB |

Kiểm số học: 6 sector dữ liệu × 8 KB = 48 KB; + sector bảo mật 8 KB = 56 KB; 256 − 56 = 200 KB.
Mọi sector từ Config trở lên và sector bảo mật đều nằm trong bank 2.

Số liệu build gần nhất [ĐO, phiên 09–10/12/2026, bản đầy đủ có bảo mật]: FLASH 178.828 B (87,32% của 200 KB), còn 25.972 B tới mốc 200 KB; RAM 91.264 B (32,77%). So với số cũ 161.036 B (chưa có crypto) chênh +17.792 B; mức chênh gồm cả micro-ecc + ChaCha20-Poly1305 và mọi thay đổi khác từ đó, nên không tách riêng được phần crypto [SUY LUẬN].

### Mức sử dụng từng vùng

Mỗi vùng dữ liệu cấp phát đúng 1 sector = 8.192 B. Cột "Đang dùng" của Rule và Config là **mức tối đa theo macro** [ĐỌC `splc_flash_define.h`]; bản ghi thực tế trên chip nhỏ hơn nếu rule ít hoặc thiếu section, và **chưa đo trên chip**.

| Vùng | Cấp phát (B) | Đang dùng (B) | Còn thừa (B) | Căn cứ |
|---|--:|--:|--:|---|
| Rule | 8.192 | tối đa 3.336 (40,7%) với cấu hình mặc định; tối đa 3.596 (43,9%) khi bật Pulse | ≥ 4.856 (mặc định); ≥ 4.596 (bật đủ) | 8 B header + 100 rule × 32 B + 128 B FB = 3.336; cộng 260 (Pulse) = 3.596; Sub (1.408 B) rời Rule sang Config theo quyết định 10/12 (mục 3.1). Section MQTT (1.220 B, nay sẽ là 2.244 B nếu giữ lại với 16 slot) rời Rule sang Config (mục 3.1) |
| Payload | 8.192 | 8.192 (100%) | 0 | 16 slot × 512 B, hết sector theo thiết kế; không còn header, CRC-32 và seq nằm ở Config (mục 3.1) |
| Retain | 8.192 | 8.064 (98,4%) | 128 (1,6%) | 56 trang × 144 B (54 vòng chính + 2 trang ngắt PVD) |
| Retain backup | 8.192 | tối đa 8.064 (98,4%) | 128 | cùng định dạng Retain; hai sector đổi vai nhau nên tại một thời điểm một bên có thể gần trống |
| Cert (MQTT) | 8.192 | chưa đo | chưa đo | chứa 3 chứng chỉ PEM; phụ thuộc chứng chỉ đã nạp, `ST67_CERT_MAX_SIZE` = 3.840 B [ĐỌC macro] |
| Config | 8.192 | tối đa 5.194 (63,4%); 5.080 nếu không có Wi-Fi | ≥ 2.998 (36,6%) | 16 B header + 640 MB + 512 MBW + 128 TYPES + 64 Zigbee + 64 Will + 114 Wi-Fi = 1.538 (hiện có); cộng 192 Broker + 2.056 Outbound = 3.786; cộng 1.408 Sub = 5.194 (v2.2) Từ 14/12/2026 thêm Headers 1.536 = 6.730; từ 15/12/2026 đề xuất thêm TCP Client 832 = 7.562 (dư 630 B) |
| **Bảo mật** | 8.192 | 256 (3,1%) | 7.936 (96,9%) | khối 256 B ở đầu sector (mục 4) |
| Firmware | 204.800 (200 KB) | 178.828 (87,3%) | 25.972 (12,7%, khoảng 3,2 sector) | ĐO phiên 09–10/12/2026, bản đầy đủ có bảo mật |

Nhận xét [SUY LUẬN từ bảng]: vùng firmware chỉ còn 25.972 B, sát hơn nhiều so với bản 07/12 (43.764 B), nên HTTP client và 16 slot Outbound phải ước lượng Flash trước khi cam kết. Sector bảo mật trống 7.936 B. Payload và Retain gần như đầy theo thiết kế. Rule và Config đều còn dư lớn sau khi section MQTT rời Rule (Rule ≥ 4.596 B, Config ≥ 2.998 B sau khi Sub chuyển sang Config; từ 14/12 có Headers còn ≥ 1.462 B, từ 15/12 có thêm TCP Client còn ≥ 630 B [ĐỀ XUẤT]).

## 2. Công thức khi đổi số sector

```
S = 8 KB;  R, P, N, C = rule_num, payload_num, retain_num, config_num (× S)
sector dữ liệu = R + P + N + 1 (retain backup) + 1 (cert) + C

Rule        = BASE − R
Payload     = BASE − R − P
Retain      = BASE − R − P − N
Retain bk   = Retain − S
Cert        = Retain bk − S
Config      = Cert − C            (= SPLC_FLASH_DATA_LOW_ADDR)
```

Ràng buộc biên dịch đang có [ĐỌC]: `RETAIN_NUM == 1`; mọi `NUM ≥ 1`; vùng dữ liệu ≤ một bank; mọi vùng căn sector;
`DATA_LOW ≥ FLASH_BASE + BANK_SIZE`; bản ghi Rule/Config tối đa ≤ vùng của nó; `CONFIG_ADDR == DATA_LOW`.

## 3. Nội dung từng vùng

Chi tiết dung lượng và phương pháp lưu payload nằm ở `SPLC_PAYLOAD_STORAGE_DESIGN.md`; ở đây chỉ nhắc điểm liên quan layout.

- **Rule (v2.2):** rule, FB, SUB, PULSE: phần *logic*. Header bản ghi 8 B (seq_num, rule_count + cờ, crc16). `deploy_id` không nằm ở đây: nó nằm ở header Config và bằng `seq_num` của bản ghi Rule [ĐỌC `plc_config_flash.h`]. Ghi theo đoạn, **header ghi sau cùng** nên mất điện giữa chừng thì bản ghi không hợp lệ [ĐỌC comment header]. Trong code, `rule_num > 1` chỉ hỗ trợ ở test trên máy [ĐỌC].
- **Config:** một bản. Header 16 B, magic `0x4346`, `ver = 1` (v2.2: `ver = 2`), cờ section: MB, MBW, TYPES, ZIGBEE, WILL, WIFI (v2.2 thêm BROKER, OUTBOUND, SUB). Kích thước tối đa hiện tại 1.538 B với mọi section (1.424 B không Wi-Fi) [ĐỌC]; v2.2 là 5.194 B. Broker hiện nằm trong Rule vì `plc_mqtt_export()` đóng gói chung với header Pub [ĐỌC `plc_config_flash.h`]; HTTP chưa có định nghĩa trong firmware [ĐỌC: `services/` không có module HTTP].
- **Payload (v2.2):** 16 slot × 512 B = đúng 8192 B, thuần dữ liệu, không header; mọi siêu dữ liệu (seq, CRC-32) để ở Config (mục 3.1; tài liệu payload cũ còn mô tả header 16 B và 8 template, cần cập nhật).
- **Retain:** 56 trang 144 B mỗi sector, 54 trang vòng chính + 2 trang dành cho ngắt PVD, 32 giá trị [ĐỌC]. Lưu định kỳ 10 phút theo `splcopts.h` của board và chỉ lưu khi giá trị đổi [ĐỌC comment]. Ước lượng tối đa ~2,7 lần xóa/ngày cho một sector; con số 10.000 chu kỳ xóa **chưa đối chiếu datasheet** [CHƯA XÁC MINH]. Với hai sector luân phiên, tải xóa chia đôi cho mỗi sector [SUY LUẬN].
- **Cert:** 1 sector, địa chỉ `Retain backup − 1 sector` [ĐỌC macro].

### 3.1 Layout v2.2: chia theo vai trò ([CHỐT] cách chia 10/12/2026; chi tiết kỹ thuật chưa chốt; chưa có code)

**Cập nhật 14/12/2026 (HTTP body 512 B, [CHỐT] chủ dự án, App xác nhận; chưa có code):** Url HTTP (79 ký tự) nằm trọn trong 128 B Config của slot; Headers HTTP ra cửa sổ riêng và lưu ở section Config mới `Headers` (cờ `0x0200`, 1.536 B); `ver` Config tăng 2 lên 3. Chi tiết: `SPLC_LAYOUT_HTTP.md` mục 3.1 và 8. Các số Config bên dưới là số TRƯỚC thay đổi này, cộng 1.536 B khi có Headers.

Nguyên tắc chia [CHỐT theo ý chủ dự án, 10/12/2026]:
- **Config** là cấu hình *kết nối/cổng* của một khối truyền thông (giống role, baudrate, databits của Modbus): Broker, 16 slot Outbound (Pub hoặc HTTP: topic/URL, tag, trigger, chu kỳ...) và Sub (topic nhận). [CHỐT 10/12/2026, theo chủ dự án: Sub chuyển từ Rule sang Config; lý do: App nạp và commit Sub cùng đợt truyền thông `0x38E0`, nên commit truyền thông chỉ chạm Config và Payload.]
- **Rule** là phần *logic*: rule, FB, Pulse. (Quyết định đầu ngày 10/12 để Sub ở Rule vì Sub gắn pin vào tag; đã đảo.)
- **Payload** là template, thuần dữ liệu.

**Rule (tối đa 3.596 B, dư 4.596 B).** Header 8 B | rule_count × 32 B | FB V2 128 B | EXT/PULSE 260 B (chỉ khi Pulse có nội dung). Cờ bit 13 (MQTT) không còn dùng. Bản ghi cũ mang section MQTT phải bị từ chối: khi bit 13 trở thành một phần của `rule_count` thì `count > MAX_RULES` loại nó, đúng cơ chế build `SPLC_MQTT_ENABLE=0` đang dùng [ĐỌC `plc_rule_flash.h`; SUY LUẬN cho việc áp vào v2.2].

**Config (tối đa 5.194 B, dư 2.998 B trước 14/12/2026; sau khi thêm Headers: tối đa 6.730 B, dư 1.462 B [SUY LUẬN, chưa đo]; thêm TCP Client 832 B: tối đa 7.562 B, dư 630 B [ĐỀ XUẤT, 15/12/2026]).** Section xếp theo thứ tự bit, không padding [ĐỌC `plc_config_flash.c`]. Offset dưới đây tính khi có đủ mọi section; thiếu Last Will (chỉ ghi khi có cấu hình) thì mọi section sau nó lùi 64 B.

| Offset | Byte | Section | Cờ | Ghi chú |
|---:|---:|---|:-:|---|
| 0 | 16 | Header | | `deploy_id`, magic `0x4346`, crc, `ver = 2` (3 từ 14/12/2026), flags, len |
| 16 | 640 | MB_READ | `0x01` | có sẵn |
| 656 | 512 | MB_WRITE | `0x02` | có sẵn |
| 1168 | 128 | Kiểu tag | `0x04` | có sẵn |
| 1296 | 64 | Zigbee | `0x08` | có sẵn |
| 1360 | 64 | Last Will | `0x10` | có sẵn, tùy chọn |
| 1424 | 114 | Wi-Fi | `0x20` | có sẵn |
| 1538 | 192 | **Broker** | `0x40` | mới; chứa mật khẩu broker dạng rõ (như trong Rule hiện nay) |
| 1730 | 2.056 | **Outbound** | `0x80` | mới (bảng dưới) |
| 3786 | 1.408 | **Sub** | `0x0100` | mới ở Config (chuyển từ Rule); nội dung giữ như section Sub hiện có; cờ là `uint16` nên còn bit [ĐỌC `plc_config_flash.c`] |
| 5194 | 1.536 | **Headers** | `0x0200` | mới 14/12/2026: 16 × 96 B, slot k là cửa sổ `0x3900 + 0x30·k` (vị trí section trong bản ghi chưa chốt) |
| 6730 | 832 | **TCP Client** | `0x0400` | [ĐỀ XUẤT 15/12/2026, chưa có code]: 2 slot × 400 B (80 thanh ghi cố định + 128 thanh ghi template 255 ký tự); slot k là cửa sổ `0x3C00 + 0xD0·k`, vùng `0x3C00..0x3D9F` [CHỐT vùng địa chỉ, App 15/12/2026]; vị trí section trong bản ghi chưa chốt |

**Section Outbound (2.056 B):** `payload_seq` 4 B | `payload_crc32` 4 B | 16 × 128 B. Slot k chiếm byte `8 + 128·k` của section; 128 B này là đúng 64 thanh ghi `+0..+63` của slot trên dây, loại Pub hay HTTP do `BlockKind` quyết định. `payload_seq = 0` nghĩa là mọi template rỗng, không có Payload để đọc.

**Payload (8.192 B).** Slot k chiếm `512·k .. 512·k + 511` và là vùng `+64..+319` của slot trên dây. Không có header. Tính hợp lệ: CRC-32 của cả 8.192 B phải bằng `payload_crc32` trong Config.

Hệ quả cần biết (14/12/2026): Url của HTTP (`+24..+63`, 79 ký tự) nằm trọn trong 128 B Config của slot, không còn vắt qua ranh `+64`. Payload chỉ chứa CustomTemplate 512 ký tự (`+64..+319`). Headers (95 ký tự + NUL) nằm ở section Headers của Config.

**Thứ tự ghi và kiểm khi khởi động** (giữ nguyên chuỗi hiện có):
1. Payload (chỉ khi template đổi): `payload_seq` tăng 1, tính `payload_crc32`.
2. Rule (header ghi sau cùng), `seq_num` mới = 1 + max(seq_num Rule, `deploy_id` Config hiện có).
3. Config (header ghi sau cùng), `deploy_id = seq_num` của Rule vừa ghi, mang `payload_seq` và `payload_crc32` mới.
4. Khởi động: Rule hợp lệ, rồi Config hợp lệ **và** `deploy_id` khớp, rồi CRC-32 của Payload khớp `payload_crc32`. Sai bước nào thì Broker, Pub, HTTP và Sub bị tắt, logic rule vẫn chạy [ĐỌC hành vi hiện tại ở `plc_config_flash.h`; việc thêm bước CRC-32 Payload là ĐỀ XUẤT].

[CHƯA XÁC MINH] Thứ tự trên giả định ghi một lần (Rule rồi Config, `deploy_id` Config = `seq_num` Rule vừa ghi). App commit truyền thông (`0x38E0`) trước commit Rule Table (`0xA000`). Chưa đọc `plc_persist` và nơi gọi ghi Flash nên chưa biết firmware ghép hai commit thành một lần ghi hay hai lần, và `deploy_id` khớp ra sao ở lần ghi đầu. Sub nằm ở Config không giải quyết điểm này.
5. Mất điện giữa các bước 1 và 3 để Payload mới đi với Config cũ: CRC không khớp nên truyền thông bị tắt đến lần Deploy sau. Cùng mức chấp nhận như hiện nay (không có bản sao dự phòng).

**Không migrate.** Firmware v2.2 từ chối Config `ver = 1` có Pub/Broker nằm ở Rule và Rule còn section MQTT; board lên v2.2 cần Deploy lại. Việc này không liên quan sector bảo mật: firmware không ghi sector đó (mục 4).

## 4. Sector bảo mật `0x08032000–0x08033FFF`

Khối 256 B nằm ở đầu sector, phần còn lại để trống `0xFF` [CHỐT, ICD 15 bản splc].

| Offset | Trường | Kích thước |
|---|---|---|
| `0x00` | `magic` "SPLC" (`0x53504C43`, little-endian) | 4 B |
| `0x04` | `strict_security_enforced` | 1 B |
| `0x05..0x07` | dự trữ, `0x00` | 3 B |
| `0x08` | `device_privkey` | 32 B |
| `0x28` | `device_cert` | 144 B |
| `0xB8` | `pwd_salt_and_hash` (salt 16 + hash 32) | 48 B |
| `0xE8..0xFB` | dự trữ, `0xFF` | 20 B |
| `0xFC..0xFF` | CRC-32/ISO-HDLC (đa thức `0xEDB88320`), little-endian, trên `0x00..0xFB` | 4 B |

### Vì sao dùng riêng một sector, không đặt chung sector Config

Khối 256 B chỉ chiếm 3,1% sector, nên việc dành riêng cả 8 KB là có chủ ý. Lý do:

1. **Xóa flash là xóa cả sector 8 KB.** Config được ghi lại mỗi lần Deploy, một bản, không có bản sao dự phòng [ĐỌC `plc_config_flash.h`]. Nếu khối bảo mật nằm chung sector, mỗi lần Deploy sẽ xóa luôn `device_privkey`, `device_cert` và hash mật khẩu; mất điện giữa lúc xóa là mất danh tính thiết bị, không khôi phục được vì không có bản sao [SUY LUẬN].
2. **Write Protection không áp dụng theo từng byte.** Quy trình xưởng bật Write Protection cho khối này. Nếu chung sector với Config thì chỉ còn hai lựa chọn: bảo vệ cả sector (Deploy không ghi được Config nữa), hoặc không bảo vệ (khối bảo mật mất lớp chống ghi/xóa). Tách riêng thì khóa được khối bảo mật mà Config vẫn ghi bình thường [SUY LUẬN]. Độ mịn của Write Protection trên H523 (từng sector 8 KB hay nhóm lớn hơn) **chưa xác minh**, xem mục 5.4; nếu nhóm lớn hơn 1 sector thì phải kiểm lại sector nào đi cùng sector bảo mật.
3. **Không có đường mã nào chạm tới.** Sector này không nằm trong các macro vùng dữ liệu (`SPLC_FLASH_DATA_LOW_ADDR` dừng ở Config [ĐỌC macro]), nên mã xóa/ghi của Rule, Config, `FACTORY_RESET` và Deploy không có địa chỉ để đụng vào. Firmware không bao giờ xóa hoặc ghi sector này [CHỐT; chưa có code].
4. **Thời điểm ghi khác nhau.** Khối bảo mật ghi một lần ở xưởng khi chip `Open`; Config ghi nhiều lần ngoài hiện trường. Hai chu kỳ sống này không nên chung một đơn vị xóa.

Chi phí: 8 KB, tức 3,1% flash 256 KB; vùng firmware còn 25.972 B (mục 1). Phương án gộp chung (bỏ Write Protection) tiết kiệm được sector nhưng mất lớp chống phá hoại phần cứng (xem đoạn mật khẩu bên dưới).

**Lưu ý: Write Protection chống ghi/xóa, không chống đọc.** [ĐO 07/12/2026] Trên board dev ở `PRODUCT_STATE` 0x72 (Closed), đọc cả flash qua USB DFU (vào bằng giữ PA0 7 giây) được: 161.008 B đầu trùng khít file build, 0 byte khác. Write Protection chưa bật trên board đo, và chưa kiểm riêng nội dung sector bảo mật. Vì vậy Closed và Write Protection bảo vệ khối này khỏi bị ghi/xóa; việc chống đọc `device_privkey` qua DFU **chưa được chứng minh**.

Hành vi lúc khởi động [CHỐT]:
- Toàn 256 B là `0xFF`: chưa nạp xưởng, Modbus thường chạy.
- Khác `0xFF` nhưng sai `magic` hoặc sai CRC: Fail-Safe, từ chối Modbus plaintext; engine và MQTT vẫn chạy.
- Hợp lệ: áp cờ `strict_security_enforced`.

Quy trình xưởng [CHỐT]: nạp firmware (chip `Open`) → ghi khối 256 B → **đọc lại kiểm CRC** → bật Write Protection → FAT → Debug Authentication và `PRODUCT_STATE` sang Closed/Locked.

Firmware **không bao giờ xóa hoặc ghi** sector này. `FACTORY_RESET` và các luồng Deploy không đụng tới [SUY LUẬN từ thiết kế; chưa có code].

Mật khẩu PLC (giai đoạn 2): **chưa chốt**. Hướng đang nghiêng: nạp cố định vào `0xB8..0xE7` ở xưởng. Hệ quả: lệnh con `0x10` và `0x12` trả `0x06` vĩnh viễn, mật khẩu lộ không thu hồi được. Phương án thay thế (ghi nối đuôi vào vùng trắng của sector, bỏ Write Protection) làm mất lớp chống phá hoại phần cứng. Chưa hỏi team App.

## 5. Việc còn lại và điểm cần lưu ý

1. Thêm vào `splc_flash_define.h`: `SPLC_FLASH_SECURITY_ADDR` (= `Config − 1 sector`) và `_Static_assert` firmware kết thúc ≤ địa chỉ đó; sửa linker `FLASH LENGTH` còn `0x32000`. Sửa comment 208 KB.
2. Cập nhật hoặc bỏ `check_flash_layout.py` theo layout mới.
3. **Board đã nạp xưởng không erase full chip được** nếu sector bảo mật đã Write Protection: nhiều khả năng phải hạ `PRODUCT_STATE`, việc này xóa sector và mất khóa thiết bị [SUY LUẬN, chưa kiểm]. Quy tắc "erase full chip trước khi nạp layout mới" chỉ áp dụng cho board dev. Cần quy trình cập nhật firmware riêng cho board đã khóa (không đụng sector bảo mật).
4. Kiểm datasheet/RM0481 STM32H523:
   - Write Protection (WRP) có theo từng sector 8 KB không, và có áp dụng cho bank 2 không;
   - quy trình `PRODUCT_STATE`, Debug Authentication, regression xóa gì;
   - độ bền xóa/ghi để chốt tính toán Retain.
5. Firmware 200 KB đã vượt bank 1 (128 KB). Ghi/xóa bank 2 khi code chạy từ bank 2 có thể làm CPU đứng; cần đo, liên quan rủi ro trong `SPLC_Watchdog_Design.md` [CHƯA XÁC MINH].
6. `st67_cert_store.c` và `splc_wifi_store.c` (mesh_wf): chưa đọc lại ở bản này; cần kiểm địa chỉ theo mốc mới và việc xóa file Wi-Fi store cũ.
7. Chưa chốt: mật khẩu PLC giai đoạn 2 (mục 4).
8. **Việc của layout v2.2** (mục 3.1): đổi `splc_flash_define.h` (hằng số mới, `SPLC_RULE_FLASH_RECORD_MAX_SIZE`, `SPLC_CONFIG_FLASH_*`, cờ `0x40`, `0x80` và `0x0100`, `ver = 2`); `plc_mqtt` tách Broker khỏi `plc_mqtt_export()` và mở Pub lên 16 slot; `plc_config_flash` thêm ba section (Broker, Outbound, Sub); `plc_payload_flash` bỏ header, ảnh 8.192 B; `plc_rule_flash` bỏ section MQTT và Sub, cập nhật các `_Static_assert`. Đã đọc `plc_mqtt.h`, phần export/import và mảng trạng thái của `plc_mqtt.c`, `plc_config_flash.h/.c`, `plc_payload_flash.h`, `plc_rule_flash.h` (10/12/2026) [ĐỌC]; điểm chạm: (a) `s_tel` và `s_tel_draft` mỗi mảng `[BLOCKS][320]` uint16: 5.120 B ở 8 slot, 10.240 B ở 16 slot, tức thêm 10.240 B RAM nếu giữ cả bản nháp; (b) `s_draft_mask` là `uint16_t` với `_Static_assert(BLOCKS + 1 < 16)`: 16 slot cộng broker và Will không đủ bit, phải nâng lên 32 bit; `s_rt` và `s_pulse_tag` cũng gấp đôi; (c) `CFG_SCRATCH_SIZE` của `plc_config_flash.c` chỉ 640 B, nhỏ hơn section Outbound 2.056 B và section Sub 1.408 B: phải đọc/ghi theo từng slot 128 B hoặc tăng scratch; (d) `plc_mqtt_export()` hiện trả 1.216 B (8 × 128 B header + 192 B broker) cần tách; `plc_mqtt_tmpl_export()` 4.096 B lên 8.192 B; (e) `plc_system_clear.c` (5 chỗ dùng) và `plc_rule_flash.c` (19 chỗ dùng) phải sửa. Chưa đọc `plc_modbus_cfg.c` (định tuyến cửa sổ), `plc_mqtt_sub.c`, `plc_mqtt_tls.c` nên chưa ước lượng phần đổi bản đồ thanh ghi V3 [CHƯA XÁC MINH].
9. **Tài liệu và test cần đồng bộ:** `SPLC_PAYLOAD_STORAGE_DESIGN.md` và các ICD `SPLC_SPEC_MQTT_001/002/003/004` đã được cập nhật sang V3 và v2.2 ngày 10/12/2026 (`docs/SPLC_Flash_Layout_Design.md` bản cũ sẽ bị xóa, không cập nhật). Còn lại: `test/flash_layout_host.c`, `test/test_flash_layout_host.py`, `check_flash_layout.py` [ĐỌC: các file tồn tại; chưa đọc nội dung]; và các test MQTT theo địa chỉ cũ `test/test_mqtt.py`, `test_mqtt_sub.py`, `test_mqtt_tls.py`, `test_mqtt_8pub_8sub.py`, `test_mqtt_map_host.py`, `mqtt_cid_test.py` [SUY LUẬN từ tên file; chưa đọc nội dung]. Bản đồ thanh ghi tương ứng nằm ở `SPLC_REGISTER_SYSTEM_FIRMWARE.md`.
10. Chưa chốt: dùng CRC-32/ISO-HDLC cho `payload_crc32` (cùng đa thức với khối bảo mật) hay CRC-16/MODBUS như các bản ghi khác; Pub được dùng slot 8..15 hay giới hạn Pub ≤ 8; Sub ở Config [CHỐT 10/12, đảo quyết định "Sub ở Rule" cùng ngày] đã kiểm lại khi `TCP_CLIENT` vào ngày 15/12/2026: Config tối đa 6.730 B (có Headers) + 832 B TCP Client = 7.562 B, dư 630 B (mục 3.1, `SPLC_LAYOUT_TCP_CLIENT.md`).
11. **Khối TCP Client (15/12/2026, [CHỐT] template 255 ký tự, chủ dự án; chờ App xác nhận; chưa có code):** thêm section Config mới `TCP_CLIENT` (cờ `0x0400` [ĐỀ XUẤT]), 2 slot × 416 B = 832 B; cập nhật `SPLC_CONFIG_FLASH_KNOWN_BITS`, `SPLC_CONFIG_FLASH_RECORD_MAX_SIZE` (6.730 → 7.562 B khi bật hết) và `_Static_assert` bản ghi ≤ `SPLC_FLASH_CONFIG_SIZE`; `ver` Config xem lại cùng đợt V4. Template TCP nằm trong Config, không dùng slot Payload. Chi tiết: `SPLC_LAYOUT_TCP_CLIENT.md`.