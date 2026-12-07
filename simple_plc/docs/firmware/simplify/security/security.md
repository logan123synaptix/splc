# Giải thích phần bảo mật của SimplePLC (dành cho người làm firmware)

Cập nhật: 07/12/2026. Đây là tài liệu **giải thích để hiểu**, không phải đặc tả. Nguồn chuẩn vẫn là ICD 15 (`SPLC-SPEC-SECURITY-001` v2.0) và file header `98`.
Quy ước: số liệu lấy từ ICD thì ghi "ICD"; điều tôi giải thích từ kiến thức mật mã chung thì không gắn nhãn; điều **chưa đo, chưa thử trên board** thì ghi rõ.

---

## 1. Bài toán: bảo vệ cái gì, khỏi ai

Trước đây Studio (App) nói chuyện với PLC bằng Modbus thường: ai nghe được đường truyền đều đọc được rule, cấu hình Wi-Fi/MQTT, và ai cũng gửi lệnh ghi được. Lớp bảo mật giải quyết 4 việc (ICD mục 1):

| Mối đe dọa | Ví dụ | Giải pháp | Thành phần |
| --- | --- | --- | --- |
| Nghe lén | Người trong mạng LAN đọc rule của khách | Mã hóa toàn bộ kênh Studio ↔ PLC | ChaCha20 |
| Sửa gói / phát lại gói | Bắt gói "ghi output" rồi gửi lại | Thẻ xác thực + bộ đếm gói | Poly1305 + packet\_counter |
| Phần cứng nhái | Hãng khác làm board giống hệt, dùng được Studio | Mỗi board có chứng chỉ do nhà máy ký; Studio kiểm | ECDSA + Root CA |
| Ứng dụng lạ | Phần mềm khác điều khiển PLC | MCU kiểm `vendor_token`; tùy chọn mật khẩu PLC | HMAC-SHA256 |

Một điều cần nhớ để khỏi hiểu lầm: **PLC xác thực Studio khá yếu** (chỉ bằng `vendor_token`, một khóa đối xứng dùng chung nằm trong firmware), còn **Studio xác thực PLC rất mạnh** (chứng chỉ + chữ ký). Chống hàng nhái là mục tiêu chính; chống app lạ chỉ là lớp lọc bên ngoài (ICD ghi rõ rủi ro này).

---

## 2. Các khái niệm cần biết (giải thích ngắn)

**Mã hóa đối xứng (ChaCha20).** Hai bên cùng giữ một khóa 32 byte; dùng khóa đó vừa mã hóa vừa giải mã. Nhanh, rẻ, hợp MCU. Vấn đề: làm sao hai bên có chung khóa mà không gửi nó đi.

**Trao đổi khóa (ECDH).** Mỗi bên tạo một cặp khóa tạm (riêng + công khai). Gửi khóa công khai cho nhau. Mỗi bên lấy *khóa riêng của mình* nhân với *khóa công khai của bên kia* và ra **cùng một bí mật chung** (SharedSecret, 32 byte). Người nghe đường truyền thấy cả hai khóa công khai nhưng không tính được bí mật chung. Ở đây dùng đường cong NIST P-256.

**Khóa tạm (ephemeral) và forward secrecy.** Cặp khóa ECDH được sinh mới cho mỗi phiên rồi bỏ. Nên nếu sau này lộ khóa nào đó, các phiên cũ đã ghi lại vẫn không giải mã được.

**HKDF.** Bí mật chung chưa nên dùng thẳng làm khóa. HKDF-SHA256 "trộn" nó với `app_salt || mcu_salt` và một chuỗi nhãn để ra khóa phiên. Ở đây ra 36 byte: 32 byte `SessionKey` + 4 byte `SessionID` (ICD V1).

**Chữ ký số (ECDSA) và chứng chỉ.** ECDH một mình **không** chứng minh bên kia là ai (kẻ ở giữa có thể tự làm ECDH với cả hai phía). Nên MCU còn *ký* một thông điệp bằng khóa riêng cố định của nó (`device_privkey`). Studio kiểm chữ ký bằng khóa công khai của thiết bị. Nhưng khóa công khai đó lấy ở đâu cho đáng tin? Từ **chứng chỉ thiết bị** (144 B: UID chip, revision, khóa công khai, và chữ ký của **Factory Root CA** lên các trường đó). Studio chỉ nhúng *khóa công khai của Root CA*; khóa riêng của Root CA nằm offline ở nhà máy. Kẻ làm hàng nhái không có khóa riêng của Root CA nên không tạo được chứng chỉ hợp lệ, kể cả khi họ dịch ngược toàn bộ Studio.

**AEAD: ChaCha20-Poly1305.** Một thao tác ra hai thứ: *bản mã* (ciphertext, cùng độ dài bản rõ) và *thẻ xác thực* (tag, 16 byte). Người nhận tính lại thẻ; sai một bit ở bản mã hoặc ở phần header đi kèm là thẻ sai và gói bị bỏ. Header 16 byte được xác thực nhưng không mã hóa (gọi là AAD, dữ liệu đi kèm).

**Nonce.** Số 12 byte đưa vào mỗi lần mã hóa. Quy tắc sống còn: **không bao giờ dùng lại cùng một cặp (khóa, nonce)**. Dùng lại làm lộ quan hệ giữa hai bản rõ và có thể giả mạo gói. Ở đây `nonce = SessionID (4 B) || packet_counter (8 B)`; vì counter luôn tăng nên nonce không lặp trong một phiên.

**Bộ đếm gói và chống phát lại (replay).** Kẻ tấn công có thể ghi lại một gói hợp lệ rồi gửi lại. Mỗi gói mang `packet_counter` tăng dần (nằm trong header nên được xác thực). MCU nhớ số mong đợi và từ chối gói có số cũ. Mỗi chiều có bộ đếm riêng, đều bắt đầu từ 0.

**HMAC (vendor\_token).** Hàm băm có khóa. `vendor_token` = 8 byte đầu của HMAC-SHA256 với khóa = `SYNAPTIX_VENDOR_SECRET`, thông điệp = `app_salt || app_pubkey_xy` (đã chốt với App; vector V3).

**TRNG.** Bộ sinh số ngẫu nhiên phần cứng. Quan trọng hơn vẻ ngoài: khóa tạm, salt và nonce ký ECDSA đều cần số ngẫu nhiên thật. Với ECDSA, nếu số ngẫu nhiên khi ký bị đoán được hoặc lặp thì có thể suy ra **khóa riêng của thiết bị**. Vì vậy phải dùng TRNG phần cứng, không dùng `rand()`.

---

## 3. Bắt tay (handshake) từng bước

Có 3 loại gói, đi trong khung Modbus với function code riêng `0x64`, phân biệt bằng SubFC:

| SubFC | Gói | Kích thước payload |
| --- | --- | --- |
| `0x04` | Lấy chứng chỉ (App → MCU) và trả `SPLC_DeviceCert_t` | yêu cầu 0 B; trả 144 B |
| `0x01` | Yêu cầu bắt tay `SPLC_HandshakeReq_t` | 92 B |
| `0x02` | Trả lời bắt tay `SPLC_HandshakeResp_t` | 148 B |
| `0x03` | Khung dữ liệu mã hóa `SPLC_SecureFrame` (cả hai chiều) | 16 + N + 16 B |

Trình tự (ICD mục 3):

1. **Lấy chứng chỉ.** Studio gửi SubFC `0x04`, MCU trả chứng chỉ 144 B. Studio kiểm chữ ký của Root CA. Sai ⇒ báo "thiết bị không chính hãng" và ngắt.
2. **Studio gửi yêu cầu bắt tay.** Gồm: khóa công khai ECDH tạm của App (64 B), `app_salt` (16 B), `vendor_token` (8 B).
3. **MCU xử lý, theo thứ tự này:**
   1. Kiểm `vendor_token`. **Sai thì bỏ ngay**, chưa tốn công tính ECC. Thứ tự này có chủ ý: kẻ gửi rác không làm MCU tốn hàng trăm ms.
   2. Sinh cặp khóa ECDH tạm của MCU và `mcu_salt` (TRNG).
   3. Tính `SharedSecret` = ECDH(khóa riêng tạm của MCU, khóa công khai App).
   4. Tính `SessionKey` và `SessionID` bằng HKDF(SharedSecret, `app_salt || mcu_salt`, nhãn `"SPLC-SEC-V2-SESSION"`).
   5. Ký ECDSA bằng `device_privkey` lên `SHA256(app_salt || mcu_salt || mcu_pubkey || app_pubkey)`.
4. **MCU trả lời:** khóa công khai tạm, `mcu_salt`, chữ ký.
5. **Studio kiểm chữ ký** bằng khóa công khai trong chứng chỉ, rồi tự tính cùng `SharedSecret` và `SessionKey`. Hợp lệ ⇒ đường hầm bật; từ giờ chỉ SubFC `0x03`.

Chữ ký ký lên **cả hai salt và cả hai khóa tạm**, nên chữ ký gắn chặt với phiên này; chép lại chữ ký của phiên cũ không dùng được.

Số phép tính nặng phía MCU: 3 phép nhân điểm P-256 (sinh khóa tạm, ECDH, ký). Đây là phần tốn thời gian ở mục 5.

---

## 4. Khung dữ liệu và kích thước

`SPLC_SecureFrame` (SubFC `0x03`):

```
| SOF 'S''X' 2B | payload_len 2B | session_id 4B | packet_counter 8B | ciphertext N B | tag 16B |
|<---------------- header 16 B (AAD, được xác thực) ---------------->|
```

- Plaintext (bản rõ) bên trong là một khung Modbus thường (ví dụ V2: đọc 1 thanh ghi `0x0820`, 8 byte, có CRC16 của Modbus). CRC16 này chỉ là định dạng Modbus; **bảo vệ toàn vẹn là tag Poly1305**.
- Bọc Modbus TCP: `MBAP 7 B + FC 0x64 + SubFC` (= 9 B) + khung bảo mật.

**Lựa chọn A (App đã chốt): N ≤ 216 B qua cả TCP.** Khung TCP lớn nhất = 9 + 16 + 216 + 16 = **257 B**; trường length của MBAP lớn nhất = 1 + 1 + 1 + 248 = 251. Vừa giới hạn khung hiện có của transport (260 B) và bộ đệm của thư viện Modbus slave (260 B). Vì thế không phải nới bộ đệm (tính toán; chưa thử bằng khung FC `0x64` thật).

Lý do chọn 216: khung RS-485 tối đa 256 B (ICD). Với trả lời đọc thanh ghi, kích thước khung RTU là 5 + 2 × n, nên n ≤ 105 thanh ghi mỗi lần. App thực tế chia mỗi yêu cầu ở mức 16 thanh ghi nên còn dư rất nhiều.

---

## 5. Vì sao phần này "đụng" vào firmware non-OS

**Phần cứng.** STM32H523 có TRNG và HASH (SHA-2), không có AES, và PKA chỉ bản giới hạn (ECDSA, không ECDH) mà ta coi như không dùng. Vậy:

| Việc | Làm bằng |
| --- | --- |
| Số ngẫu nhiên | TRNG phần cứng |
| SHA-256, HMAC, HKDF, PBKDF2 (giai đoạn 2) | khối HASH phần cứng |
| ECDH, ECDSA P-256 | phần mềm (micro-ecc) |
| ChaCha20-Poly1305 | phần mềm |
| CRC-32 của khối flash | phần mềm (CRC phần cứng của STM32 mặc định khác chuẩn ISO-HDLC) |

**Thời gian.** ICD ước 150–800 ms cho cả handshake, bản trao đổi với App ước 150–350 ms. **Chưa đo trên H523**; cần đo bằng bộ đếm chu kỳ (DWT).

**Vì sao thời gian là chuyện lớn.** Firmware chạy super-loop: mỗi vòng engine, supervisor IWDG, bộ phân tích AT, log, rồi `host_service` (Wi-Fi, MQTT, Modbus TCP). Nếu handshake chạy ngay trong vòng chính thì trong thời gian đó **không vòng nào khác chạy**. Hệ quả cần xử lý:

- **Thời hạn trả lời của transport hiện là 500 ms**: câu trả lời Modbus già hơn mức đó bị bỏ và master chỉ thấy timeout. Handshake có thể vượt 500 ms nên phải cho phép riêng (≥ 2000 ms cho SubFC `0x01`, giữ 450 ms cho còn lại). Ghi chú: các chi tiết transport này tôi lấy từ phiên làm việc trước, chưa đọc lại trong phiên này.
- **Watchdog:** thời hạn IWDG chưa đọc; nếu ngắn hơn thời gian ECC phải chia nhỏ phép tính hoặc nạp lại watchdog trong lúc tính.
- App đã chốt timeout: 2500 ms cho handshake, 450 ms cho dữ liệu.

---

## 6. Khối bảo mật 256 B trong flash

Mỗi board lúc xuất xưởng được nạp một khối 256 B, gồm khóa riêng của thiết bị và chứng chỉ do Root CA ký. Đây là "căn cước" của board.

| Offset | Trường | Kích thước |
| --- | --- | --- |
| `0x00` | magic "SPLC" | 4 B |
| `0x04` | `strict_security_enforced` | 1 B |
| `0x05..0x07` | dự trữ `0x00` | 3 B |
| `0x08` | `device_privkey` | 32 B |
| `0x28` | `device_cert` | 144 B |
| `0xB8..0xE7` | salt + hash mật khẩu (`0xFF` nếu chưa đặt) | 48 B |
| `0xE8..0xFB` | dự trữ `0xFF` | 20 B |
| `0xFC..0xFF` | CRC-32 (ISO-HDLC, little-endian) | 4 B |

**Nằm ở đâu và tại sao.** Một sector flash riêng 8 KB ở `0x08032000..0x08033FFF`, khối ở đầu sector. Không dùng OTP vì (theo ghi chú trong ICD) OTP không bị xóa khi hạ mức bảo vệ chip, khóa sẽ còn đọc được; sector flash thì bị xóa.

**Hai lớp khóa phần cứng, mỗi lớp chặn một việc khác nhau:**

- **Write Protection cho sector:** chặn *chính firmware* (kể cả lỗi hay bị khai thác) ghi hoặc xóa khối. Tác dụng chống phá hoại.
- **`PRODUCT_STATE` Closed/Locked + Debug Authentication** (tên mức bảo vệ của dòng H5, thay cho RDP): chặn người ngoài dùng SWD/JTAG đọc khóa riêng ra. Nếu lộ khóa riêng, kẻ khác chép được cả khóa lẫn chứng chỉ sang board khác và board đó qua mặt được Studio.

Chưa xác minh: Write Protection của H523 có áp theo từng sector 8 KB không, và chi tiết chuyển `PRODUCT_STATE`.

**Quy trình xưởng.** Nạp firmware (chip ở `Open`) → ghi khối 256 B → **đọc lại kiểm CRC** → bật Write Protection → kiểm tra FAT → Debug Authentication + chuyển `PRODUCT_STATE` sang Closed/Locked. Thứ tự có lý do: sau Closed không sửa được nữa, nên mọi kiểm tra phải xong trước.

**Lúc khởi động firmware phân biệt 3 trường hợp:**

| Nội dung khối | Ý nghĩa | Hành vi |
| --- | --- | --- |
| Toàn `0xFF` | Chưa nạp xưởng (flash xóa trắng là `0xFF`): mạch dev | Modbus thường chạy |
| Đúng magic và đúng CRC | Đã nạp xưởng | Áp cờ `strict_security_enforced` |
| Khác `0xFF` nhưng sai magic hoặc CRC | Khối hỏng hoặc bị can thiệp | **Fail-Safe**: từ chối Modbus plaintext; engine và MQTT vẫn chạy |

Vì sao trường hợp cuối không "hạ về plaintext cho dễ dùng": nếu hạ, chỉ cần làm hỏng vài bit của khối là kẻ tấn công tắt được toàn bộ bảo mật. Từ chối plaintext là hướng an toàn.

Một hệ quả cần biết: board bị hạ `PRODUCT_STATE` (khối bị xóa) sẽ trở thành board "dev" chạy plaintext, nhưng nó **mất luôn khóa và chứng chỉ**, nên không giả danh được thiết bị chính hãng.

**CRC-32 ở đây chỉ phát hiện hỏng** (bit lật, ghi dở), không phải chống giả mạo. Chống giả mạo là việc của chữ ký trong chứng chỉ.

---

## 7. Các lớp phòng thủ còn lại

- **Silent Drop.** Khi bật strict hoặc đang trong phiên, gói sai `vendor_token` hoặc sai tag bị bỏ im lặng, không trả lời để kẻ tấn công không biết đã sai ở đâu. (Lưu ý: ICD còn định nghĩa `status_code = 0x01 Invalid Token` trong `HandshakeResp`; hai chỗ này hơi lệch nhau, chưa rõ App xử lý thế nào khi MCU im lặng.)
- **Khóa 5 giây.** 3 lần bắt tay sai trong 10 giây ⇒ khóa cổng 5 giây. Trên Modbus TCP: ngắt kết nối hiện tại và từ chối kết nối mới trong 5 giây. Module Wi-Fi chỉ có một liên kết nên có hai cách (đóng rồi mở lại cổng nghe, hoặc hoãn việc chấp nhận kết nối). Tôi nghiêng về cách hoãn vì ít rủi ro, **nhưng đây là giả thuyết, chưa đo**. Cách đóng/mở có nhánh lỗi mà code tự ghi là chưa kiểm phần cứng.
- **Xóa khóa trong RAM.** Mất kết nối hoặc đóng cổng thì xóa `SessionKey` và `SharedSecret` (ICD mục 6).
- **Kiểm tag trước, cập nhật bộ đếm sau.** Gói giả có `packet_counter` rất lớn mà tag sai không được làm lệch bộ đếm. Quy tắc đã chốt: chấp nhận khi `packet_counter ≥` số mong đợi **và** tag hợp lệ, rồi đặt số mong đợi = `packet_counter + 1`. Dùng `≥` thay vì `==` để một gói bị mất giữa đường không làm phiên kẹt (đây là suy luận của tôi về lý do, chưa hỏi App).
- **Không tin bản rõ trước khi kiểm tag.** Phải xác minh Poly1305 xong mới được dùng nội dung giải mã.
- **`vendor_token` là lớp lọc yếu.** Khóa đối xứng nằm trong firmware; nếu chip còn `Open` thì có thể đọc ra. Khóa Dev nằm trong kho mã nội bộ chỉ cho bàn test; khóa sản xuất nằm ngoài kho mã, build sản xuất phải báo lỗi nếu trùng khóa Dev. Trộn XOR chỉ làm khó đọc lướt, không tính là bảo vệ.

---

## 8. Mật khẩu PLC (giai đoạn 2, chưa chốt)

Mục đích: khóa đọc ngược rule và cấu hình của khách. Lệnh con `0x10` (mở khóa), `0x11` (đặt mật khẩu), `0x12` (xóa mật khẩu), đi **bên trong** đường hầm đã mã hóa. Mật khẩu không lưu rõ: lưu `salt + hash` (48 B ở `0xB8..0xE7`). Hash dùng PBKDF2-HMAC-SHA256 với 1000 vòng (chậm có chủ ý để dò mật khẩu khó hơn; ICD dùng khối HASH phần cứng để chạy nhanh).

**Giai đoạn 1** chưa làm: nhận `0x10..0x12` thì trả **`0x06` NOT\_SUPPORTED**. Không được trả `0x00` vì App sẽ tưởng đã đặt mật khẩu và khách tưởng dữ liệu đã được khóa, trong khi thực tế không.

**Chưa chốt cho giai đoạn 2:** mật khẩu nạp cố định ở xưởng hay cho người dùng đổi sau xuất xưởng. Nếu nạp cố định (giữ Write Protection): `0x10` và `0x12` trả `0x06` vĩnh viễn, mật khẩu lộ thì **không thu hồi được**. Nếu cho đổi: phải ghi vào flash sau xuất xưởng, tức bỏ Write Protection hoặc dùng thêm vùng, và mất lớp chống phá hoại phần cứng. Phương án "section trong Config" đã loại vì Config chỉ một bản, bị `FACTORY_RESET` xóa và gắn với `deploy_id`, nên mất điện giữa chừng Deploy có thể mất hash. Chưa hỏi App.

---

## 9. Kiểm tra bằng golden vector

Mỗi vector có đầu vào cố định và đầu ra bắt buộc, để firmware, thư viện C++ và Studio so khớp từng bit:

| Vector | Kiểm cái gì | Dùng để |
| --- | --- | --- |
| V0 | ECDH P-256 (khóa tạm cho sẵn ⇒ SharedSecret cố định) | kiểm micro-ecc |
| V1 | HKDF-SHA256 (ra SessionKey 32 B + SessionID 4 B) | kiểm HKDF trên HASH phần cứng |
| V2 | Đóng gói ChaCha20-Poly1305 (ciphertext + tag) | kiểm AEAD và nonce, AAD |
| V3 | `vendor_token` | kiểm HMAC |
| V4 | CRC-32 khối 256 B (`0xD5E47684`) | kiểm CRC ISO-HDLC |

Tình trạng: ngày 07/12/2026 V0, V2, V3, V4 được tính lại bằng thư viện Python chuẩn và khớp ICD (V2 sau khi sửa CRC16 thành `87 A0`); V1 đã kiểm ở phiên trước. **Chưa vector nào chạy trên firmware** vì code chưa viết. Nên coi đây là bài kiểm đầu tiên khi viết code: chưa qua V0–V4 thì chưa thử handshake thật.

---

## 10. Những điều chưa biết

- Thời gian handshake thật trên H523; thời hạn watchdog; dung lượng micro-ecc + ChaCha20-Poly1305 (ước 14–25 KB, chưa đo; còn trống 43,7 KB tới mốc 200 KB).
- Hành vi module Wi-Fi khi đóng kết nối và từ chối kết nối mới trong 5 giây.
- Khung FC `0x64` thật (257 B) đi qua transport trên phần cứng.
- Write Protection theo sector và quy trình `PRODUCT_STATE` trên H523.
- Mật khẩu PLC giai đoạn 2.
- Cách cập nhật firmware trên board đã Closed/Locked mà không đụng khối bảo mật.

## 11. Thuật ngữ nhanh

| Thuật ngữ | Nghĩa |
| --- | --- |
| AEAD | mã hóa kèm xác thực (bản mã + tag) |
| AAD | dữ liệu đi kèm: không mã hóa nhưng được xác thực |
| Nonce | số dùng một lần cho mỗi gói; không được lặp với cùng khóa |
| Ephemeral | khóa tạm, sinh mới mỗi phiên |
| Forward secrecy | lộ khóa sau này không giải mã được phiên cũ |
| Root CA | gốc tin cậy; khóa riêng nằm offline, khóa công khai nhúng trong Studio |
| Cert | chứng chỉ: khóa công khai của thiết bị + chữ ký của Root CA |
| Silent Drop | bỏ gói mà không trả lời |
| Replay | phát lại gói đã ghi |
| PRODUCT\_STATE | trạng thái vòng đời bảo vệ chip của STM32H5 (Open, Closed, Locked...) |
| Fail-Safe | khi nghi ngờ thì chọn hướng an toàn (từ chối plaintext) |