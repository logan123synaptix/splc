# SimplePLC — Thiết kế layout Flash (v2.1 + sector bảo mật)

> **Trạng thái (07/12/2026): TÀI LIỆU NỘI BỘ.** Thay thế bản 30/11/2026 (v1, có Rule A/B và Payload backup).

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

Số liệu build gần nhất (do bạn cung cấp, chưa có thư viện crypto): 161.036 B dùng, còn 43.764 B (42,7 KB) tới mốc 200 KB. Dung lượng micro-ecc + ChaCha20-Poly1305 **chưa đo**.

### Mức sử dụng từng vùng

Mỗi vùng dữ liệu cấp phát đúng 1 sector = 8.192 B. Cột "Đang dùng" của Rule và Config là **mức tối đa theo macro** [ĐỌC `splc_flash_define.h`]; bản ghi thực tế trên chip nhỏ hơn nếu rule ít hoặc thiếu section, và **chưa đo trên chip**.

| Vùng | Cấp phát (B) | Đang dùng (B) | Còn thừa (B) | Căn cứ |
|---|--:|--:|--:|---|
| Rule | 8.192 | tối đa 3.336 (40,7%) với cấu hình mặc định; tối đa 6.224 (76,0%) khi bật MQTT + Subscribe + Pulse | ≥ 4.856 (mặc định); ≥ 1.968 (bật đủ) | 8 B header + 100 rule × 32 B + 128 B FB = 3.336; cộng 1.220 (MQTT) + 1.408 (Sub) + 260 (Pulse) = 6.224 |
| Payload | 8.192 | 8.192 (100%) | 0 | 16 slot × 512 B, hết sector theo thiết kế (mục 3) |
| Retain | 8.192 | 8.064 (98,4%) | 128 (1,6%) | 56 trang × 144 B (54 vòng chính + 2 trang ngắt PVD) |
| Retain backup | 8.192 | tối đa 8.064 (98,4%) | 128 | cùng định dạng Retain; hai sector đổi vai nhau nên tại một thời điểm một bên có thể gần trống |
| Cert (MQTT) | 8.192 | chưa đo | chưa đo | chứa 3 chứng chỉ PEM; phụ thuộc chứng chỉ đã nạp, `ST67_CERT_MAX_SIZE` = 3.840 B [ĐỌC macro] |
| Config | 8.192 | tối đa 1.538 (18,8%); 1.424 nếu không có Wi-Fi | ≥ 6.654 (81,2%) | 16 B header + 640 MB + 512 MBW + 128 TYPES + 64 Zigbee + 64 Will + 114 Wi-Fi + 192 Broker = 1.538 |
| **Bảo mật** | 8.192 | 256 (3,1%) | 7.936 (96,9%) | khối 256 B ở đầu sector (mục 4) |
| Firmware | 204.800 (200 KB) | 161.036 (78,6%) | 43.764 (21,4%, khoảng 5,3 sector) | số build do bạn cung cấp, chưa có thư viện crypto |

Nhận xét [SUY LUẬN từ bảng]: chỗ còn dư nhiều là vùng firmware (43.764 B) và sector bảo mật (7.936 B trống); Payload và Retain gần như đầy theo thiết kế. Rule có dư nhưng thu hẹp còn 1.968 B nếu bật đủ MQTT + Subscribe + Pulse.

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

- **Rule:** rule, FB, SUB, PULSE, header khối pub/HTTP, CRC payload, `deploy_id`. Header bản ghi 8 B (seq, rule_count, crc16). Ghi theo đoạn, **header ghi sau cùng** nên mất điện giữa chừng thì bản ghi không hợp lệ [ĐỌC comment header]. Trong code, `rule_num > 1` chỉ hỗ trợ ở test trên máy [ĐỌC].
- **Config:** một bản. Header 16 B, magic `0x4346`, `ver = 1`, cờ section: MB, MBW, TYPES, ZIGBEE, WILL, WIFI. Kích thước tối đa bản ghi 1538 B với mọi section (1424 B không Wi-Fi) [ĐỌC]. Phần broker/HTTP chưa thấy trong danh sách cờ trên [CHƯA XÁC MINH: có thể ở chỗ khác hoặc chưa làm].
- **Payload:** 16 slot × 512 B = đúng 8192 B, mọi siêu dữ liệu để ngoài sector này (xem tài liệu payload).
- **Retain:** 56 trang 144 B mỗi sector, 54 trang vòng chính + 2 trang dành cho ngắt PVD, 32 giá trị [ĐỌC]. Lưu định kỳ 10 phút theo `splcopts.h` của board và chỉ lưu khi giá trị đổi [ĐỌC comment]. Ước lượng tối đa ~2,7 lần xóa/ngày cho một sector; con số 10.000 chu kỳ xóa **chưa đối chiếu datasheet** [CHƯA XÁC MINH]. Với hai sector luân phiên, tải xóa chia đôi cho mỗi sector [SUY LUẬN].
- **Cert:** 1 sector, địa chỉ `Retain backup − 1 sector` [ĐỌC macro].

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

Chi phí: 8 KB, tức 3,1% flash 256 KB; vùng firmware vẫn còn 43.764 B (mục 1). Phương án gộp chung (bỏ Write Protection) tiết kiệm được sector nhưng mất lớp chống phá hoại phần cứng (xem đoạn mật khẩu bên dưới).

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