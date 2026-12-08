# Thiết kế firmware cho lớp bảo mật đường truyền (SPLC-SPEC-SECURITY-001 v2.0)

Bản trao đổi giữa Firmware và App. Cập nhật: 08/12/2026.
Trạng thái: các điểm chính đã thống nhất (mục 3). Mật khẩu PLC giai đoạn 2 **chưa chốt**. **Chưa có dòng code nào được viết cho phần này**; mọi con số hiệu năng và dung lượng dưới đây là ước lượng hoặc tính toán, chưa đo trên thiết bị.

Cập nhật 08/12/2026: (1) mục 2 thêm danh sách khối phần cứng **không có** trên H523, kèm nguồn; (2) mục 4.1 ghi kết quả thử `PRODUCT_STATE` Closed trên một board dev: chip Closed vẫn cho đọc, xóa, ghi flash qua USB DFU khi vào DFU bằng đường nhảy trong firmware; (3) mục 8, 10, 11 sửa theo kết quả đó. Quy ước thẻ: [ĐỌC] đọc từ tài liệu hoặc code; [ĐO] có số liệu từ board; [SUY LUẬN]; [CHƯA XÁC MINH]; [CHỐT] đã thống nhất.

## 1. Phạm vi

- Thiết bị: STM32H523CCU6 (flash 256 KB). Firmware chạy vòng lặp đơn, không dùng RTOS.
- Lớp bảo mật bọc trước bộ parser Modbus hiện có, qua FC 0x64, đúng như ICD v2.0.
- Áp dụng cho các kênh có trong ICD. Modbus TCP của firmware chỉ phục vụ **1 client** tại một thời điểm, nên chỉ có một phiên bảo mật cùng lúc trên kênh này.
- Giai đoạn 1: chưa làm lệnh mật khẩu PLC (SubCmd 0x10..0x12). Làm ở giai đoạn 2.

## 2. Ràng buộc phần cứng

H523 là bản không crypto của dòng H5 (khác H533) [N1][N2][N3][N8].

### 2.1. Có trên H523

| Khối | Có trên H523 | Cách dùng | Nguồn |
|---|---|---|---|
| TRNG | Có (chuẩn NIST SP800-90B; chứng nhận entropy E283 chung cho H523/H533) | Phần cứng: `mcu_salt`, khóa tạm ECDH, số ngẫu nhiên khi ký. Quy tắc từ tài liệu NIST: sau khi đọc `RNG_DR` phải kiểm bit 2 (`SECS`) của `RNG_SR`; nếu bật thì bỏ số đó | [N4][N7] |
| HASH | Có (SHA-2; trang ST ghi thêm SHA-1 và SHA-3) | Phần cứng: SHA-256, HMAC, HKDF, PBKDF2 (giai đoạn 2) | [N4] |
| PKA | **Không rõ.** Datasheet ghi chỉ kiểm chữ ký ECDSA [N4]; nhân viên ST trả lời trên diễn đàn là H523 không hỗ trợ PKA, chỉ H533 [N6]; CubeMX vẫn cho chọn module PKA [N6] | Không dùng: ký ECDSA và ECDH làm bằng phần mềm (micro-ecc). Kết luận này đúng với cả hai cách hiểu | [N4][N6] |
| Product State, Debug Authentication | Có | Xem mục 4 | [N3] |
| TrustZone, HDP, Option byte keys (secure storage), SFI, SBSFU bản MCUboot (có TrustZone) | Có theo bảng ST (dự án đang tắt TrustZone, `TZEN = 0xC3`) | Chưa dùng | [N3] |

### 2.2. Không có trên H523

| Khối | Tình trạng | Nguồn |
|---|---|---|
| AES, SAES (phần cứng) | Không. AN5959 ghi "N/A" cho H523 và "hardware crypto: AES, PKA, SAES, OTFDEC" cho H533; wiki ST ghi H523 chỉ có thư viện phần mềm | [N2][N3][N5] |
| OTFDEC (giải mã flash tức thời) | Không | [N1][N2] |
| ST-iROT (STiRoT) | Không | [N1][N3] |
| Secure Manager, TF-M, SFIx, SBSFU legacy | Không (bảng ST ghi "No") | [N3] |
| RDP kiểu cũ | Không; Product State thay thế | [N3] |
| ECDSA ký và ECDH bằng phần cứng | Không (PKA, nếu có, chỉ kiểm chữ ký) | [N4] |
| Thư viện crypto của ST | Hoàn toàn bằng phần mềm, không dùng bộ tăng tốc (nhân viên ST) | [N6] |
| HUK (khóa duy nhất phần cứng) | [CHƯA XÁC MINH]: wiki chỉ nhắc HUK ở bảng Product State chung của dòng H5; chưa có nguồn riêng cho H523 | [N3] |

**Hệ quả cho thiết kế:**

- ECDH P-256, ECDSA ký và ChaCha20-Poly1305 làm bằng phần mềm (micro-ecc cho P-256).
- Không có AES hay OTFDEC nên **không mã hóa flash hoặc mã hóa rule bằng phần cứng được**; mọi mã hóa dữ liệu lưu trong flash phải bằng phần mềm, cộng thêm vào dung lượng mục 9 và RAM (số bạn cung cấp: code 161 KB, RAM dùng 88 KB trên 272 KB).
- Hướng bảo vệ chất xám (IP) mà ST ghi cho H523 là cách ly TrustZone giữa vùng secure và non-secure [N3, mục 2.3.1]. Với H503 thì wiki ghi trạng thái Closed là bảo vệ nội dung khỏi bên ngoài; **không ghi câu đó cho H523**. Bài ST về Product State mô tả Closed là chặn truy cập qua cổng debug [N8]. [ĐO] ở mục 4.1 phù hợp với điều này (TrustZone tắt, DFU vẫn đọc được flash). Chưa thử bật TrustZone trên board.
- Bản ICD 15 phía App đối chiếu ngày 07/12/2026 vẫn ghi PKA và RDP2; cần cập nhật theo mục 3 và mục 10.

### 2.3. Nguồn và độ tin cậy

Cột "Đọc lại 08/12" cho biết nguồn nào tôi đã mở và đối chiếu trong phiên này.

| Mã | Đọc lại 08/12 | Nguồn | Nội dung liên quan |
|---|---|---|---|
| N1 | Chưa | Trang sản phẩm ST STM32H523/H533: https://www.st.com/content/st_com/en/products/microcontrollers-microprocessors/stm32-32-bit-arm-cortex-mcus/stm32-high-performance-mcus/stm32h5-series/stm32h523-533.html | Dòng H533 có thêm bộ tăng tốc mã hóa (AES, PKA, OTFDEC) và ST-iROT |
| N2 | Chưa | ST AN5959 (chuyển đổi trong dòng H5): https://www.st.com/resource/en/application_note/an5959-migrating-within-the-stm32h5-mcus-stmicroelectronics.pdf | Bảng 2: H523 không có hardware crypto; H533 có AES, PKA, SAES, OTFDEC |
| N3 | **Có** (bản lưu 25/10/2026; wiki duyệt 24/06/2026) | Wiki ST "Security features on STM32H5 MCUs": https://wiki.st.com/stm32mcu/wiki/Security:Security_features_on_STM32H5_MCUs | Bảng theo dòng H5: H523 có Product State, Debug Authentication, SFI, Secure storage, SBSFU MCUboot; không có STiRoT, TF-M, Secure Manager, SFIx, SBSFU legacy, Legacy RDP. Mục Cryptography: H523 chỉ có thư viện phần mềm. Mục 2.3.1 (IP protection) |
| N4 | Chưa | Datasheet DS14540 STM32H523xx Rev 1 (04/2024), bản sao của nhà phân phối: https://docs.rs-online.com/6bac/A700000012489502.pdf ; trang ST: https://www.st.com/en/microcontrollers-microprocessors/stm32h523re.html và https://www.st.com/en/microcontrollers-microprocessors/stm32h523cc.html | Danh sách tính năng: PKA kiểm chữ ký ECDSA, HASH, TRNG NIST SP800-90B, debug authentication, ID duy nhất 96 bit (theo phiên trước) |
| N5 | Chưa | ST Community "STM32H523 and AES HAL": https://community.st.com/stm32cubemx-mcus-29/stm32h523-and-aes-hal-144746 | Nhân viên ST: theo DS14540 H523 không hỗ trợ AES (theo phiên trước) |
| N6 | **Có** | ST Community "GTZC and PKA privileged config": https://community.st.com/stm32-mcus-security-36/gtzc-and-pka-privileged-config-145071 | Nhân viên ST (07/01/2025): H523 không hỗ trợ PKA, chỉ H533; CubeMX vẫn hiện PKA; thư viện crypto của ST là phần mềm hoàn toàn. Câu "PKA giới hạn ECDSA" **không thấy** trong phần đã đọc (có phần trả lời bị ẩn) |
| N7 | Chưa | NIST CMVP, entropy certificate E283: https://csrc.nist.gov/CSRC/media/projects/cryptographic-module-validation-program/documents/entropy/E283_PublicUse.pdf | TRNG H523/H533; quy tắc kiểm bit `SECS` (theo phiên trước) |
| N8 | **Có** (phần trích từ kết quả tìm kiếm) | ST Community, bài của D.Botelho (12/08/2024) "How to enable RDP-like product state flash protection in STM32H5 microcontrollers": https://community.st.com/t5/stm32-mcus/how-to-enable-rdp-like-product-state-flash-protection-in-stm32h5/ta-p/708082 | Quy trình ST-LINK, PRODUCT_STATE 0x17 rồi 0x72; H523 nằm trong nhóm không crypto; Closed chặn truy cập qua cổng debug nhưng cho regression; regression xóa flash và SRAM2 |
| N9 | **Có** | Kho STM32CubeH5, file mẫu `Projects/STM32H573I-DK/ROT_Provisioning/DA/Config/DA_ConfigWithPassword.xml` (đã clone): https://github.com/STMicroelectronics/STM32CubeH5 | Mẫu có `DoEncryption = 1` (phải đổi 0 cho H523) và mật khẩu mẫu công khai `0123456789012345`; không dùng mật khẩu này cho sản phẩm |
| N10 | **Có** | ST Community "Problems with STM32H5 debug authentication": https://community.st.com/t5/stm32-mcus-security/problems-with-stm32h5-debug-authentication/td-p/900465 | Người dùng: Nucleo-H533 regression được; H523 chuyển Closed được nhưng Discover luôn lỗi, "2 boards bricked"; hỏi ST-LINK V3 hay V2 (phần trả lời của ST chưa đọc) |
| N11 | **Có** | ST Community "STM32CubeProgrammer Debug Authentication Discover Does Not Work" (H562): https://community.st.com/stm32cubeprogrammer-mcus-30/stm32cubeprogrammer-debug-authentication-discover-does-not-work-157973 | Bài gốc ghi "Solved" nhưng cho lỗi khác ("Failed to communicate with target"): ST khuyên dùng CubeProgrammer 64-bit (DA không chạy trên Windows 32-bit) và kiểm dây NRST giữa ST-LINK và chip. Bài của người dùng sau (20/08/2026) có đúng lỗi `Unable to detect DBGMCU Mailbox` với ST-LINK/V2, **chưa có trả lời** |
| N12 | **Có** | ST Community "How to replace .obk for STM32H523": https://community.st.com/stm32-mcus-security-36/how-to-replace-obk-for-stm32h523-147980 | Nhân viên ST: mất khóa riêng ứng với DA_Config.obk thì không mở lại được chip; "không có cách bật bootloader nếu đã đóng chip" (theo boot mode trong reference manual) |

Ghi chú về độ tin cậy:
- Việc **không có AES** dựa trên N2, N3 và N5; N3 đã đọc lại. Cũng ở N5, người của ST nói phần AES trong RM0481 không ghi loại trừ H523; **chưa đọc RM0481**.
- ST **không nhất quán** về PKA (N4 và N6 khác nhau, CubeMX vẫn hiện PKA). Thiết kế coi PKA là không dùng.
- Datasheet N4 là bản sao ngoài tên miền ST; chưa đọc lại trong phiên này.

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

### 4.1. Kết quả thử Closed trên board dev (08/12/2026) [ĐO]

Nguồn số liệu: báo cáo của người thử trong phiên làm việc 08/12/2026. Log DFU gốc chưa đưa vào tài liệu này; chỉ hai lệnh Discover ở cuối bảng có log đầy đủ trong phiên.

Điều kiện: một board dev STM32H523 (CubeProgrammer v2.22.0, probe ST-LINK/V2 firmware `V2J46S7`), `TZEN = 0xC3` (TrustZone tắt), **Write Protection chưa bật**, firmware non_os. Đã làm theo quy trình ST (nạp firmware khi Open, `PRODUCT_STATE` 0x17, nạp `.obk` với `DoEncryption = 0`, rồi 0x72) [N8][N9]. Đọc lại qua USB DFU: `PRODUCT_STATE = 0x72`.

| Việc thử | Kết quả |
|---|---|
| Kết nối SWD bằng ST-LINK khi Closed | Không kết nối được (đúng với Closed) |
| Vào USB DFU (bootloader ROM) bằng **đường nhảy trong firmware**: giữ PA0 từ 7 000 ms (`splc_boot_button_port.c`, tắt bằng `SPLC_BOOT_BTN_ENABLE=0`). Không dùng chân BOOT | Vào được; PC thấy thiết bị DFU (VID `0x0483`, PID `0xDF11`) |
| Đọc option bytes qua DFU | Đọc được; `PRODUCT_STATE 0x72` |
| Đọc flash qua DFU | Đọc được. Đọc cả 256 KB: 161 008 byte đầu **trùng khít** file build (0 byte khác); phần sau vẫn có dữ liệu khác `0xFF`, chưa xác định vị trí. (Mục 9 ghi bản build gần nhất 161 036 B, lệch 28 B; chưa rõ do hai bản build khác nhau hay do ghi nhầm) |
| Xóa flash qua DFU | Xóa được: 32 byte đầu thành `0xFF`, `PRODUCT_STATE` vẫn 0x72 |
| Nạp lại firmware non_os qua DFU | Nạp được và firmware chạy như trước (người thử báo, chưa có log) |
| Debug Authentication, Discover (`debugauth=2`) khi chip ở 0x17 | Ra giá trị rác (integrity `0x4420`, có "Timeout while receiving response"), không dùng được để kiểm |
| Discover khi chip ở 0x72, `mode=HOTPLUG` và `mode=UR reset=HWrst` | Lỗi `Unable to detect DBGMCU Mailbox` (log đầy đủ trong phiên, cả hai lần giống hệt) |
| Regression bằng `password.bin` | **Chưa làm được**, nên chưa kiểm chứng |

**Kết luận từ số đo:** trên board này, `PRODUCT_STATE = Closed` (TrustZone tắt, Write Protection tắt) **chỉ chặn SWD**; nó không chặn đọc, xóa, ghi flash qua USB DFU **khi vào DFU bằng đường nhảy của firmware**. Người có board và cáp USB chép được toàn bộ firmware và nạp firmware khác.

**Đối chiếu với tài liệu ST:**
- ST mô tả Closed là chặn truy cập qua cổng debug [N8]; bài đó không nói gì về bootloader ROM khi firmware tự nhảy vào.
- Nhân viên ST nói với người dùng H523 rằng đã đóng chip thì **không có cách bật bootloader** theo boot mode [N12]. Điều này không mâu thuẫn với [ĐO] ở trên vì đường vào của board này là lệnh nhảy từ firmware, không phải boot mode. [SUY LUẬN, chưa thử]: tắt `SPLC_BOOT_BTN_ENABLE` có thể đóng đường vào DFU duy nhất, nhưng chưa biết còn đường nào khác không.

**Điều chưa biết (chưa thử):**
- Đọc riêng sector bảo mật, và khi Write Protection bật thì đọc, xóa, ghi qua DFU ra sao.
- Tắt `SPLC_BOOT_BTN_ENABLE` thì còn đường vào bootloader ROM khác không (chân BOOT0, flash trống). Cũng phải tính: tắt đường nhảy thì không còn cách cập nhật firmware tại hiện trường qua DFU.
- Bật TrustZone (`TZEN`) có chặn DFU đọc vùng secure không.
- Nguyên nhân Discover lỗi: probe ST-LINK/V2, dây NRST (chưa kiểm), CubeProgrammer có phải bản 64-bit không (chưa biết; ST nói DA không chạy trên Windows 32-bit [N11]), hay chính H523. Diễn đàn ST có người báo H523 đã đóng Closed mà Discover luôn lỗi, trong khi cùng quy trình chạy tốt trên Nucleo-H533 [N10]; lỗi `DBGMCU Mailbox` được báo với ST-LINK/V2 trên H562 và chưa có trả lời [N11]. Hai gợi ý từ ST ở bài "Solved" của N11 (bản 64-bit, dây NRST) là cho một lỗi khác, nhưng rẻ để thử.

**Đề xuất của firmware (chưa thống nhất với App):**
- Không đóng Closed trên board có giá trị cho đến khi regression được chứng minh chạy trên một board mẫu H523. Discover ở 0x17 không cho giá trị hợp lệ, nên **không kiểm được integrity trước khi đóng**. Mất khóa DA hoặc không regression được thì chip hỏng vĩnh viễn [N12].
- Không dùng Locked (0x5C): không regression được.
- Không dùng mật khẩu mẫu trong kho ST [N9].
- Khối `device_privkey` nằm trong flash đọc được qua DFU (mục 8): cần chốt cách bảo vệ trước khi coi quy trình xưởng ở trên là đủ.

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
- Việc trộn XOR nhẹ chỉ làm khó đọc lướt, không tính vào mức bảo vệ. Khóa vendor là khóa đối xứng nằm trong firmware, nên nếu chip chưa khóa đọc thì có thể bị trích xuất. Khả năng chống clone dựa vào ECDSA P-256 và việc giữ kín `device_privkey`. Việc `PRODUCT_STATE` Closed bảo vệ `device_privkey` khỏi bị đọc ra **chưa được chứng minh**: [ĐO] ở mục 4.1, chip Closed vẫn cho đọc flash qua USB DFU khi vào bằng đường nhảy của firmware. Nếu khối 256 B đọc được thì có thể chép sang board khác và qua mặt Studio; chưa kiểm riêng sector bảo mật.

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
8. Làm cho regression chạy được trên một board mẫu H523: kiểm CubeProgrammer là bản 64-bit, kiểm dây NRST (đo thông mạch, xem có mạch khác nối vào NRST không), thử ST-LINK V3 (mục 4.1). Chưa xong thì không đóng Closed trên board có giá trị.
9. Chốt mô hình bảo vệ `device_privkey` và firmware khi flash đọc được qua DFU: các hướng đã bàn (chưa chốt gì) gồm tắt đường nhảy PA0, kiểm Write Protection, bật TrustZone, buộc firmware vào chip bằng chữ ký do Root CA cấp. Mỗi hướng cần thử trên board dev trước.
10. Báo App về mục 4.1 vì quy trình xưởng (mục 4) và ICD 15 đang giả định Closed bảo vệ khóa riêng.

## 11. Chưa kiểm chứng

- Thời gian bắt tay thật, số KB flash thật, thời hạn watchdog.
- Khung FC 0x64 thật (257 B) đi qua transport trên phần cứng; handshake thật trên thiết bị.
- Hành vi khóa 5 giây trên module Wi-Fi (đóng kết nối, từ chối kết nối mới).
- PKA của H523: datasheet ghi chỉ kiểm chữ ký ECDSA, nhân viên ST nói không hỗ trợ PKA (mục 2); ký và ECDH vẫn làm bằng phần mềm; chưa đọc RM0481.
- Write Protection của H523 theo sector (chưa bật trên board đo); ánh xạ `PRODUCT_STATE` và Debug Authentication với các mức RDP cũ (bảng ST ghi Legacy RDP = No; ST ghi Closed tương đương RDP2 nhưng cho regression [N3][N8]).
- Hành vi cập nhật firmware trên thiết bị đã khóa mà không đụng sector bảo mật: trên board dev (Closed, Write Protection tắt) DFU xóa và ghi được [ĐO]; với Write Protection bật chưa thử.
- Debug Authentication và regression trên H523: chưa chạy được (mục 4.1); chưa biết do probe, dây NRST, bản CubeProgrammer hay chip.
- Đường vào bootloader ROM ngoài nút PA0 (BOOT0, flash trống); TrustZone bật có chặn DFU đọc vùng secure hay không.