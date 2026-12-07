# Thiết kế firmware cho lớp bảo mật đường truyền (SPLC-SPEC-SECURITY-001 v2.0)

Bản trao đổi giữa Firmware và App. Cập nhật: 07/12/2026.
Trạng thái: các điểm chính đã thống nhất (mục 3). Mật khẩu PLC giai đoạn 2 **chưa chốt**. **Chưa có dòng code nào được viết cho phần này**; mọi con số hiệu năng và dung lượng dưới đây là ước lượng hoặc tính toán, chưa đo trên thiết bị.

## 1. Phạm vi

- Thiết bị: STM32H523CCU6 (flash 256 KB). Firmware chạy vòng lặp đơn, không dùng RTOS.
- Lớp bảo mật bọc trước bộ parser Modbus hiện có, qua FC 0x64, đúng như ICD v2.0.
- Áp dụng cho các kênh có trong ICD. Modbus TCP của firmware chỉ phục vụ **1 client** tại một thời điểm, nên chỉ có một phiên bảo mật cùng lúc trên kênh này.
- Giai đoạn 1: chưa làm lệnh mật khẩu PLC (SubCmd 0x10..0x12). Làm ở giai đoạn 2.

## 2. Ràng buộc phần cứng

H523 là bản không crypto của dòng H5 (khác H533).

| Khối | Có trên H523 | Cách dùng |
| --- | --- | --- |
| TRNG | Có | Phần cứng: mcu\_salt, khóa tạm ECDH |
| HASH (SHA-2) | Có | Phần cứng: SHA-256, HMAC, HKDF, PBKDF2 (giai đoạn 2) |
| AES | Không | Không dùng |
| PKA | Chỉ bản giới hạn (ECDSA), không có ECDH | Không dùng; coi như không có |

Hệ quả: ECDH P-256, ECDSA ký và ChaCha20-Poly1305 làm bằng phần mềm (micro-ecc cho P-256). Bản ICD 15 phía App đối chiếu ngày 07/12/2026 vẫn ghi PKA và RDP2; cần cập nhật theo mục 3 và mục 10.

## 3. Các điểm đã thống nhất

| # | Nội dung |
| :-: | :-- |
| 1 | Hướng crypto như mục 2. |
| 2 | Timeout phía App: **2 500 ms** cho handshake (SubFC 0x01), **450 ms** cho gói dữ liệu (SubFC 0x03). Firmware tính đồng bộ và trả `HandshakeResp` trong cửa sổ này, không trả mã Crypto Busy `0x02`. |
| 3 | **Lựa chọn A (App chốt):** `SecureDataFrame` qua Modbus TCP có ciphertext **N ≤ 216 B**, giống RS-485/USB-CDC. Khung Modbus TCP lớn nhất là **257 B** (9 + 16 + 216 + 16, tính từ ICD). Qua kênh bảo mật, một lần đọc tối đa **105 thanh ghi** (tính, chưa thử trên thiết bị). Không làm phân mảnh (mục 5.1 của tài liệu giới hạn khung), không nới bộ đệm. App kiểm giới hạn này ở đầu App; firmware cũng kiểm ở đầu MCU (mục 5). |
| 4 | Bộ đếm gói: MCU chấp nhận khi `packet_counter >=` giá trị mong đợi và tag Poly1305 hợp lệ, rồi đặt giá trị mong đợi = `packet_counter + 1`. |
| 5 | `vendor_token` = 8 byte đầu của HMAC-SHA256(khóa nhà sản xuất, `app_salt` ‖ `app_pubkey_xy`). |
| 6 | Vector V2 đã sửa: CRC16 `87 A0`, ciphertext `B6 97 5E 8F 16 68 E9 4E`, tag `3E E3 24 F1 E0 13 36 6E A4 16 65 91 25 C6 B0 52`. File header `98` là nguồn chuẩn cho struct và mã trạng thái (phần DTU tách riêng). |
| 7 | Giai đoạn 1: `SubCmd 0x10..0x12` trả `0x06` (NOT\_SUPPORTED), không bao giờ trả `0x00`. |
| 8 | Sai `vendor_token` 3 lần trong 10 giây: ngắt kết nối hiện tại và từ chối kết nối mới trong 5 giây trên Modbus TCP. Cách thực hiện do firmware chọn. |
| 9 | Khối bảo mật 256 B, CRC-32/ISO-HDLC (đa thức `0xEDB88320`, khởi tạo `0xFFFFFFFF`, XOR cuối `0xFFFFFFFF`), lưu little-endian ở `0xFC..0xFF`, tính trên `0x00..0xFB`. Vector V4: `0xD5E47684`. |
| 10 | Fail-Safe (mục 4). |
| 11 | Khóa Dev nằm trong kho mã nội bộ; khóa sản xuất nằm ngoài kho mã, bản build sản xuất không được trùng khóa Dev. |

Kiểm vector: ngày 07/12/2026 firmware tính lại V0 (ECDH), V2, V3 và V4 bằng thư viện Python chuẩn, kết quả khớp ICD. V1 (HKDF) đã được kiểm ở phiên làm việc trước. **Chưa vector nào được kiểm trên firmware** vì code chưa viết.

## 4. Khối bảo mật 256 B và quy trình xưởng

Khối nằm ở đầu một sector flash riêng 8 KB tại **0x08032000..0x08033FFF** (phần còn lại để trống `0xFF`). Firmware ứng dụng giới hạn còn 200 KB. Không dùng OTP cho khóa riêng, vì OTP không bị xóa khi hạ mức bảo vệ.

| Offset | Trường | Kích thước |
| --- | --- | --- |
| `0x00` | magic "SPLC" (`0x53504C43`, little-endian) | 4 B |
| `0x04` | `strict_security_enforced` | 1 B |
| `0x05..0x07` | dự trữ, `0x00` | 3 B |
| `0x08` | `device_privkey` | 32 B |
| `0x28` | `device_cert` | 144 B |
| `0xB8..0xE7` | `pwd_salt_and_hash` (`0xFF` nếu chưa đặt) | 48 B |
| `0xE8..0xFB` | dự trữ, `0xFF` | 20 B |
| `0xFC..0xFF` | CRC-32 | 4 B |

**Hành vi khi khởi động:**

- Toàn 256 B là `0xFF`: thiết bị chưa nạp xưởng, Modbus thường chạy (mạch dev).
- Khác `0xFF` nhưng sai magic hoặc sai CRC: **Fail-Safe**, ghi log lỗi và **từ chối Modbus plaintext**, không hạ về chế độ không bảo mật. Engine và MQTT vẫn chạy (App đã xác nhận).
- Khối hợp lệ: áp cờ `strict_security_enforced`.

**Quy trình xưởng:** nạp firmware (chip ở `PRODUCT_STATE = Open`) → ghi khối 256 B → **đọc lại và kiểm CRC** → bật Write Protection cho sector → kiểm tra FAT → cấu hình Debug Authentication và chuyển `PRODUCT_STATE` sang Closed/Locked. Công cụ nạp xưởng do App viết và xuất đúng khối 256 B.

Chưa xác minh (mục 11): Write Protection của H523 có áp theo từng sector 8 KB không, và hành vi chính xác của `PRODUCT_STATE` và Debug Authentication.

## 5. Ảnh hưởng của Lựa chọn A lên phía firmware

- Khung bảo mật lớn nhất 257 B tương ứng trường length của MBAP lớn nhất bằng 1 + 1 + 1 + 248 = **251**. Giá trị này nằm trong giới hạn khung Modbus TCP hiện có (length ≤ 254, khung ≤ 260 B) và bộ đệm TCP 260 B của thư viện Modbus slave. Vì vậy **không cần** mở rộng giới hạn khung hay thêm bộ đệm 3,2 KB (tính toán; chưa thử bằng khung FC 0x64 thật). Đã thử với khung Modbus thường 259 B: 180/180 request thành công (một board, một mạng LAN).
- Firmware kiểm `payload_len`: khung bảo mật có ciphertext lớn hơn 216 B bị từ chối. Mã lỗi cụ thể sẽ theo ICD khi viết code.
- **Thời hạn chờ trả lời của transport hiện là 500 ms**, thấp hơn thời gian handshake có thể cần (mục 6). Phải tách theo loại yêu cầu: handshake (SubFC 0x01) cho phép tối thiểu 2 000 ms; các yêu cầu còn lại giữ 450 ms. Việc này nằm hoàn toàn phía firmware.

## 6. Thời gian bắt tay

- Một lần bắt tay gồm 3 phép nhân điểm P-256 bằng phần mềm (khóa tạm, ECDH, ký ECDSA). Ước lượng: ICD ghi 150–800 ms, App ước 150–350 ms ở 250 MHz. **Chưa đo trên board**; firmware sẽ đo bằng bộ đếm chu kỳ và báo số thật.
- Trong lúc tính, thiết bị không trả lời gói nào khác trên kênh đó. Firmware phải kiểm tra thời hạn của watchdog và các bộ định thời khác (**chưa đọc thời hạn watchdog**), và chia nhỏ phép tính nếu cần.
- Đề nghị App: khi hết timeout, mở bắt tay mới từ đầu (salt mới), không gửi lại cùng gói.
- Cách thực hiện khóa 5 giây trên Modbus TCP chưa chọn; sẽ chọn sau khi đo. Có hai hướng (đóng rồi mở lại cổng nghe, hoặc hoãn chấp nhận kết nối mới); cả hai chưa thử trên phần cứng.

## 7. Mật khẩu PLC

- Giai đoạn 1: trả `0x06` cho `SubCmd 0x10..0x12` (đã thống nhất, mục 3).
- Giai đoạn 2: **chưa chốt** (cách lưu, có cho người dùng đổi mật khẩu sau xuất xưởng hay không). Firmware sẽ gửi đề xuất và câu hỏi riêng cho App.

## 8. Khóa vendor

- Khóa Dev dùng cho bàn test: nằm trong kho mã nội bộ (riêng tư), không dùng lại cho thiết bị thật.
- Khóa sản xuất không nằm trong kho mã. Bàn giao qua kênh riêng của App và chỉ nằm trong một tệp cấu hình ngoài hệ thống quản lý mã nguồn khi build.
- Bản build sản xuất báo lỗi biên dịch nếu khóa trùng khóa Dev.
- Việc trộn XOR nhẹ chỉ làm khó đọc lướt, không tính vào mức bảo vệ. Khóa vendor là khóa đối xứng nằm trong firmware, nên nếu chip chưa khóa đọc thì có thể bị trích xuất. Khả năng chống clone dựa vào ECDSA P-256 và `PRODUCT_STATE` Closed/Locked bảo vệ `device_privkey`.

## 9. Dung lượng flash

| Thành phần | Ước lượng (chưa đo) |
| --- | --- |
| ECDH + ECDSA P-256 (micro-ecc) | 6–9 KB |
| ChaCha20-Poly1305 | 2–4 KB |
| HASH/HMAC/HKDF qua phần cứng | 1–3 KB |
| RNG phần cứng | 0,5–1 KB |
| Giao thức FC 0x64, chống replay, khóa lỗi, đọc khối 256 B, CRC32 | 3–5 KB |
| **Giai đoạn 1** | **khoảng 14–25 KB** |
| Giai đoạn 2 (PBKDF2 + logic mật khẩu) | thêm khoảng 2–4 KB |

Bản firmware gần nhất (chưa có thư viện crypto) dùng 161 036 B. Mốc mới 200 KB là 204 800 B, còn trống 43 764 B (42,7 KB). Theo ước lượng thì đủ chỗ, nhưng số thật chỉ có sau khi build thử.

## 10. Danh sách việc

**Phía App**

1. Đồng bộ ICD 15 và file header `98` theo mục 3. App báo đã cập nhật các điểm V2, bộ đếm, `vendor_token`, timeout, mã `0x06`, khóa 5 giây và file `98` làm nguồn chuẩn. Bản công khai mới nhất firmware đối chiếu ngày 07/12/2026 **chưa thấy** các thay đổi này; cần App xác nhận đã đẩy lên chưa.
2. Cập nhật điểm Lựa chọn A (N ≤ 216 B, khung ≤ 257 B) vào ICD 15, file `98` và bộ đóng khung phía App, rồi gửi bản đồng bộ để hai bên chỉ giữ một phiên bản. Hiện ICD phía firmware còn dòng `M ≤ 1056 B` cho SubFC 0x03, sẽ sửa theo bản App gửi, không sửa song song.
3. Giai đoạn 2: salt, định dạng lưu, độ dài kết quả PBKDF2 và chính sách khóa. Chờ đề xuất của firmware.

**Phía Firmware**

4. Khi nhận bản đồng bộ: đối chiếu lại ICD và header với bản firmware.
5. Đo thời gian ECC và thời hạn watchdog trên H523; đo dung lượng micro-ecc + ChaCha20-Poly1305.
6. Tách thời hạn chờ trả lời theo loại yêu cầu (mục 5); chọn cách khóa 5 giây theo số đo.
7. Viết code theo ICD v2.0 và chạy lại vector V0–V4 trên bàn. Chỉ bắt đầu sau khi hoàn tất việc ổn định đang làm, chưa có mốc thời gian.

## 11. Chưa kiểm chứng

- Thời gian bắt tay thật, số KB flash thật, thời hạn watchdog.
- Khung FC 0x64 thật (257 B) đi qua transport trên phần cứng; handshake thật trên thiết bị.
- Hành vi khóa 5 giây trên module Wi-Fi (đóng kết nối, từ chối kết nối mới).
- PKA của H523 dùng được cho ECDSA ký hay không (hiện coi là phần mềm).
- Write Protection của H523 theo sector; ánh xạ `PRODUCT_STATE` và Debug Authentication với các mức RDP cũ.
- Hành vi cập nhật firmware trên thiết bị đã khóa (Closed/Locked) mà không đụng sector bảo mật.