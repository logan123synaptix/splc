# SimplePLC - Giới hạn kích thước khung Modbus TCP

**Gửi:** đội App\
**Ngày:** 07/12/2026\
**Trạng thái:** bản nháp để đội App xác nhận. Mục nào chưa chốt được ghi rõ là "chưa chốt".

## 1. Mục đích

Tài liệu này nêu kích thước khung Modbus TCP mà firmware SimplePLC hiện xử lý được, dựa trên các lần thử trên thiết bị, và đề nghị đội App xác nhận kích thước khung bảo mật (Secure Transport, ICD 15) sẽ gửi qua TCP.

Phạm vi thử: một board, firmware không dùng hệ điều hành (non-OS), kết nối mạng qua module Wi-Fi, một client Modbus TCP, một mạng LAN thử nghiệm. Chưa có thử nghiệm chạy dài hạn.

## 2. Giới hạn hiện tại (tóm tắt)

| Hạng mục | Giá trị hiện tại | Nguồn |
| :-- | :-- | :-- |
| Khung Modbus TCP tối đa (header MBAP 6 B + trường length) | trường length ≤ 254, tức khung ≤ **260 B** | đã đo và đã đọc từ mã nguồn |
| Bộ đệm TCP của thư viện Modbus slave | **260 B** | đã đọc từ mã nguồn |
| Khung vượt mức trên | không được trả lời hoặc kết nối bị đóng (xem mục 4) | đã đo |
| Số client Modbus TCP cùng lúc | 1 | đã thống nhất |

Kết luận cho đội App: **hiện tại mọi khung gửi qua Modbus TCP nên có kích thước tối đa 260 B**, kể cả khung bảo mật.

## 3. Kết quả thử với khung Modbus thường

Đọc thanh ghi (FC 0x03), mỗi cỡ 30 yêu cầu, cách nhau 0,2 s:

| Số thanh ghi | Độ dài câu trả lời | Kết quả |
| :-: | :-: | :-- |
| 1 | 11 B | 30/30 thành công |
| 10 | 29 B | 30/30 thành công |
| 30 | 69 B | 30/30 thành công |
| 60 | 129 B | 30/30 thành công |
| 100 | 209 B | 30/30 thành công |
| 125 | 259 B | 30/30 thành công |

- Không có lỗi hoặc exception. Độ dài câu trả lời đúng với kỳ vọng ở mọi cỡ.
- Thời gian phản hồi trung vị khoảng 100 ms ở mọi cỡ, không tăng theo kích thước. Thỉnh thoảng có giá trị cao hơn (một lần khoảng 400 ms trong 180 yêu cầu); chưa xác định nguyên nhân.
- Như vậy khung Modbus lớn nhất theo chuẩn (125 thanh ghi) chạy được.

## 4. Kết quả thử với khung dài hơn 260 B

Các khung thử chỉ có header và dữ liệu rỗng, **không phải khung bảo mật hợp lệ**. Mục đích chỉ là xem firmware phản ứng thế nào với độ dài lớn. Kết quả theo giá trị trường length của MBAP:

| Trường length | Khung | Cấu hình mặc định | Cấu hình thử nghiệm cho phép khung dài |
| :-: | :-: | :-- | :-- |
| 254 | 260 B | có phản hồi | có phản hồi |
| 255 | 261 B | kết nối bị đóng | có phản hồi |
| 300 | 306 B | kết nối bị đóng | không có phản hồi, kết nối vẫn mở |
| 600 | 606 B | kết nối bị đóng | không có phản hồi, kết nối vẫn mở |
| 1065 | 1071 B | kết nối bị đóng | kết nối bị đóng (vượt mức cho phép của cấu hình thử) |

Ghi chú:

- Ở cấu hình thử nghiệm, tầng nhận dữ liệu đã chấp nhận khung dài, nhưng thư viện Modbus slave bên trong có bộ đệm 260 B nên không xử lý và không trả lời khung dài hơn mức này. Đây là nhận định từ việc đọc mã nguồn và kết quả đo; chưa kiểm chứng đầy đủ.
- Cấu hình thử nghiệm chỉ dùng để kiểm tra, không phải cấu hình phát hành.

## 5. Ảnh hưởng đến Secure Transport (ICD 15)

Theo ICD 15, phần ciphertext của `SecureDataFrame` có độ dài N từ 1 đến 1024 B. Giới hạn 1024 B ghi cho USB-CDC/TCP; riêng RS-485 giới hạn N ≤ 216 B.

Tính từ các số trong ICD (không phải số do firmware đo):

| Lựa chọn | Điều kiện | Khung Modbus TCP lớn nhất | Phù hợp giới hạn 260 B hiện tại |
| :-- | :-- | :-: | :-: |
| A | N ≤ 216 B (như RS-485) | 9 + 16 + 216 + 16 = **257 B** | Có |
| B | N ≤ 1024 B (như ICD ghi cho TCP) | 9 + 16 + 1024 + 16 = **1065 B** | Không |

(9 B = header MBAP 7 B + mã hàm 0x64 + SubFC. 16 B đầu = header bảo mật, 16 B cuối = tag Poly1305.)

- **Lựa chọn A** dùng được với firmware hiện tại, không cần thêm bộ nhớ đáng kể.
- **Lựa chọn B** cần firmware nhận diện và xử lý khung bảo mật riêng trước khi đưa vào thư viện Modbus, và cần thêm bộ nhớ đệm (ước tính khoảng 3,2 KB RAM, chưa đo). Nội dung này **chưa chốt** và chưa được thực hiện.

### 5.1 Phương án dự phòng: chia nhỏ thông điệp thành nhiều khung

Nếu có thông điệp lớn hơn N = 216 B, App có thể chia thành nhiều khung, mỗi khung là một `SecureDataFrame` độc lập (nonce và tag riêng, N ≤ 216 B, khung TCP ≤ 257 B). Mỗi khung được giải mã và xác thực riêng, nên firmware không cần thêm bộ đệm lớn.

- Mỗi mảnh thêm một vòng yêu cầu/phản hồi (khoảng 100 ms trong thử nghiệm) và khoảng 41 B phần đầu và tag (9 + 16 + 16 B).
- ICD 15 hiện chưa quy định số thứ tự mảnh, tổng số mảnh và cách xử lý khi mất mảnh. Nếu chọn phương án này, hai bên cần thống nhất ở tầng ứng dụng. Nội dung này **chưa chốt**.
- Gửi một khung bằng nhiều đoạn TCP không làm tăng giới hạn: khung vẫn phải ≤ 260 B. Chỉ việc chia thông điệp thành nhiều khung mới có tác dụng.
- Với lệnh đọc thanh ghi qua kênh bảo mật, N ≤ 216 B tương ứng tối đa 105 thanh ghi mỗi lần đọc (tính từ khung RTU: 5 + 2 × số thanh ghi ≤ 216; chưa thử trên thiết bị).

## 6. Đề nghị đội App xác nhận

1. Kích thước khung bảo mật thực tế mà App sẽ gửi qua Modbus TCP: **có thể giới hạn N ≤ 216 B (lựa chọn A) hay không?** Nếu cần lớn hơn, xin cho biết kích thước lớn nhất cần dùng và lý do.
2. Nếu có thông điệp bảo mật lớn hơn 216 B, xin cho biết kích thước và tần suất để cân nhắc chia nhỏ thành nhiều khung (mục 5.1) hoặc lựa chọn B. Xin xác nhận thêm App chấp nhận giới hạn tối đa 105 thanh ghi mỗi lần đọc qua kênh bảo mật.

## 7. Các mục chưa chốt

| Mục | Trạng thái |
| :-- | :-- |
| Giới hạn kích thước khung bảo mật qua TCP (A hay B) | chờ đội App xác nhận |
| Số thứ tự và xử lý mất mảnh khi chia nhỏ thông điệp (mục 5.1) | chưa chốt |
| Mật khẩu PLC (lệnh con `0x10..0x12`) | chưa chốt; giai đoạn 1 trả `0x06` |

## 8. Đồng bộ ICD 15 (đề nghị đội App cập nhật)

Bản ICD 15 phía firmware đã được chỉnh theo các điểm đã thống nhất. Đề nghị đội App cập nhật bản của mình và file header chung cho khớp:

| # | Nội dung | Trạng thái |
| :-: | :-- | :-- |
| 1 | Vector 2: CRC16 của khung RTU gốc là `87 A0` (bản cũ ghi `86 60`); ciphertext `B6 97 5E 8F 16 68 E9 4E`, tag `3E E3 24 F1 E0 13 36 6E A4 16 65 91 25 C6 B0 52`. Đã tính lại bằng thư viện Python chuẩn; chưa kiểm trên thiết bị. | đã thống nhất |
| 2 | Bộ đếm gói: MCU chấp nhận khi `packet_counter >=` giá trị mong đợi và tag hợp lệ, sau đó đặt giá trị mong đợi = `packet_counter + 1`. | đã thống nhất |
| 3 | `vendor_token` = 8 byte đầu của HMAC-SHA256(khóa nhà sản xuất, `app_salt` ‖ `app_pubkey_xy`). Vector 3 khớp. | đã thống nhất |
| 4 | Thời hạn chờ phía App: 2500 ms cho SubFC `0x01`, 450 ms cho SubFC `0x03`. | đã thống nhất |
| 5 | Khung Modbus TCP (MBAP, không có CRC16) được mô tả riêng trong ICD 15. Giới hạn `M` cho SubFC `0x03` phụ thuộc kết quả mục 6, nên con số hiện ghi trong ICD là tạm. | chờ mục 6 |
| 6 | Trên Modbus TCP, sau 3 lần sai `vendor_token` trong 10 giây, MCU từ chối kết nối trong 5 giây. Cách thực hiện do firmware chọn; chưa thử trên thiết bị. | đã thống nhất |
| 7 | Giai đoạn 1: lệnh con `0x10..0x12` trả mã `0x06` (NOT_SUPPORTED). | đã thống nhất |
| 8 | File header chung (`98`) là nguồn chuẩn cho struct và mã trạng thái; phần DTU được tách riêng. | đã thống nhất |

Bản ICD phía App hiện chưa có các điểm 1, 2, 4, 5, 6, 7 (đã đối chiếu hai bản).