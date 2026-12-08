# Đồng bộ thiết kế bảo mật đường truyền SPLC v2.0

Firmware SimplePLC gửi đội App, 08/12/2026. SPLC-SPEC-SECURITY-001, STM32H523CCU6, non\_os.

## 1. Mục đích

Hai bên đã thống nhất các điểm ở mục 2 qua trao đổi, nhưng tài liệu chưa cập nhật hết. Mục 3 là việc cần sửa trong tài liệu. Mục 4 là các điểm **chưa chốt**.

## 2. Đã thống nhất

| # | Nội dung |
| --- | --- |
| 1 | TRNG và HASH phần cứng; ECDH, ECDSA P-256 (micro-ecc) và ChaCha20-Poly1305 phần mềm |
| 2 | Timeout App: bắt tay 2 500 ms, gói dữ liệu 450 ms; firmware không cần trả 0x02 |
| 3 | Quá timeout bắt tay: App mở lần bắt tay mới, sinh khóa tạm và app\_salt mới |
| 4 | Khối 256 B tại 0x08032000, sector riêng 8 KB, ghi một lần ở xưởng, bật Write Protection; không dùng OTP cho khóa riêng |
| 5 | 0xB8..0xFB là reserved\_tail\[68\], điền 0xFF. Mật khẩu PLC không còn nằm trong khối này |
| 6 | CRC-32/ISO-HDLC trên 0x00..0xFB, lưu little-endian tại 0xFC..0xFF; 0x05..0x07 điền 0x00 |
| 7 | Khối toàn 0xFF: Modbus thường. Khác 0xFF mà sai magic hoặc CRC: từ chối Modbus plaintext; Rule Engine và MQTT vẫn chạy |
| 8 | Giai đoạn 1: HandshakeResp trả 0x00; SubCmd 0x10..0x12 trả 0x06 |
| 9 | Giai đoạn 2: pwd\_salt (16 B) và pwd\_hash (32 B) nằm ở section riêng trong sector Config, không đọc ngược qua Modbus; PBKDF2 1 000 vòng |
| 10 | FACTORY\_RESET không xóa mật khẩu PLC. Chỉ gỡ bằng AUTH\_CLEAR\_PWD khi có mật khẩu, hoặc nạp lại chip qua Debug Authentication |
| 11 | packet\_counter: nhận khi >= giá trị mong đợi và tag đúng, rồi mong đợi = counter + 1 |
| 12 | vendor\_token = 8 byte đầu của HMAC-SHA256(key = VendorSecret, message = app\_salt nối app\_pubkey\_xy) |
| 13 | Sai token 3 lần trong 10 s: từ chối hoặc ngắt giao tiếp 5 s; cách làm trên TCP do firmware chọn |
| 14 | Qua TCP: ciphertext tối đa 216 B, khung tối đa 257 B (lựa chọn A); không cần chia mảnh |
| 15 | Vector V2 dùng CRC 87 A0 |
| 16 | 98-splc\_secure\_wire.h là header chuẩn; phần DTU tách sang header riêng |
| 17 | Khóa Dev nội bộ; khóa sản xuất ngoài kho, build phải chặn trùng khóa Dev |
| 18 | Xưởng: ghi 256 B, đọc lại kiểm CRC, bật Write Protection, FAT đạt, chuyển Closed (firmware đề xuất đổi sang Locked, chưa chốt, xem 4.2) |

## 3. Tài liệu cần cập nhật

Các điểm dưới đây đã gửi cho team App, đang chờ xác nhận lần này.

| Chỗ sửa | Hiện còn ghi | Cần thành |
| --- | --- | --- |
| ICD và header, khối 256 B | pwd\_salt, pwd\_hash, reserved\_tail\[20\] | reserved\_tail\[68\] |
| ICD 6.1, AUTH\_SET\_PWD | chưa nói nơi lưu | sector Config; thêm quy tắc FACTORY\_RESET |
| ICD 5.1, 5.2 và header, TCP | 1024 B, M tối đa 1056 | ciphertext tối đa 216, M tối đa 248 |
| ICD 6.2 bước 5 | Closed / Locked | Chờ chốt Closed hay Locked (mục 4.2) |
| ICD 4.1, vendor\_token | thứ tự khóa và tin dễ hiểu nhầm | theo điểm 12 |
| ICD 6, khóa 5 s | bắt buộc đóng TCP | nguyên tắc chung theo điểm 13 |
| Header 98 | còn phần DTU | tách file riêng. Lưu ý: đã có file đánh số 99 (golden vectors) |

## 4. Chưa chốt

**4.1. Trùng nonce giữa hai chiều (cần sửa trước khi viết code).** Một SessionKey, hai bộ đếm cùng bắt đầu từ 0, nên gói đầu của hai chiều dùng chung khóa và nonce. Đã thử trên PC: XOR hai ciphertext bằng XOR hai plaintext. Chọn một cách:

- Cách B (firmware đề xuất): bit cao nhất của packet\_counter là chiều (0: App sang MCU, 1: ngược lại). Bên nhận phải bỏ gói sai chiều và chỉ so 63 bit còn lại. V1, V2 giữ nguyên; thêm vector chiều MCU sang App.
- Cách A: HKDF ra 68 B gồm khóa App sang MCU, khóa MCU sang App, SessionID. Khóa đầu trùng SessionKey cũ nên V2 giữ nguyên; SessionID ở V1 đổi thành 74 AC FA 01.

**4.2. Closed và việc đọc flash qua DFU.** Theo báo cáo thử trên board dev ngày 08/12/2026: chip Closed, Write Protection tắt, vào DFU bằng đường nhảy trong firmware vẫn đọc, xóa, ghi được flash; SWD bị chặn. Nếu đúng, khóa riêng, VendorSecret và firmware đều có thể bị chép. Chưa kiểm khi bật Write Protection. Câu trong ICD rằng Closed bảo vệ device\_privkey cần ghi là **chưa được chứng minh**. Mật khẩu PLC trong sector Config cũng cần xét lại theo kết quả này.

**Đề xuất của firmware: dùng Locked thay cho Closed cho bản sản xuất.** Chưa thống nhất với App. **Chưa kiểm chứng** rằng Locked chặn được việc đọc flash qua DFU hoặc chế độ boot khác. Tài liệu ST đã tra mô tả khác biệt chính là Locked [không regression được](https://community.st.com/stm32-mcus-60/how-to-enable-rdp-like-product-state-flash-protection-in-stm32h5-microcontrollers-138097).

Hệ quả nếu dùng Locked:

- Không bao giờ mở lại chip để sửa lỗi hoặc phân tích hàng trả về.
- Điểm 10 mục 2 không còn đường nạp lại chip qua Debug Authentication, nên quên mật khẩu PLC cần cách xử lý khác.

Điều kiện trước khi chốt: thử trên một board chấp nhận bỏ, dùng khóa giả, firmware còn đường nhảy DFU. Sau khi Locked, thử đọc, xóa, ghi qua DFU và các chế độ boot khác. Nếu vẫn đọc được thì không dùng Locked.

**4.3. Debug Authentication trên H523.** Discover báo lỗi Unable to detect DBGMCU Mailbox, chưa regression được. Vì vậy điểm 10 (nạp lại chip) chưa chắc làm được. Đề nghị công cụ xưởng chưa tự chuyển Closed cho đến khi thử regression thành công, và chưa chuyển Locked cho đến khi đạt điều kiện ở 4.2.

**4.4. Các câu hỏi khác.**

- Sai token là bỏ im lặng, vậy có bỏ status 0x01 không?
- Mất kết nối trên TCP có định nghĩa là TCP đóng hoặc bắt tay mới, thay cho 500 ms không?
- HandshakeResp chưa có flash\_salt, App lấy salt bằng cách nào ở giai đoạn 2?
- dev\_root\_ca\_priv.pem trong thư mục phát hành của công cụ xưởng là khóa dev hay khóa thật?

## 5. Đã kiểm và chưa kiểm

Đã tính lại trên PC: V0 đến V4 của ICD bản splc đều khớp. Chưa kiểm trên firmware vì code bảo mật chưa viết. Thời gian bắt tay và dung lượng flash của thư viện mới là ước tính.
