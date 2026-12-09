# SPLC_SPEC_SECURITY_FIRMWARE: quyết định bảo mật phía firmware

Ngày soạn: 09/12/2026. Chip: STM32H523CCU6.
Nguồn chi tiết khung truyền: `15-SPLC_SPEC_SECURITY_001_SECURE_TRANSPORT_ICD.md` và `98-splc_secure_wire.h` (splc `6422a6a`).
Quy ước: mục 1 là đã thống nhất; mục 2 là CHỜ xác nhận; mục 3 là CHƯA chốt. Không tự chuyển mục khi chưa có xác nhận.

## 1. Đã thống nhất với team App

### Mật mã
- TRNG và HASH dùng phần cứng. ECDH, ECDSA P-256 (micro-ecc) và ChaCha20-Poly1305 làm bằng phần mềm.
- HKDF-SHA256: IKM = tọa độ X của ECDH (32 B), salt = app_salt || mcu_salt, info = "SPLC-SEC-V2-SESSION" (19 B).
- Ra 68 B: K_app_to_mcu(32) || K_mcu_to_app(32) || SessionID(4).
- Nonce = SessionID (LE) || packet_counter (8 B, LE). AAD = header 16 B.
- Nhận gói khi counter >= mong đợi VÀ tag đúng; sau đó mong đợi = counter + 1. Mỗi chiều một khóa, một bộ đếm.
- vendor_token = 8 byte đầu HMAC-SHA256(VendorSecret, app_salt || app_pubkey_xy).

### Khung và thời gian
- FC 0x64. SubFC: 0x01 yêu cầu bắt tay (92 B), 0x02 trả lời (148 B), 0x03 dữ liệu, 0x04 chứng chỉ (144 B).
- Ciphertext tối đa 216 B, SecurePayload tối đa 248 B, khung TCP tối đa 257 B.
- Timeout App: bắt tay 2 500 ms, dữ liệu 450 ms.
- MCU tính đồng bộ. Không gửi 0x01, 0x02 (mã dành riêng). Sai vendor_token thì bỏ im lặng.
- Quá timeout bắt tay: App bắt tay lại từ đầu với khóa tạm và app_salt mới.
- Silent Drop (khi strict hoặc đang có phiên): sai vendor_token hoặc sai tag.
- Mỗi lần tối đa 105 thanh ghi (FC 0x03), 103 thanh ghi (FC 0x10).
- Sai 3 lần liên tiếp trong 10 s: khóa 5 s (cách làm trên TCP do firmware chọn).

### Khối bảo mật 256 B tại 0x08032000 (sector riêng 8 KB)
- magic "SPLC" (0x53504C43), strict, device_privkey 32 B, device_cert 144 B, reserved_tail 68 B = 0xFF.
- CRC-32/ISO-HDLC trên 0x00..0xFB, lưu LE tại 0xFC..0xFF.
- Hợp lệ (magic, CRC, UID khớp): áp dụng cờ strict.
- Toàn 0xFF: chưa nạp xưởng, Modbus thường.
- Còn lại: Fail-Safe, từ chối giao tiếp Modbus/cấu hình; engine và MQTT vẫn chạy.
- Nạp xưởng bằng tool riêng của App: ghi 256 B, đọc lại kiểm CRC, bật Write Protection, FAT đạt, rồi mới đổi PRODUCT_STATE.
- Không dùng OTP cho khóa riêng. Phần 0xB8..0xFB không chứa mật khẩu.

### Khóa vendor
- Khóa Dev chỉ dùng cho bàn test. Khóa sản xuất nằm ngoài kho mã; build sản xuất phải lỗi nếu trùng khóa Dev.
- Trộn XOR không tính là bảo vệ. Không ghi khóa vào tài liệu.

### Giai đoạn 1
- SubCmd 0x10..0x12 trả 0x06, tuyệt đối không trả 0x00. HandshakeResp trả status 0x00.

### Golden vector
- V0..V4 ở mục 8 của ICD.

## 2. Dữ liệu ký khi bắt tay: theo ICD mục 6.3 (162 B)
Chủ dự án firmware quyết ngày 09/12/2026: làm theo ICD bản mới nhất.

app_salt(16) || mcu_salt(16) || mcu_pubkey_xy(64) || app_pubkey_xy(64) || status_code(1) || version(1)

Ký ECDSA P-256 trên SHA-256, chữ ký r || s 64 B.
- Firmware hiểu version = protocol_version = 0x02 (suy luận, ICD không nói rõ).
- Còn lệch: ICD mục 4.3 và code App trên paa_bot `1702803` vẫn là 160 B. App cần sửa, nếu không bắt tay sẽ hỏng.
- Chưa có golden vector cho chữ ký này.

## 3. CHƯA chốt
- Mật khẩu PLC giai đoạn 2 (ICD đề xuất lưu ở sector Config; firmware chưa đồng ý).
- Closed hay Locked cho bản sản xuất.
- Bảo vệ khóa riêng và firmware khi flash đọc được qua DFU: chưa có giải pháp.
- Cập nhật firmware ngoài hiện trường.
- Vị trí code bảo mật và cách chia sẻ giữa splc và mesh_wf.
- Bản micro-ecc: splc đang dùng bản chưa phát hành 13d27b5; phương án khác là v1.2.

- Câu hỏi còn mở với App: "mất kết nối > 500 ms thì xóa khóa" áp dụng trên TCP thế nào; giai đoạn 2 App lấy salt mật khẩu bằng cách nào; `dev_root_ca_priv.pem` trong thư mục phát hành tool xưởng là khóa dev hay khóa thật.

## 4. Hiện trạng đã kiểm (09/12/2026)
- splc `services/plc_secure`: test PC 0 lỗi; chưa nối vào build firmware.
- Linker 200 KB ở splc và mesh_wf non_os (`0d515db`).
- Đo trên H523 250 MHz, mesh_wf non_os, micro-ecc bản của splc, chậm nhất 3 lần:
  tạo khóa 4 046 us, ECDH 4 051 us, ký 4 511 us. Chưa đo cả lần bắt tay.
- Chip dev ở Closed: SWD không vào được, nạp qua USB DFU (giữ PA0 7 s), flash đọc được qua DFU.
- Debug Authentication regression chưa làm được: KHÔNG đóng Closed chip khác. Không dùng Locked.

## 5. Còn nợ
- Kho Wi-Fi của mesh_wf nghi trùng sector Config 0x08034000 (chưa kiểm).
- Kiểm bit SECS của RNG_SR khi viết TRNG.
- Kiểm thời hạn chờ transport (500 ms), frame_check và bộ đệm 260 B cho FC 0x64.
- Kiểm micro-ecc về lộ khóa qua thời gian chạy.

## 6. Phần cứng H523 (giữ lại từ tài liệu thiết kế cũ)
- Không có AES, SAES, OTFDEC, ST-iROT. Không mã hóa flash bằng phần cứng được.
- PKA: nguồn ST không nhất quán; thiết kế không dùng.
- Sau khi đọc RNG_DR phải kiểm SECS; bật thì bỏ số đó.
- CRC-32 của khối bảo mật tính bằng phần mềm.
- Nguồn:
  - https://wiki.st.com/stm32mcu/wiki/Security:Security_features_on_STM32H5_MCUs
  - https://www.st.com/resource/en/application_note/an5959-migrating-within-the-stm32h5-mcus-stmicroelectronics.pdf
  - https://community.st.com/stm32-mcus-security-36/gtzc-and-pka-privileged-config-145071
  - https://csrc.nist.gov/CSRC/media/projects/cryptographic-module-validation-program/documents/entropy/E283_PublicUse.pdf

## 7. Kết quả thử Closed (08/12/2026, một board dev)
Điều kiện: CubeProgrammer v2.22.0, ST-LINK/V2 V2J46S7, TrustZone tắt, Write Protection tắt.
- SWD không kết nối được.
- Vào DFU bằng đường nhảy PA0: đọc cả 256 KB được (161 008 B đầu trùng file build), xóa được; ghi lại firmware được (người thử báo, không có log).
- Discover khi 0x72 lỗi "Unable to detect DBGMCU Mailbox"; khi 0x17 ra giá trị rác. Regression chưa làm được.
- Chưa thử: Write Protection bật, TrustZone bật, tắt đường nhảy PA0, BOOT0, flash trống.
- Chưa kiểm: CubeProgrammer bản 64-bit, dây NRST, ST-LINK V3.
- Mất khóa DA hoặc không regression được thì có thể mất chip. Không dùng mật khẩu mẫu của ST.
- Cho H523, DA_Config dùng DoEncryption = 0.
- Tham khảo:
  - https://community.st.com/t5/stm32-mcus-security/problems-with-stm32h5-debug-authentication/td-p/900465
  - https://community.st.com/stm32-mcus-security-36/how-to-replace-obk-for-stm32h523-147980
- Firmware từng đề xuất Locked cho bản sản xuất; chưa thống nhất, chưa kiểm là Locked chặn được DFU. Chỉ thử trên board chấp nhận bỏ.

## 8. Tài liệu cũ
`simplify/security/security.md` đã LỖI THỜI (HKDF 36 B, khối 256 B kiểu cũ, ký 160 B). Không dùng để viết code.