# SimplePLC — Thiết kế layout Flash mới (Rule / Payload / Retain)

> **Trạng thái (30/11/2026): THIẾT KẾ. Chưa có code, chưa build ARM, chưa chạy board.**
> Tài liệu này mô tả đích đến. Mọi địa chỉ trong bảng là **tính từ công thức** cho chip 256 KB
> (STM32H523, sector 8 KB), chưa kiểm trên board. Mục 9 liệt kê phần chưa xác minh.
> Nguồn đã đọc: `splc` HEAD `1c3ba1d` (`splc_flash_define.h`, `plc_rule_flash.h/.c`,
> `plc_retain.c`, `sx_flash.h`), `mesh_wf` HEAD `4576759` (`splc_wifi_store.c`,
> `st67_cert_store.c`).

## 1. Mục tiêu

1. Tách vùng **payload** (MQTT pub, MQTT sub, HTTP) khỏi bản ghi rule, để bản ghi rule không
   phải nhúng 960 B MQTT + 768 + 768 B EXT và có chỗ cho Wi-Fi.
2. Đưa **Wi-Fi** vào vùng rule + config (bỏ sector Wi-Fi store riêng).
3. Cấu hình được **số sector của từng vùng** bằng hằng số, để đổi sang chip lớn hơn chỉ phải
   sửa hằng, không sửa logic.
4. Mốc địa chỉ là **cuối flash**, các vùng tính xuống dưới, nên đổi số sector không làm dịch
   vùng ở trên.

## 2. Quyết định đã chốt (với người dùng)

| # | Quyết định |
|---|---|
| D1 | Có 4 vùng dữ liệu SimplePLC: **Rule+config**, **Payload**, mỗi vùng có **một bản backup** cùng kích thước; cộng **Retain**. |
| D2 | Số sector bằng hằng: `rule_num`, `payload_num`, `retain_num`. **Có bao nhiêu `num` thì có bấy nhiêu sector backup** (2 sector rule → 2 sector rule backup). |
| D3 | `DATA_BASE` = **địa chỉ cuối flash** (một byte sau sector cuối). Các vùng tính xuống dưới. |
| D4 | Thứ tự từ cuối chip xuống: Rule A, Rule B (backup A), Payload, Payload backup, Retain, kho chứng chỉ MQTT. |
| D5 | **Wi-Fi nằm trong vùng rule + config.** Board cũ **không** tự chuyển Wi-Fi từ sector cũ; bạn Deploy lại để nhập Wi-Fi. |
| D6 | **Bỏ migration Retain.** Trước khi nạp firmware mới, **erase full chip**. |
| D7 | Retain chỉ ghi vào **1 sector** (nhật ký trang 144 B, đã có). Board này đặt `retain_num = 1`. Chu kỳ lưu định kỳ: **10 phút** (nay là 5 phút). |
| D8 | Payload MQTT pub, MQTT sub, HTTP **dùng chung một vùng**; App có công tắc chọn MQTT hoặc HTTP, tại một thời điểm chỉ một. |
| D9 | Payload có **CRC riêng**; không có trường `kind`, không có `seq_num`. Ghi dở thì payload không hợp lệ: MQTT/HTTP tắt, rule vẫn chạy. |
| D10 | Kho chứng chỉ MQTT giữ **1 sector cố định**, nằm ngay dưới vùng Retain. Không đưa vào cấu hình `num`. |
| D11 | Sector Wi-Fi store cũ **bỏ trống** sau khi Wi-Fi vào vùng rule; không đưa vào cấu hình. |

## 3. Sơ đồ (chip 256 KB, cấu hình mặc định `rule=1, payload=1, retain=1`)

`FLASH_BASE = 0x08000000`, kích thước 0x40000, `DATA_BASE = 0x08040000`.

```
Vị trí        Địa chỉ đầu   Vai trò                    Nội dung
------------  ------------  -------------------------  --------------------------------------------
DATA_BASE     0x08040000    (mốc: một byte sau sector cuối chip, không phải sector)
DATA_BASE-1   0x0803E000    Rule A (chạy)              Rule, FB, config, Wi-Fi
DATA_BASE-2   0x0803C000    Rule B (backup của A)      Bản sao của Rule A
DATA_BASE-3   0x0803A000    Payload (chạy)             Payload MQTT pub/sub hoặc HTTP
DATA_BASE-4   0x08038000    Payload backup             Bản sao của Payload
DATA_BASE-5   0x08036000    Retain                     Nhật ký trang 144 B, 32 giá trị Retain
DATA_BASE-6   0x08034000    Kho chứng chỉ MQTT         Chứng chỉ TLS (1 sector)
DATA_BASE-7   0x08032000    Sector thừa (cũ: Wi-Fi)    Bỏ trống sau khi Wi-Fi vào Rule A
...           0x08000000    Firmware                   .text + .data, phải nằm dưới kho chứng chỉ
```

So với firmware hiện tại (`DATA_BASE = END − 40 KB`):

| Vùng | Địa chỉ hiện tại | Địa chỉ mới | Ghi chú |
|---|---|---|---|
| Rule A | `0x0803E000` | `0x0803E000` | không đổi |
| Rule B | `0x0803C000` | `0x0803C000` | không đổi |
| Retain +0 | `0x08036000` | `0x08036000` | không đổi (khớp dump trong `handoff.md` mục 102) |
| Retain +1, +2 | `0x08038000`, `0x0803A000` | — | trở thành Payload backup và Payload |
| Kho chứng chỉ | `0x08034000` | `0x08034000` | không đổi với cấu hình 1/1/1 |
| Wi-Fi store | `0x08032000` | — | bỏ trống sau giai đoạn C |

## 4. Công thức khi đổi số sector (S = 8 KB)

```
Tổng sector vùng dữ liệu = 2 x rule_num + 2 x payload_num + retain_num
DATA_BASE   = SPLC_FLASH_END_ADDR

Rule A      : [DATA_BASE - rule_num x S ,                      DATA_BASE)
Rule B      : [DATA_BASE - 2 x rule_num x S ,                  Rule A đầu)
Payload     : [Rule B đầu - payload_num x S ,                  Rule B đầu)
Payload bk  : [Payload đầu - payload_num x S ,                 Payload đầu)
Retain      : [Payload bk đầu - retain_num x S ,               Payload bk đầu)
Kho cert    : 1 sector ngay dưới Retain
```

Tên hằng đề xuất (theo cách gọi của người dùng): `SPLC_FLASH_STORE_RULE_NUM`,
`SPLC_FLASH_STORE_PAYLOAD_NUM`, `SPLC_FLASH_STORE_RETAIN_NUM`. Giữ nguyên các tên địa chỉ đang
được `plc_rule_flash.c` dùng (`SPLC_FLASH_RULE_TABLE_A_ADDR`, `_B_ADDR`, `_SIZE`) để giảm số
chỗ phải sửa; thêm `SPLC_FLASH_PAYLOAD_ADDR`, `SPLC_FLASH_PAYLOAD_BK_ADDR`,
`SPLC_FLASH_RETAIN_BASE_ADDR` (giữ tên), `SPLC_FLASH_CERT_ADDR`.

Ràng buộc biên dịch (`_Static_assert`) cần có:
- Mọi sector dữ liệu (kể cả kho chứng chỉ) nằm trong **bank 2** (mã chạy từ bank 1 khi bank 2 bị xoá). Hằng hiện có: `SPLC_FLASH_BANK_SIZE`.
- Địa chỉ căn 8 KB; tổng sector không vượt nửa chip.
- Kích thước tối đa của bản ghi rule và payload ≤ `num x 8 KB`.

## 5. Quy tắc từng vùng

### 5.1 Rule A / Rule B (rule + config + Wi-Fi)

- Cơ chế A/B giữ nguyên: Rule A là bản chạy, Rule B là bản backup luôn đồng bộ với bản tốt
  gần nhất (xem `plc_rule_flash.h`). Ghi: chép A → B, xoá và ghi A, đọc lại kiểm CRC và
  `seq_num`, nếu đúng thì đồng bộ lại B = A; nếu sai thì chép B → A.
- **Nội dung mới:** rule, FB, config (broker, HTTP...), Wi-Fi, các mục MB/TYPES/SUB/MBW/ZIGBEE/WILL
  hiện có. **Bỏ** mục MQTT 960 B và EXT (768 + 768 + 256 B) khỏi bản ghi; chúng chuyển sang vùng
  Payload. Header bản ghi sẽ được thiết kế lại (giai đoạn C; hiện `rule_count` chỉ còn 7 bit
  số đếm, các bit 15..7 là cờ).
- **Ghi và chép theo đoạn:** để `rule_num` > 1 không đòi RAM tỉ lệ, ghi/chép/kiểm CRC theo từng
  đoạn 256 B (bội số của 16 B, theo `sx_flash_write`), CRC tính dồn. Phần thân ghi trước, header
  có CRC ghi **sau cùng**: mất điện giữa chừng thì header còn trống và bản ghi bị coi là không
  hợp lệ. (Suy luận từ cách Flash hoạt động, chưa thử trên board.)

### 5.2 Payload / Payload backup

- Một vùng dùng chung cho MQTT pub, MQTT sub và HTTP (D8). Theo ý người dùng: 8 khối pub x 512 B
  và 8 khối sub x 480 B = 7936 B, cộng khoảng 256 B cho header + CRC, vừa 1 sector.
- Có CRC riêng, không có `seq_num` và không có trường `kind` (cờ bật/tắt ở vùng rule cho biết
  tính năng nào dùng) (D9).
- **Đề xuất (chưa chốt):** cơ chế như Rule A/B. Lúc khởi động: payload chính hợp lệ thì dùng;
  nếu không thì dùng bản backup và chép lại sang bản chính; cả hai không hợp lệ thì MQTT/HTTP tắt
  và rule vẫn chạy.
- **Đề xuất thứ tự Deploy:** ghi Payload trước, ghi Rule + config sau. Nếu mất điện giữa chừng,
  trạng thái cũ của rule còn nguyên (suy luận, chưa chốt).
- `payload_num` > 1: payload là khối dữ liệu liền kề, dùng cùng cơ chế ghi và chép theo đoạn
  như mục 5.1.

### 5.3 Retain

- Định dạng và hành vi **không đổi**: nhật ký trang 144 B, 56 trang/sector (54 trang vòng
  chính, 2 trang dự trữ cho PVD), 32 giá trị.
- **Bỏ** `retain_migrate_legacy()`, `retain_scan_legacy()`, cờ `s_migration_pending` và các định
  nghĩa định dạng cũ (bản ghi 208 B) khỏi `plc_retain.c/.h` và `splc_flash_define.h`. Hệ quả
  chấp nhận: firmware mới không đọc được Retain định dạng cũ; vì đã erase full chip nên không
  phát sinh.
- **Hết sector thì xoay vòng (đã có trong code, giữ nguyên):** `retain_write_record()` ghi trang
  theo thứ tự tăng dần. Khi vòng chính dùng hết trang 0..53 (`SPLC_RETAIN_MAIN_PAGES`), nó xoá
  sector, lấy giá trị hiện tại từ RAM (các tag Retain) ghi vào trang 0 rồi tiếp tục. Trang 54..55
  chỉ dành cho ngắt PVD (ngắt không bao giờ xoá). Giới hạn đã biết (comment trong `plc_retain.c`):
  từ lúc bắt đầu xoá đến khi trang 0 ghi xong thì sector không có trang hợp lệ, mất điện đúng
  lúc đó thì mất giá trị đã lưu. Việc nén này làm lười (khoảng 1 lần trên 54 lần lưu).
- **Chu kỳ lưu định kỳ: 10 phút.** Hằng `RETAIN_SNAPSHOT_PERIOD_MS` hiện mặc định 5 phút trong
  `config/splc_opt.h` (dòng 139, có `#ifndef`), board mesh_wf chưa ghi đè. Đặt
  `(10U * 60U * 1000U)` trong `splcopts.h` của board này; mặc định thư viện giữ nguyên. Chỉ lưu
  khi giá trị đổi. Tính từ giả thiết (chưa đối chiếu datasheet): đổi mỗi chu kỳ thì tối đa 144 lần
  lưu/ngày, tương đương khoảng 2,7 lần xoá/ngày (54 trang/lần xoá), nửa so với 5 phút.
- `retain_num = 1` cho board này (hằng đặt trong `splcopts.h`). Giá trị > 1 chưa có cách dùng thêm
  sector; cho đến khi cần chip khác, đặt `_Static_assert(retain_num == 1)`.

### 5.4 Kho chứng chỉ MQTT

- 1 sector cố định ngay dưới Retain, tự dời theo tổng sector. Không nằm trong cấu hình `num`.
- Địa chỉ hiện tính bằng `DATA_BASE − 1 sector` (`st67_cert_store.c` dòng 24); với `DATA_BASE`
  mới phải tính lại bằng địa chỉ đầu vùng Retain trừ 1 sector, nếu không sẽ rơi đúng vào Rule A.

### 5.5 Sector Wi-Fi cũ

- `splc_wifi_store.c` (mesh_wf) đang ghi Wi-Fi vào `DATA_BASE − 2 sector` cũ (= `0x08032000`).
  **Giữ file này hoạt động cho đến khi** Wi-Fi nằm trong vùng rule đã chạy được và có log board;
  sau đó mới xoá file và để sector trống. Trong giai đoạn A/B, địa chỉ trong file này phải sửa
  theo mốc `DATA_BASE` mới để board vẫn lưu Wi-Fi đúng chỗ.

## 6. Việc phải sửa (danh sách từ grep, splc 1c3ba1d và mesh_wf 4576759)

| File | Việc |
|---|---|
| `splc/simple_plc/platforms/stm32/stm32h5/flash_define/splc_flash_define.h` | Hằng `num`, mốc `DATA_BASE` = cuối flash, địa chỉ các vùng, assert; bỏ `RETAIN_SECTOR_COUNT = 3`, `RESERVED_SECTORS`, `RESERVED_SIZE`, định nghĩa bản ghi Retain cũ; đổi ngữ nghĩa macro ghi đè `SPLC_FLASH_DATA_ADDR` (nay là địa chỉ cuối) |
| `splc/simple_plc/services/plc_retain/plc_retain.c`, `.h` | Bỏ migration và quét định dạng cũ (dòng 388, 520 và các hàm liên quan); dòng 220 dùng `retain_num` |
| `splc/simple_plc/services/plc_rule_flash/plc_rule_flash.c`, `.h` | Ghi/chép/kiểm CRC theo đoạn; dòng 359, 367, 715 dùng kích thước vùng theo `rule_num`; bỏ `_Static_assert` bản ghi ≤ 1 sector (dòng 553 của flash_define) |
| `splc/simple_plc/config/splc_opt.h` | Sửa comment dòng 74 (`END − 40 KB`) |
| `mesh_wf/SynaptixSDK/ports/splc_port/splcopts.h` | Đặt `retain_num = 1`, `rule_num = 1`, `payload_num = 1` và `RETAIN_SNAPSHOT_PERIOD_MS = 10 phút` cho board này |
| `splc/simple_plc/docs/architecture.md` | Sửa dòng 203 (`DATA_BASE = END − 40 KB`) |
| `mesh_wf/SynaptixSDK/components/st67/st67_cert_store.c` | Tính lại `ST67_CERT_BASE_ADDR` theo mốc mới |
| `mesh_wf/SynaptixSDK/ports/splc_port/splc_wifi_store.c` | Tạm sửa địa chỉ; xoá ở giai đoạn C sau khi có log board |
| Linker script (`STM32H523xx_FLASH.ld`) | Kiểm `FLASH LENGTH` khớp tổng sector dành cho dữ liệu |

## 7. Kế hoạch theo giai đoạn

| GĐ | Nội dung | Điều kiện hoàn thành |
|---|---|---|
| A | `splc_flash_define.h`, bỏ migration trong `plc_retain.c/.h`, sửa comment/docs, sửa `st67_cert_store.c` và `splc_wifi_store.c` theo mốc mới | Biên dịch PC bằng gcc (nếu có test host); bạn biên dịch ARM và đối chiếu `check_flash_layout.py` |
| B | `plc_rule_flash.c` ghi/chép/kiểm CRC theo đoạn, hỗ trợ `rule_num` > 1 | Test host cho mất điện giả lập; log board cho `rule_num = 1` |
| C | Thiết kế lại header bản ghi, Wi-Fi vào vùng rule, vùng Payload, bản đồ địa chỉ Modbus, đổi ICD và codec App; sau đó xoá `splc_wifi_store.c` | Bản đồ Modbus được người dùng duyệt **trước khi** sửa code; log board |

## 8. Hệ quả và lưu ý vận hành

- **Erase full chip** trước khi nạp firmware có layout mới (D6). Sau đó Deploy lại rule, config,
  Wi-Fi và payload từ App.
- Đổi các hằng `num` trên một board đã chạy sẽ dịch địa chỉ; coi chúng là cố định theo từng sản
  phẩm.
- Hạ về firmware cũ cần erase full chip và Deploy lại.
- Kho chứng chỉ dời theo tổng sector khi đổi `num`; chip mới cần nạp lại chứng chỉ.

## 9. Chưa xác minh / câu hỏi mở

Đây là danh sách để không ghi nhầm là "đã chạy được":

- Chưa biên dịch ARM; chưa có log board cho bất kỳ phần nào của tài liệu này.
- Tổng RAM và kích thước firmware sau khi payload 512 B và hàng đợi publish lớn hơn (heap
  FreeRTOS 32 KB); giới hạn độ dài publish của module ST67.
- "512 B" là độ dài mẫu cấu hình hay chuỗi JSON sau khi chèn giá trị; sub có thực sự cần
  480 B payload.
- Cú pháp chèn giá trị của mẫu payload và việc liên kết mẫu với chân tag; code HTTP có trong
  firmware hay chưa và cấu trúc khối HTTP.
- `st67_cert_store.c` có kiểm firmware không đè lên kho chứng chỉ như `splc_wifi_store.c` hay không.
- Cách dùng `retain_num` > 1 (xem 5.3); không cần cho board này.
- Số lần xoá/ngày ở 5.3 là ước tính từ giả thiết, chưa đối chiếu độ bền ghi/xoá trong datasheet.
- Cách App/Studio gửi Wi-Fi vào vùng rule (qua thanh ghi nào) và cách phía host (`splc_wifi_port`)
  nạp từ đó.
- Bản đồ địa chỉ Modbus cho payload (~3968 thanh ghi, FC03 tối đa 125 thanh ghi/lần nên App
  đọc/ghi theo đoạn); đổi ICD `SPLC-SPEC-MQTT-001` và codec App (paa_bot đang giới hạn
  `MqttMaxBlocks = 4`, `MqttSubscribeMaxBlocks = 2`); `splc_mqtt_wire.h` (cả bản
  `docs/firmware/splc_mqtt_wire.h`, hai bản phải giống nhau) vẫn đang ở kích thước cũ.
- Hai lỗi định dạng nhỏ trong `SPLC_Net_Recovery_Design.md` (dòng Q3 lệch dấu in đậm, mục 10
  thiếu dòng trống phía trên) chưa sửa.