# Thiết kế firmware cho lớp bảo mật đường truyền (SPLC-SPEC-SECURITY-001 v2.0)

Bản trao đổi giữa Firmware và App. Ngày: 07/12/2026. Trạng thái: đề xuất, chờ App xác nhận. Chưa có dòng code nào được viết cho phần này.

## 1. Phạm vi

- Thiết bị: STM32H523CCU6 (flash 256 KB). Firmware chạy vòng lặp đơn, không dùng RTOS.
- Lớp bảo mật bọc trước bộ parser Modbus hiện có, qua FC 0x64, đúng như ICD v2.0.
- Áp dụng cho các kênh có trong ICD. Modbus TCP của firmware chỉ phục vụ **1 client** tại một thời điểm, nên chỉ có một phiên bảo mật cùng lúc trên kênh này.
- Giai đoạn 1: chưa làm lệnh mật khẩu PLC (SubCmd 0x10..0x12). Làm ở giai đoạn 2.

## 2. Ràng buộc phần cứng đã xác định

H523 là bản không crypto của dòng H5 (khác H533).

| Khối | Có trên H523 | Cách dùng |
| --- | --- | --- |
| TRNG | Có | Phần cứng: mcu\_salt, khóa tạm ECDH |
| HASH (SHA-2) | Có | Phần cứng: SHA-256, HMAC, HKDF, PBKDF2 (giai đoạn 2) |
| AES | Không | Không dùng |
| PKA | Chỉ bản giới hạn (ECDSA), không có ECDH | Không dùng; coi như không có |

Hệ quả: ECDH P-256, ECDSA ký và ChaCha20-Poly1305 làm bằng phần mềm (thư viện micro-ecc cho P-256). ICD hiện ghi PKA và handshake ≤ 35 ms. Con số này không đạt được trên H523 và cần sửa trong ICD.

## 3. Các điểm đã thống nhất

1. Hướng crypto như mục 2.
2. Timeout handshake (SubFC 0x01) là tham số cấu hình phía App, mặc định ≥ 2 500 ms. Gói dữ liệu SubFC 0x03 giữ 400 ms. Firmware không trả mã Crypto Busy 0x02.
3. Mật khẩu PLC (SubCmd 0x10..0x12) hoãn sang giai đoạn 2. PBKDF2 dùng 1 000 vòng, tính bằng HASH phần cứng.
4. Khối bảo mật 256 B có CRC32 ở byte 0xFC..0xFF, tính trên 0x00..0xFB.
5. Công cụ nạp xưởng do App viết, xuất đúng khối 256 B.

## 4. Vị trí và cách nạp khối bảo mật 256 B

**Quyết định của Firmware:** dùng **một sector flash riêng 8 KB**, địa chỉ **0x08032000..0x08033FFF**. Khối 256 B nằm ở đầu sector (0x08032000). Phần còn lại của sector để trống (0xFF).

- Sector này nằm ngay dưới vùng dữ liệu hiện có nên không làm đổi dữ liệu của thiết bị đã triển khai. Firmware ứng dụng sẽ bị giới hạn còn 200 KB.
- **Không dùng OTP cho khóa riêng của thiết bị.** Theo tài liệu của ST, vùng OTP vẫn còn nguyên sau khi hạ mức bảo vệ về mức 0, nên khóa sẽ bị lộ. Một sector flash thì bị xóa khi hạ mức bảo vệ.
- Sau khi nạp xưởng, bật write protection cho sector này để firmware không thể xóa hay ghi lại khóa.

**Cần App:**

- Công cụ nạp xuất file nhị phân đúng 256 B (gồm CRC32), để nạp vào 0x08032000 bằng công cụ lập trình của ST.
- Quy trình xưởng đầy đủ: nạp khối, bật write protection, đặt trạng thái bảo vệ chip, kiểm tra sau nạp. Lưu ý: H5 dùng PRODUCT\_STATE (Open, Closed, Locked...) thay cho RDP và có debug authentication. Tài liệu nên dùng đúng thuật ngữ này.

**Hành vi khi khởi động (đề xuất, cần App xác nhận):**

- Khối hợp lệ (CRC đúng): dùng cờ StrictSecurityEnforced trong khối.
- Khối toàn 0xFF (chưa nạp xưởng): coi là chế độ phát triển, chạy Modbus thường, không bảo mật.
- Khối có CRC sai nhưng không phải toàn 0xFF: ghi log lỗi, coi là chưa nạp xưởng như trên. Nếu App muốn thiết bị từ chối hoạt động trong trường hợp này, xin cho biết.

## 5. CRC32

Xin App ghi rõ trong ICD đặc tả đầy đủ: đa thức, giá trị khởi tạo, có đảo bit hay không, XOR cuối, thứ tự byte. Đề xuất: CRC-32 chuẩn (ISO-HDLC, như zlib), lưu little-endian. Firmware tính bằng phần mềm, vì CRC phần cứng của STM32 mặc định khác chuẩn này. Cần kèm ít nhất một vector kiểm tra. Các byte dự trữ trong 0x00..0xFB phải ghi đủ và có giá trị xác định (ICD ghi 0x00).

## 6. Thời gian bắt tay

- Một lần bắt tay gồm 3 phép nhân điểm P-256 bằng phần mềm (khóa tạm, ECDH, ký ECDSA). Ước lượng của App là 150–350 ms ở 250 MHz. **Chưa đo trên board.** Firmware sẽ đo và báo số thật.
- Trong lúc tính, thiết bị sẽ không trả lời gói nào khác trên kênh đó. Firmware sẽ kiểm tra watchdog và các bộ định thời khác, và chia nhỏ phép tính nếu cần.
- Đề nghị App: khi hết timeout, mở bắt tay mới từ đầu (salt mới), không gửi lại cùng gói.

**Câu hỏi cho App:** ICD ghi "khóa UART 5 giây" khi sai vendor\_token 3 lần trong 10 giây. Với Modbus TCP thì áp dụng thế nào: đóng kết nối và từ chối kết nối mới trong 5 giây, hay cách khác?

## 7. Giai đoạn 1: lệnh mật khẩu PLC

ICD hiện quy định SubCmd 0x10..0x12 có thể trả 0x00 nghĩa là đã ghi thành công. Ở giai đoạn 1, nếu firmware trả 0x00 thì App sẽ hiểu nhầm là đã đặt được mật khẩu. Đề nghị App định nghĩa một mã trả về "chưa hỗ trợ" cho các lệnh này. Firmware trả mã đó cho đến khi làm giai đoạn 2.

Giai đoạn 2 cần App cung cấp: salt, định dạng lưu, độ dài kết quả PBKDF2, và chính sách khóa.

## 8. Khóa vendor

- Khóa Dev dùng cho bàn test: nằm trong kho mã nội bộ (riêng tư). Chỉ dùng cho bàn test, không dùng lại cho thiết bị thật.
- Khóa sản xuất không nằm trong kho mã. Bàn giao qua kênh riêng của App và chỉ nằm trong một tệp cấu hình ngoài hệ thống quản lý mã nguồn khi build.
- Đề xuất: bản build sản xuất báo lỗi biên dịch nếu khóa trùng khóa Dev, để khóa Dev không lọt ra thiết bị thật.
- Việc trộn XOR nhẹ không bảo vệ được khóa nếu chip chưa khóa đọc. Chỉ làm khó việc đọc lướt, không tính vào mức bảo vệ.
- Đề nghị App ghi rõ rủi ro tồn dư này trong ICD (khóa vendor là khóa đối xứng nằm trong firmware).

## 9. Dung lượng flash (ước lượng, chưa đo)

| Thành phần | Ước lượng |
| --- | --- |
| ECDH + ECDSA P-256 (micro-ecc) | 6–9 KB |
| ChaCha20-Poly1305 | 2–4 KB |
| HASH/HMAC/HKDF qua phần cứng | 1–3 KB |
| RNG phần cứng | 0,5–1 KB |
| Giao thức FC 0x64, chống replay, khóa lỗi, đọc khối 256 B, CRC32 | 3–5 KB |
| **Giai đoạn 1** | **khoảng 14–25 KB** |
| Giai đoạn 2 (PBKDF2 + logic mật khẩu) | thêm khoảng 2–4 KB |

Bản firmware hiện tại dùng 161 036 B. Với giới hạn mới 200 KB (204 800 B) còn trống khoảng 43,7 KB trước khi thêm bảo mật, nên đủ chỗ. Số thật chỉ có sau khi build thử.

## 10. Danh sách việc cần App

1. Cập nhật ICD: timeout handshake ≥ 2 500 ms, ghi chú H523 dùng TRNG + HASH phần cứng và crypto phần mềm, bỏ giả định PKA và 35 ms.
2. Đặc tả CRC32 đầy đủ kèm vector kiểm tra (mục 5).
3. Mã trả về "chưa hỗ trợ" cho SubCmd 0x10..0x12 ở giai đoạn 1 (mục 7).
4. Quy trình xưởng: file nạp 256 B tại 0x08032000, write protection, PRODUCT\_STATE, debug authentication (mục 4).
5. Trả lời câu hỏi về "khóa 5 giây" với Modbus TCP (mục 6) và hành vi khi CRC khối sai (mục 4).
6. Bộ vector chạy được từng bước cho ECDH, HKDF và ChaCha20-Poly1305 để firmware tự kiểm trên bàn.
7. Salt và định dạng PBKDF2 cho giai đoạn 2.

## 11. Chưa kiểm chứng

- Thời gian bắt tay thật và số KB flash thật.
- PKA của H523 dùng được cho ECDSA ký hay không (hiện coi là phần mềm).
- Ánh xạ PRODUCT\_STATE với các mức RDP cũ trên H523.

Firmware sẽ bắt đầu viết code phần này sau khi hoàn tất việc ổn định đang làm. Chưa có mốc thời gian.
