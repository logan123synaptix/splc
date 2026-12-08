# SPLC-SPEC-SECURITY-001: SynaptiX Secure Transport & Mutual Ecosystem Authentication Protocol (Wire Contract ICD)

**Tài liệu:** `SPLC-SPEC-SECURITY-001`  
**Phiên bản:** `2.0` (Nâng cấp Asymmetric Factory PKI & Modbus FC `0x64` Encapsulation)  
**Trạng thái:** `OFFICIAL SPECIFICATION`  
**Tiêu chuẩn liên quan:** `IEC 62443-4-2` (An ninh mạng Hệ thống Tự động hóa Công nghiệp), `RFC 8439` (ChaCha20-Poly1305 AEAD), `NIST SP 800-56A Rev 3` (ECDH P-256), `FIPS 186-5` (ECDSA P-256), `RFC 5869` (HKDF-SHA256)  
**Đối tượng:** Kỹ sư Firmware STM32 (C/C++), Kỹ sư Phần mềm SynaptiX Studio (`.NET 8 C#` & `SimplePLC.NativeSecurity.dll`)  
**Tài liệu kiến trúc liên quan:** [`09-SPLC_SPEC_APP_SECURITY_AND_ANTI_CLONE_ARCHITECTURE.md`](../01-architecture/09-SPLC_SPEC_APP_SECURITY_AND_ANTI_CLONE_ARCHITECTURE.md)

---

## 1. Mục Đích & Bối Cảnh Bảo Vệ (Threat Modeling & Objectives)

Hệ sinh thái tự động hóa **SynaptiX** bao gồm phần mềm lập trình **SynaptiX IDE (SimplePLC Studio)** và dòng điều khiển biên công nghiệp chạy trên nền vi điều khiển **STM32 MCU**.

Tiêu chuẩn **SPLC-SPEC-SECURITY-001 v2.0** xác lập giao thức truyền thông an ninh khép kín đáp ứng **4 mục tiêu cốt lõi**:

1. **Che giấu tuyệt đối giao thức (Dark Tunnel / Anti-Sniffing):**
   - Toàn bộ dữ liệu kênh kỹ thuật `IDE ↔ PLC` (nạp rule 32-byte, cấu hình MQTT/WiFi/DTU, Live Watch, Diagnostics) được mã hóa bằng **ChaCha20-Poly1305 AEAD** với khóa phiên tạm thời (**Forward Secrecy**).
2. **Khóa chống phần cứng nhái bằng PKI Bất đối xứng (Asymmetric Anti-Hardware Cloning):**
   - Nâng cấp từ v1.0: Thay thế khóa đối xứng `MASTER_PRODUCTION_KEY` bằng **Factory Root CA (ECDSA P-256)**.
   - SynaptiX IDE chỉ nhúng **Root CA Public Key** trong `SimplePLC.NativeSecurity.dll`. Ngay cả khi đối thủ dịch ngược hoàn toàn App, họ cũng **không thể tạo chứng chỉ giả cho bo mạch clone**.
3. **Khóa chống ứng dụng lạ & Bảo vệ IP khách hàng (Anti-Unauthorized App & PLC Password):**
   - MCU xác thực App qua `vendor_token` (tính trong Native C++ DLL). Gói tin không hợp lệ bị **Silent Drop**.
   - Hỗ trợ **PLC Access Password** (tùy chọn) bên trong Secure Tunnel để khóa đọc ngược rule/cấu hình của khách hàng.
4. **Chống tấn công phát lại & Tương thích Fieldbus (Anti-Replay & Dual-Transport):**
   - Dùng `Monotonic Packet Counter (UINT64)` + `Poly1305 Tag (16B)`.
   - Hỗ trợ đóng gói qua **Custom Modbus Function Code `0x64`** để dùng chung bus RS-485 / Modbus TCP với các thiết bị Modbus chuẩn (đồng hồ điện, biến tần, HMI) mà không xung đột khung truyền.

---

## 2. Ngăn Xếp Mật Mã Lõi (Cryptographic Stack v2.0)

```
┌────────────────────────────────────────────────────────────────────────┐
│                     SYNAPTIX CRYPTO STACK v2.0                         │
├────────────────────────┬───────────────────────────────────────────────┤
│ Xác thực Phần cứng     │ • ECDSA NIST P-256 (FIPS 186-5)               │
│ (Asymmetric PKI)       │ • Offline Factory Root CA ➔ Device Cert (UID) │
├────────────────────────┼───────────────────────────────────────────────┤
│ Giai đoạn Bắt tay      │ • Trao đổi khóa: Ephemeral ECDH NIST P-256    │
│ (Handshake Phase)      │ • Dẫn xuất khóa: HKDF-SHA256 (RFC 5869)       │
│                        │ • Xác thực App: HMAC-SHA256 Vendor Token      │
├────────────────────────┼───────────────────────────────────────────────┤
│ Giai đoạn Vận chuyển   │ • Mã hóa đối xứng: ChaCha20 (RFC 8439)        │
│ (Transport Tunnel)     │ • Xác thực toàn vẹn: Poly1305 MAC (16 bytes)  │
│                        │ • Vector khởi tạo: 12-byte Monotonic Nonce    │
├────────────────────────┼───────────────────────────────────────────────┤
│ Thực thi & Lưu trữ     │ • STM32H523: TRNG + HASH (HW); ECC & ChaCha20 (SW)│
│                        │ • Studio: SimplePLC.NativeSecurity.dll (C++20)│
└────────────────────────┴───────────────────────────────────────────────┘
```

---

## 3. Quy Trình Bắt Tay Xác Thực 2 Chiều (2-Way Handshake Protocol v2.0)

```mermaid
sequenceDiagram
    autonumber
    participant Studio as SynaptiX IDE (NativeSecurity.dll)
    participant Bus as USB-CDC / RS-485 / TCP
    participant MCU as STM32 Firmware (PRODUCT_STATE Closed)

    Note over Studio: Bước 1: Lấy Chứng chỉ Thiết bị (có thể cache theo UID khi Re-key)
    Studio->>Bus: FC 0x64 SubFC 0x04 (GetDeviceCert, 2B Req)
    Bus->>MCU: UART/TCP RX
    MCU->>Bus: SPLC_DeviceCert_t (144 Bytes, Tổng khung RTU = 149B <= 256B)
    Bus->>Studio: Rx Buffer
    Note over Studio: Xác minh chữ ký Factory Root CA trên DeviceCert

    Note over Studio: Bước 2: Sinh Ephemeral ECDH Keypair (P-256)<br/>Sinh app_salt (16B) & vendor_token (8B)
    Studio->>Bus: SPLC_HandshakeReq_t (92 Bytes, SOF 0x53 0x48 / SubFC 0x01)
    Bus->>MCU: UART/TCP RX

    Note over MCU: 1. Xác minh vendor_token. Sai ➔ SILENT DROP.<br/>2. Sinh MCU Ephemeral ECDH Keypair & mcu_salt (16B).<br/>3. Tính SharedSecret = ECDH(mcu_priv, app_pub).<br/>4. Dẫn xuất SessionKey = HKDF-SHA256(SharedSecret, app_salt||mcu_salt).<br/>5. Ký ECDSA Challenge Sig bằng DevicePrivateKey.

    MCU->>Bus: SPLC_HandshakeResp_t (148 Bytes, SOF 0x53 0x53 / SubFC 0x02)
    Bus->>Studio: Rx Buffer

    Note over Studio: 1. Xác minh mcu_challenge_sig bằng device_cert.device_pubkey.<br/>2. Tính SharedSecret & SessionKey bên trong Native C++ DLL.

    alt Xác thực PKI & Challenge Thành Công
        Note over Studio,MCU: ACTIVE SECURE TUNNEL (ChaCha20-Poly1305)
        Studio->>MCU: Encrypted Modbus Frame (SOF 0x53 0x58 / FC 0x64)
    else Chứng chỉ giả hoặc sai chữ ký
        Note over Studio: Ngắt kết nối & Báo lỗi "Thiết bị không chính hãng"
    end
```

---

## 4. Định Dạng Khung Bắt Tay (Handshake Frame Formats — v2.0)

### 4.1. Gói Tin 1: Yêu Cầu Bắt Tay từ App (`SPLC_HandshakeReq_t`)
Kích thước cố định: **92 bytes** (Little-Endian cho trường số nguyên khung Header, Big-Endian cho tọa độ ECC/Modbus bên trong).

| Byte Offset | Tên Trường | Kiểu Dữ Liệu | Giá Trị / Ý Nghĩa |
| :---: | :--- | :---: | :--- |
| `0..1` | `magic_sof` | UINT16 | `0x4853` (Little-Endian của `'S'`, `'H'`: `0x53`, `0x48`). |
| `2` | `protocol_version` | UINT8 | `0x02` (Phiên bản giao thức bảo mật V2.0 — PKI). |
| `3` | `reserved` | UINT8 | `0x00` (Dự phòng căn lề byte). |
| `4..67` | `app_pubkey_xy` | UINT8[64] | Tọa độ $X$ (32 bytes) và $Y$ (32 bytes) của App Ephemeral Public Key trên NIST P-256. |
| `68..83` | `app_salt` | UINT8[16] | Chuỗi ngẫu nhiên 128-bit do CSPRNG trong `NativeSecurity.dll` sinh ra. |
| `84..91` | `vendor_token` | UINT8[8] | 64-bit `HMAC-SHA256(key = SYNAPTIX_VENDOR_SECRET, message = app_salt \|\| app_pubkey_xy)[0..7]`. |

### 4.2. Cấu Trúc Chứng Chỉ Thiết Bị (`SPLC_DeviceCert_t` — Trả về qua `SubFC 0x04`)
Kích thước cố định: **144 bytes** (nạp tại nhà máy vào vùng Flash bảo mật, ký bởi **Offline Factory Root CA**; tổng khung Modbus RTU = `149 bytes <= 256B`).

| Byte Offset | Tên Trường | Kiểu Dữ Liệu | Giá Trị / Ý Nghĩa |
| :---: | :--- | :---: | :--- |
| `0..11` | `uid_96bit` | UINT8[12] | Mã định danh phần cứng 96-bit đọc từ thanh ghi `UID_BASE` của STM32 (Little-Endian word order). |
| `12..13` | `hw_revision` | UINT16 (LE) | Mã phiên bản phần cứng bo mạch (Little-Endian, ví dụ `0x0200` = Rev 2.0). |
| `14..15` | `cert_flags` | UINT16 (LE) | Cờ phân loại sản phẩm / model PLC (Little-Endian). |
| `16..79` | `device_pubkey_xy` | UINT8[64] | Public Key ECDSA P-256 độc bản của thiết bị (X: 32B Big-Endian, Y: 32B Big-Endian). |
| `80..143` | `factory_ca_sig_rs` | UINT8[64] | Chữ ký ECDSA P-256 (`r \|\| s`, mỗi phần 32B Big-Endian) của **Factory Root CA** trên `SHA256(bytes[0..79])`. |

### 4.3. Gói Tin 2: Phản Hồi Bắt Tay từ MCU (`SPLC_HandshakeResp_t`)
Kích thước cố định: **148 bytes** (tổng khung Modbus RTU = `153 bytes <= 256B`).

| Byte Offset | Tên Trường | Kiểu Dữ Liệu | Giá Trị / Ý Nghĩa |
| :---: | :--- | :---: | :--- |
| `0..1` | `magic_sof` | UINT16 | `0x5353` (Little-Endian của `'S'`, `'S'`: `0x53`, `0x53`). |
| `2` | `status_code` | UINT8 | `0x00` = Success, `0x01` = Invalid Token *(dành riêng, MCU phiên bản này không gửi — sai token là Silent Drop)*, `0x02` = Crypto Busy *(dành riêng, MCU phiên bản này không gửi — `non_os` tính đồng bộ)*, `0x03` = Password Required. |
| `3` | `mcu_hw_revision` | UINT8 | Phiên bản bo mạch phần cứng rút gọn (`0x20` = Rev 2.0). |
| `4..67` | `mcu_pubkey_xy` | UINT8[64] | Tọa độ $X, Y$ của MCU Ephemeral ECDH Public Key (Big-Endian). |
| `68..83` | `mcu_salt` | UINT8[16] | Chuỗi số ngẫu nhiên 128-bit từ bộ TRNG của STM32. |
| `84..147` | `mcu_challenge_sig_rs` | UINT8[64] | Chữ ký ECDSA P-256 bằng `DevicePrivateKey` trên `SHA256(app_salt \|\| mcu_salt \|\| mcu_pubkey_xy \|\| app_pubkey_xy)`. |

---

## 5. Cấu Trúc Khung Dữ Liệu Mã Hóa & Đóng Gói Modbus FC `0x64`

### 5.1. Khung Vận Chuyển An Ninh (`SPLC_SecureFrame`)

```
Byte Offset:   0    1      2      3      4               15   16               16+N-1  16+N           16+N+15
             ┌──────────┬──────────────┬───────────────────┬────────────────────────┬──────────────────────┐
Field:       │ SOF (2B) │  Length (2B) │    Nonce (12B)    │  Ciphertext (N Bytes)  │  Poly1305 Tag (16B)  │
Value:       │  'S' 'X' │  1..216      │  SessionID+Count  │   ChaCha20 Encrypted   │   Message Auth Tag   │
             └──────────┴──────────────┴───────────────────┴────────────────────────┴──────────────────────┘
```

| Byte Offset | Tên Trường | Kích Thước | Kiểu | Mô Tả Kỹ Thuật |
| :---: | :--- | :---: | :---: | :--- |
| `0..1` | `magic_sof` | 2 Bytes | UINT16 | `0x5853` (Little-Endian của `'S'`, `'X'`: `0x53`, `0x58`). |
| `2..3` | `payload_len` | 2 Bytes | UINT16 | Độ dài chính xác của `Ciphertext` ($1 \le N \le 216$ bytes). |
| `4..7` | `session_id` | 4 Bytes | UINT32 | Mã định danh phiên ngẫu nhiên (dẫn xuất từ HKDF). |
| `8..15` | `packet_counter` | 8 Bytes | UINT64 | Bộ đếm gói tin tăng dần đơn điệu ($0, 1, 2, \dots$). Mỗi chiều truyền duy trì bộ đếm riêng. |
| `16..(16+N-1)` | `ciphertext` | $N$ Bytes | BYTE[N] | Khung Modbus RTU gốc đã mã hóa bằng **ChaCha20** với `SessionKey`. |
| `(16+N)..(31+N)` | `auth_tag` | 16 Bytes | BYTE[16] | Mã xác thực **Poly1305** tính trên AAD (`Header 16B`) + `Ciphertext`. |

### 5.2. Đóng Gói Trên Bus Dùng Chung (Custom Modbus Function Code `0x64`)
Khi truyền qua **USB-CDC / RS-485** hoặc **Modbus TCP** có nhiều thiết bị bên thứ 3 dùng chung đường truyền, các gói Secure Transport được bọc trong khung Modbus chuẩn với Function Code dành riêng **`0x64`** (User-Defined Function Code theo chuẩn Modbus Organization):

**1) Khung Modbus RTU / USB-CDC:**

| Byte Offset | Trường | Giá Trị | Mô Tả |
| :---: | :--- | :---: | :--- |
| `0` | `SlaveID` | `0x01..0xF7` | Địa chỉ nút PLC mục tiêu. |
| `1` | `FunctionCode` | `0x64` | Mã hàm Secure Tunnel độc quyền của SynaptiX. |
| `2` | `SubFunction` | `0x01..0x04` | `0x01` = HandshakeReq (`92B`), `0x02` = HandshakeResp (`148B`), `0x03` = SecureDataFrame, `0x04` = GetDeviceCert (`144B`). |
| `3..(3+M-1)` | `SecurePayload` | $M$ Bytes | Nội dung gói tin tương ứng (`M <= 248B` trên RS-485 để tổng khung ADU $\le 253\text{B} \le 256\text{B}$). |
| `Last 2B` | `CRC16` | UINT16 (LE) | Modbus CRC-16 chuẩn (`0xA001`) trên RS-485 / USB-CDC. |

**2) Khung Modbus TCP (MBAP Encapsulation — Không có CRC16):**

| Byte Offset | Trường | Giá Trị | Mô Tả |
| :---: | :--- | :---: | :--- |
| `0..1` | `TransactionID` | UINT16 (BE) | Mã giao dịch TCP (MCU copy nguyên vẹn từ Request sang Response). |
| `2..3` | `ProtocolID` | `0x0000` (BE) | Chuẩn Modbus TCP. |
| `4..5` | `Length` | UINT16 (BE) | Số byte theo sau = `1 (UnitID) + 1 (FC) + 1 (SubFC) + M (Payload)`. |
| `6` | `UnitID` | `0x01..0xF7` | Địa chỉ logic PLC (tương đương `SlaveID`). |
| `7` | `FunctionCode` | `0x64` | Mã hàm Secure Tunnel độc quyền của SynaptiX. |
| `8` | `SubFunction` | `0x01..0x04` | Giống hệt bảng Modbus RTU ở trên. |
| `9..(9+M-1)` | `SecurePayload` | $M$ Bytes | Nội dung gói tin tương ứng (`M <= 248B` cho `SubFC 0x03`, tương ứng ciphertext $N \le 216\text{ B}$, tổng khung MBAP $\le 257\text{ B} \le 260\text{ B}$). |

**3) Quy ước `SubFunction` Request $\leftrightarrow$ Response:**
- **Lấy chứng chỉ:** Request `SubFC = 0x04` (Payload `0B`, tổng RTU `5B` / TCP `9B`) $\rightarrow$ Response `SubFC = 0x04` + `SPLC_DeviceCert_t` (`144B`).
- **Bắt tay:** Request `SubFC = 0x01` + `SPLC_HandshakeReq_t` (`92B`) $\rightarrow$ Response `SubFC = 0x02` + `SPLC_HandshakeResp_t` (`148B`).
- **Dữ liệu mã hóa:** Request `SubFC = 0x03` + `SPLC_SecureFrame` $\rightarrow$ Response `SubFC = 0x03` + `SPLC_SecureFrame`.

> [!NOTE]
> - Thiết bị Modbus bên thứ 3 (đồng hồ điện, biến tần, HMI) trên cùng đường RS-485 vẫn hoạt động bình thường với các mã hàm chuẩn (`0x01..0x10`) vì bộ lọc khung chỉ chuyển hướng `FC 0x64` vào Secure Tunnel Engine.
> - **Giới hạn Khung 256B/260B (Lựa chọn A - Thống nhất RS-485, USB-CDC & Modbus TCP):** Khi truyền `SecureDataFrame` (`SubFC 0x03`), độ dài `Ciphertext` tối đa thống nhất là `SPLC_MAX_RTU_PAYLOAD_SIZE = 216` bytes:
>   - Trên **Modbus RTU (RS-485)**: `216 + 16 Header + 16 Tag + 5 Modbus = 253 bytes <= 256B`.
>   - Trên **Modbus TCP (MBAP)**: `216 + 16 Header + 16 Tag + 9 MBAP/FC/SubFC = 257 bytes <= 260B` (`SPLC_MAX_TCP_ADU_SIZE = 260`, tương thích bộ đệm 260B của firmware `non_os`).
>   - Giới hạn thực tế mỗi lệnh đọc/ghi qua kênh bảo mật: tối đa **105 thanh ghi** cho `FC 0x03` (trả về $5 + 2 \times 105 = 215\text{ B} \le 216\text{ B}$) và **103 thanh ghi** cho `FC 0x10` ($9 + 2 \times 103 = 215\text{ B} \le 216\text{ B}$). Nếu thông điệp lớn hơn, tầng ứng dụng tự chia thành nhiều yêu cầu độc lập.

### 5.3. Nguyên Tắc Nonce, Bộ Đếm Độc Lập & Timing Budget
- **Nonce & Directional Key Invariant (Chống trùng Nonce 2 chiều):**
  - `Nonce (12B) = session_id (4B) || packet_counter (8B)`.
  - Mỗi phiên dẫn xuất **2 khóa đối xứng riêng biệt** từ HKDF-SHA256 (`K_app_to_mcu` và `K_mcu_to_app`). Vì 2 chiều sử dụng 2 khóa khác nhau, `packet_counter` ở mỗi chiều đều có thể bắt đầu từ `0` mà **không bao giờ tái sử dụng cặp `(Key, Nonce)`**. Khi `packet_counter` tiệm cận giới hạn hoặc đổi phiên, bắt buộc Re-keying.
- **Hai Bộ Đếm Độc Lập Theo Chiều Truyền:** Mỗi phiên duy trì 2 bộ đếm `UINT64` tách biệt bắt đầu từ `0`:
  - Chiều `App -> MCU` (mã hóa/giải mã bằng `K_app_to_mcu`): App tăng `tx_counter` sau mỗi frame gửi đi (`0, 1, 2, ...`); MCU kiểm tra `packet_counter >= mcu_rx_expected_counter` (chống Replay đồng thời chịu được mất gói), và chỉ cập nhật `mcu_rx_expected_counter = packet_counter + 1` sau khi xác thực Poly1305 thành công.
  - Chiều `MCU -> App` (mã hóa/giải mã bằng `K_mcu_to_app`): MCU dùng `mcu_tx_counter` riêng (`0, 1, 2, ...`); App kiểm tra đối xứng `packet_counter >= expected_rx_counter` tương tự.
- **Timing Budget (115200 bps / TCP — STM32H523CCU6):**
  - Thời gian Handshake ECDH+ECDSA phần mềm (`micro-ecc` trên Cortex-M33): ước lượng $\sim 150\text{–}800\text{ms}$ (**Timeout IDE tối thiểu: `2,500 ms`** cho `SubFC 0x01`, `450 ms` cho các gói Data `SubFC 0x03`).
  - Firmware `non_os` tính đồng bộ và trả `SPLC_HandshakeResp_t` trong cửa sổ `2,500 ms` (không cần trả `0x02 = Crypto Busy`; nếu nhận `0x02`, App thử lại tối đa 3 lần).
  - Độ trễ giải mã ChaCha20-Poly1305 mỗi gói tin: $< 200\mu\text{s}$ (không ảnh hưởng chu kỳ quét PLC).

---

## 6. Xử Lý Sự Cố, Mật Khẩu Dự Án & Phòng Vệ (Fail-Safe Defense)

1. **Silent Drop & Penalty Lockout:**
   - Khi bật `STRICT_SECURITY_ENFORCED = 1` hoặc trong phiên đang active, mọi gói tin sai `vendor_token` hoặc sai `Poly1305 Tag` đều bị hủy im lặng (**Silent Drop**).
   - 3 lần Handshake sai liên tiếp trong 10 giây $\rightarrow$ khóa cổng giao tiếp **5 giây** (chống Brute-force). Trên **Modbus TCP (`non_os`, 1 client)**, Firmware ngắt/từ chối giao tiếp TCP trong **5 giây** (đóng listener hoặc accept rồi đóng ngay tùy kiến trúc lớp TCP/ST67).
   - **Rủi ro tồn dư (`vendor_token`):** `SYNAPTIX_VENDOR_SECRET` là khóa đối xứng nhúng trong firmware để lọc ứng dụng lạ ở tầng ngoài; nếu chip ở trạng thái `Open` (chưa khóa đọc), khóa này có thể bị trích xuất. Khả năng chống clone phần cứng dựa vào **ECDSA P-256 + `PRODUCT_STATE`** bảo vệ `device_privkey` *(Lưu ý: theo kết quả thử nghiệm trên STM32H523 ngày 08/12/2026, `Closed` chặn SWD nhưng chưa chứng minh chặn được đọc Flash qua DFU nếu firmware có đường nhảy DFU; việc chọn `Closed` hay `Locked` cho bản Production đang chờ kiểm chứng thực tế trên board thử nghiệm)*.
2. **Tự hủy khóa trong RAM (Key Zeroization):**
   - Mất kết nối $> 500\text{ms}$ hoặc đóng cổng $\rightarrow$ xóa trắng `session_key` và `shared_secret` trong cả RAM MCU (`memset_s` / volatile zero) lẫn bộ nhớ unmanaged của `SimplePLC.NativeSecurity.dll`.
3. **PLC Access Password (Tùy chọn bảo vệ logic khách hàng):**
   - Nếu `status_code == 0x03` (`SPLC_STATUS_PASSWORD_REQUIRED`), IDE phải gửi lệnh xác thực mật khẩu bên trong Secure Tunnel trước khi MCU cho phép đọc/ghi Rule Table hoặc Flash Config.

### 6.1. Giao Thức Mật Khẩu PLC Bên Trong Secure Tunnel (Inner Commands — Tùy chọn Phase 2)
*(Lưu ý cho `non_os` STM32H523: Giai đoạn 1 chưa triển khai lệnh mật khẩu — `HandshakeResp` luôn trả `status_code = 0x00`; nếu nhận `SubCmd 0x10..0x12`, MCU trả **`0x06` (`SPLC_STATUS_ERR_NOT_SUPPORTED`)**, tuyệt đối không trả `0x00`. Khi kích hoạt ở Giai đoạn 2, `pwd_salt (16B) + pwd_hash (32B)` được lưu ở một section riêng trong **sector Config của Firmware** — không đọc ngược qua Modbus — dùng `PBKDF2-HMAC-SHA256` **1,000 vòng** tận dụng khối HASH phần cứng. Lệnh `FACTORY_RESET` **không** xóa section mật khẩu PLC này).*
Sau khi hoàn tất Handshake (đã có `SessionKey`), các lệnh quản lý mật khẩu PLC được bọc thành khung Modbus nội bộ (`[SlaveID][FC 0x64][SubCmd][Payload][CRC16]`) và mã hóa bởi ChaCha20-Poly1305:

| `SubCmd` | Tên Lệnh | Payload Gửi Xuống (trong đường hầm mã hóa) | Phản Hồi Từ MCU |
| :---: | :--- | :--- | :--- |
| `0x10` | `AUTH_UNLOCK` | `UTF8(password)` (`1..64 B`) — MCU kiểm tra qua `PBKDF2-HMAC-SHA256(pwd, flash_salt, 1000)` | `0x00 = Unlocked`, `0x01/0x03 = WrongPwd`, `0x05 = LockedOut` |
| `0x11` | `AUTH_SET_PWD` | `NewSalt (16B) \|\| NewVerifierHash (32B)` (yêu cầu đang ở trạng thái Unlocked) | `0x00 = Flash Committed` |
| `0x12` | `AUTH_CLEAR_PWD` | `UTF8(current_password)` (`1..64 B`) — MCU xác minh khớp `flash_hash` trước khi xóa | `0x00 = Cleared`, `0x01 = WrongPwd` |

### 6.2. Phân Vùng Flash Bảo Mật STM32H5 & Quy Trình Nạp Xưởng (Factory Provisioning)
Trên **STM32H523CCU6**, vùng Flash bảo mật sử dụng **1 sector Flash riêng 8 KB tại `0x08032000..0x08033FFF`** (khối `256 Bytes` nằm ở đầu sector `0x08032000`, phần còn lại để trống `0xFF`). **Không dùng vùng OTP cho `device_privkey`** vì trên STM32H5 OTP không bị xóa khi hạ mức bảo vệ; sector Flash sẽ bị xóa khi hạ `PRODUCT_STATE` và được bật **Write Protection** để Firmware không thể tự sửa/xóa:

| Offset | Trường | Kích Thước | Mô Tả |
| :---: | :--- | :---: | :--- |
| `0x00..0x03` | `magic_provisioned` | 4 Bytes | `0x53504C43` (`"SPLC"`) — đánh dấu mạch đã nạp PKI xưởng. |
| `0x04` | `strict_security_enforced` | 1 Byte | `0x01` = Khóa cứng chế độ Silent Drop (tắt Dual-Mode plaintext). |
| `0x05..0x07` | `reserved` | 3 Bytes | `0x00` (căn lề 32-bit). |
| `0x08..0x27` | `device_privkey` | 32 Bytes | Private Key ECDSA P-256 độc bản của mạch (chỉ đọc bởi Firmware). |
| `0x28..0xB7` | `device_cert` | 144 Bytes | Cấu trúc `SPLC_DeviceCert_t` đã ký bởi Factory Root CA. |
| `0xB8..0xFB` | `reserved_tail` | 68 Bytes | `0xFF` (đệm dự phòng — khối 256B chỉ ghi 1 lần tại xưởng; mật khẩu PLC lưu ở Config sector riêng). |
| `0xFC..0xFF` | `crc32` | 4 Bytes | `CRC-32 (IEEE 802.3)` tính trên `bytes[0x00..0xFB]` kiểm tra toàn vẹn vùng bảo mật lúc boot. |

**Hành vi kiểm tra toàn vẹn lúc khởi động (Fail-Safe Boot):**
- **Khối hợp lệ (`magic_provisioned == 0x53504C43`, đúng `crc32`, và khớp `memcmp(UID_BASE, device_cert.uid_96bit, 12) == 0`):** Áp dụng cờ `strict_security_enforced`.
- **Toàn bộ `256 Bytes` là `0xFF`:** Mạch Dev chưa nạp xưởng $\rightarrow$ chạy Modbus thường (plaintext).
- **Khác `0xFF` nhưng sai `crc32`, sai `magic_provisioned`, hoặc lệch `UID_BASE` so với `device_cert.uid_96bit`:** **Fail-Safe Lockout** — **Rule Engine và MQTT vẫn chạy bình thường**, chỉ **từ chối giao tiếp cấu hình/Modbus** (chặn triệt để việc copy nguyên Flash từ mạch này sang mạch khác và tuyệt đối không hạ cấp về chế độ không bảo mật).

**Trình tự nạp tại dây chuyền sản xuất (Mass Production Jig):**
1. Nạp Bootloader + Firmware chính qua SWD/JTAG (khi chip ở `PRODUCT_STATE = Open`).
2. Jig đọc `96-bit UID` từ thanh ghi `UID_BASE` của STM32.
3. Jig sinh cặp khóa `device_privkey / device_pubkey`, dùng **Offline Root CA Private Key** ký tạo `SPLC_DeviceCert_t` (144B), xuất file nhị phân đúng `256 Bytes` (kèm `crc32`) và nạp vào `0x08032000`.
4. **Đọc lại toàn bộ `256 Bytes` từ `0x08032000` và kiểm tra khớp `CRC-32`** trước khi khóa.
5. Bật **Write Protection** cho sector `0x08032000..0x08033FFF` và chạy kiểm tra kết nối thử nghiệm (FAT).
6. Chỉ khi đọc verify CRC-32 + FAT PASS 100%, Jig mới cấu hình **Debug Authentication** và chuyển **`PRODUCT_STATE`** sang **`Closed` / `Locked`** *(trạng thái cuối cùng cho bản Production đang chờ chốt giữa `Closed` và `Locked` sau bài test DFU & DBGMCU Mailbox trên STM32H523; giai đoạn Dev Test mặc định chưa tự khóa chip)*.

### 6.3. Quy Chuẩn Dẫn Xuất Khóa HKDF, Challenge Signature & AEAD (Interoperability Spec)
Để đảm bảo tính tương thích tuyệt đối (bit-for-bit) giữa `SimplePLC.NativeSecurity.dll` (C++20), `SimplePLC.Protocol` (C#) và STM32 Firmware (C):
- **Challenge Signature Input (`162 Bytes`):**
  - `app_salt (16B) || mcu_salt (16B) || mcu_pubkey_xy (64B) || app_pubkey_xy (64B) || status_code (1B) || version (1B)`.
  - Ký bằng `DevicePrivateKey` (ECDSA P-256, SHA-256, IEEE P1363 `r || s` 64 B) để chống lật cờ `status_code` và chống hạ cấp `version`.
- **HKDF-SHA256 Extract & Expand (`RFC 5869`):**
  - `IKM` = `ECDH_SharedSecret (32 Bytes)` (tọa độ $X$ theo Big-Endian).
  - `Salt` = `app_salt (16B) || mcu_salt (16B)` (tổng `32 Bytes`).
  - `Info` = Chuỗi ASCII cố định `"SPLC-SEC-V2-SESSION"` (`19 Bytes`, không kèm ký tự NULL).
  - `OKM (68 Bytes)` = `K_app_to_mcu (32 Bytes) || K_mcu_to_app (32 Bytes) || SessionID (4 Bytes)`.
- **ChaCha20-Poly1305 AEAD (`RFC 8439`):**
  - `Key` = `K_app_to_mcu` (chiều App $\rightarrow$ MCU) hoặc `K_mcu_to_app` (chiều MCU $\rightarrow$ App).
  - `Nonce` = `SessionID (4B, Little-Endian) || packet_counter (8B, Little-Endian)` = `12 Bytes`.
  - `AAD` = Toàn bộ `SPLC_SecureHeader_t` (`16 Bytes`: `magic_sof`, `payload_len`, `session_id`, `packet_counter`).

---

## 7. File Header C Quy Chuẩn (`98-splc_secure_wire.h` — Nguồn Chuẩn Duy Nhất)

> Nguồn chuẩn duy nhất là file [`98-splc_secure_wire.h`](98-splc_secure_wire.h) (cấu trúc DTU `0x1600..0x16BF` được tách riêng tại [`99-splc_dtu_wire.h`](99-splc_dtu_wire.h)).

```c
#ifndef SPLC_SECURE_WIRE_H
#define SPLC_SECURE_WIRE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SPLC_SOF_HANDSHAKE_REQ    0x4853  /* 'S', 'H' (Little-Endian) */
#define SPLC_SOF_HANDSHAKE_RESP   0x5353  /* 'S', 'S' (Little-Endian) */
#define SPLC_SOF_SECURE_DATA      0x5853  /* 'S', 'X' (Little-Endian) */

#define SPLC_SECURE_PROTO_V1      0x01
#define SPLC_SECURE_PROTO_V2      0x02
#define SPLC_MODBUS_FC_SECURE     0x64
#define SPLC_SUBFC_HANDSHAKE_REQ  0x01
#define SPLC_SUBFC_HANDSHAKE_RSP  0x02
#define SPLC_SUBFC_SECURE_DATA    0x03
#define SPLC_SUBFC_GET_CERT       0x04

#define SPLC_MAX_PAYLOAD_SIZE     216
#define SPLC_MAX_RTU_PAYLOAD_SIZE 216
#define SPLC_AUTH_TAG_SIZE        16
#define SPLC_NONCE_SIZE           12
#define SPLC_PUBKEY_COORD_SIZE    32
#define SPLC_PUBKEY_XY_SIZE       64
#define SPLC_SIG_RS_SIZE          64
#define SPLC_SALT_SIZE            16
#define SPLC_UID_SIZE             12
#define SPLC_VENDOR_TOKEN_SIZE    8

/* --- Status Codes & Inner Auth Sub-Commands --- */
#define SPLC_STATUS_OK                 0x00
#define SPLC_STATUS_ERR_INVALID_TOKEN  0x01  /**< Dành riêng, MCU phiên bản này không gửi (sai token -> Silent Drop) */
#define SPLC_STATUS_ERR_CRYPTO_BUSY    0x02  /**< Dành riêng, MCU phiên bản này không gửi (non_os tính đồng bộ) */
#define SPLC_STATUS_PASSWORD_REQUIRED  0x03
#define SPLC_STATUS_ERR_BAD_LENGTH     0x04
#define SPLC_STATUS_ERR_LOCKED_OUT     0x05
#define SPLC_STATUS_ERR_NOT_SUPPORTED  0x06

#define SPLC_SUBCMD_AUTH_UNLOCK        0x10
#define SPLC_SUBCMD_AUTH_SET_PWD       0x11
#define SPLC_SUBCMD_AUTH_CLEAR_PWD     0x12

#define SPLC_FLASH_PART_MAGIC          0x53504C43UL
#define SPLC_FLASH_PART_SIZE           256
#define SPLC_PRIVKEY_SIZE              32
#define SPLC_HASH_SIZE                 32

#pragma pack(push, 1)

typedef struct {
    uint8_t  uid_96bit[SPLC_UID_SIZE];
    uint16_t hw_revision;
    uint16_t cert_flags;
    uint8_t  device_pubkey_xy[SPLC_PUBKEY_XY_SIZE];
    uint8_t  factory_ca_sig_rs[SPLC_SIG_RS_SIZE];
} SPLC_DeviceCert_t;

typedef struct {
    uint16_t magic_sof;
    uint8_t  protocol_version;
    uint8_t  reserved;
    uint8_t  app_pubkey_xy[SPLC_PUBKEY_XY_SIZE];
    uint8_t  app_salt[SPLC_SALT_SIZE];
    uint8_t  vendor_token[SPLC_VENDOR_TOKEN_SIZE];
} SPLC_HandshakeReq_t;

typedef struct {
    uint16_t magic_sof;
    uint8_t  status_code;
    uint8_t  mcu_hw_revision;
    uint8_t  mcu_pubkey_xy[SPLC_PUBKEY_XY_SIZE];
    uint8_t  mcu_salt[SPLC_SALT_SIZE];
    uint8_t  mcu_challenge_sig_rs[SPLC_SIG_RS_SIZE];
} SPLC_HandshakeResp_t;

typedef struct {
    uint16_t magic_sof;
    uint16_t payload_len;
    uint32_t session_id;
    uint64_t packet_counter;
} SPLC_SecureHeader_t;

typedef struct {
    uint32_t          magic_provisioned;
    uint8_t           strict_security_enforced;
    uint8_t           reserved[3];
    uint8_t           device_privkey[SPLC_PRIVKEY_SIZE];
    SPLC_DeviceCert_t device_cert;
    uint8_t           reserved_tail[68];
    uint32_t          crc32;
} SPLC_FlashSecurityPartition_t;

#pragma pack(pop)

_Static_assert(sizeof(SPLC_DeviceCert_t) == 144, "SPLC_DeviceCert_t must be 144 bytes");
_Static_assert(sizeof(SPLC_HandshakeReq_t) == 92, "SPLC_HandshakeReq_t must be 92 bytes");
_Static_assert(sizeof(SPLC_HandshakeResp_t) == 148, "SPLC_HandshakeResp_t must be 148 bytes");
_Static_assert(sizeof(SPLC_SecureHeader_t) == 16, "SPLC_SecureHeader_t must be 16 bytes");
_Static_assert(sizeof(SPLC_FlashSecurityPartition_t) == 256, "SPLC_FlashSecurityPartition_t must be 256 bytes");

#ifdef __cplusplus
}
#endif

#endif /* SPLC_SECURE_WIRE_H */
```

---

## 8. Golden Test Vectors (Kiểm Chứng Liên Thông C# / C++ / STM32 C)

Các nhóm phát triển (Native C++, C# Protocol, STM32 Firmware) sử dụng bộ vector chuẩn hóa sau (đã kiểm chứng trực tiếp trên `SimplePLC.Protocol` .NET 8) để kiểm tra khớp bit-for-bit trước khi chạy HILT:

### 8.0. Vector 0 — Thỏa Thuận Khóa `ECDH NIST P-256` (Big-Endian)
- `App Ephemeral PrivKey d_app (32B)`: `1D DF 21 CF 4F 36 26 1F 8B 0E 70 10 03 9F 84 A5 59 F5 78 B3 B9 43 DE C3 43 E3 FC DD 1F 01 6A D9`
- `App Ephemeral PubKey Q_app (64B = X || Y)`:
  - `X`: `E4 3F 88 A0 16 1A F5 99 DB 6F 53 46 63 28 68 20 B6 88 99 3D 19 7B 05 EB E1 7D 6E 1A A8 8D 21 27`
  - `Y`: `77 5A ED BD EC E6 6A 58 5E 68 61 5B D4 28 B5 BD B6 0F 82 D1 D2 82 B2 25 4F C7 6D DD 6F 13 48 FA`
- `MCU Ephemeral PrivKey d_mcu (32B)`: `8C 85 41 56 7D 25 CB E4 37 3A 9E F0 69 C2 D4 A8 DD 96 3E 14 F2 03 E5 C1 AA B0 A5 70 9E 81 38 45`
- `MCU Ephemeral PubKey Q_mcu (64B = X || Y)`:
  - `X`: `4E CB A0 97 D2 63 3F 36 D9 D2 06 00 08 28 39 1D 35 0A 44 32 BB AA 2D 71 48 57 16 DA 23 F9 A8 34`
  - `Y`: `A2 95 4C 96 20 FB 50 80 69 85 3D 80 00 2B E5 79 CD 81 91 18 63 2B D6 95 33 50 EA 97 D0 B9 51 0C`
- **Kết quả bắt buộc (`ECDH_SharedSecret`, tọa độ $X$ 32B Big-Endian):**
  - `SharedSecret X (32B)`: `93 A2 39 D5 2D A5 14 8F C9 F6 6D F4 93 DA 76 6A EF 10 38 90 C7 B1 1C FD F5 DB 5B F8 5F 71 38 50`

### 8.1. Vector 1 — Dẫn Xuất Khóa `HKDF-SHA256` (`OKM 68B`)
- `IKM (ECDH SharedSecret, 32B)`: `00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F 10 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D 1E 1F`
- `Salt (app_salt 16B || mcu_salt 16B)`: `A0 A1 A2 A3 A4 A5 A6 A7 A8 A9 AA AB AC AD AE AF B0 B1 B2 B3 B4 B5 B6 B7 B8 B9 BA BB BC BD BE BF`
- `Info (19B ASCII)`: `"SPLC-SEC-V2-SESSION"` (`53 50 4C 43 2D 53 45 43 2D 56 32 2D 53 45 53 53 49 4F 4E`)
- **Kết quả bắt buộc (`OKM 68B`):**
  - `K_app_to_mcu (32B, OKM[0..31])`: `4C 7B 1D 29 FD 46 F5 99 4D 0E 21 D8 13 CE 15 BF 55 13 E9 89 6F A1 B5 51 4D DE 6A D0 16 A6 46 9D`
  - `K_mcu_to_app (32B, OKM[32..63])`: `B5 1B A5 30 13 37 E9 3A 9F F8 DB 3C C5 36 7E 75 39 E6 5B 77 BB 62 0D 35 CF 73 4A 8E 34 26 A3 A9`
  - `SessionID (4B, OKM[64..67])`: `74 AC FA 01`

### 8.2. Vector 2 — Đóng Gói Khung `SPLC_SecureFrame` (ChaCha20-Poly1305)
- `Key (32B)`: `K_app_to_mcu` ở Vector 1 (`4C 7B 1D 29 ... 16 A6 46 9D`)
- `Plaintext (Modbus RTU Read Holding 0x0820, Qty 1, 8 Bytes)`: `01 03 08 20 00 01 87 A0`
- `Header (AAD, 16 Bytes, LE)`: `53 58 08 00 78 56 34 12 00 00 00 00 00 00 00 00`
  - `magic_sof`: `53 58` (`0x5853`), `payload_len`: `08 00` (`8`), `session_id`: `78 56 34 12` (`0x12345678`), `packet_counter`: `0` (8B LE)
- `Nonce (12 Bytes)`: `78 56 34 12 00 00 00 00 00 00 00 00` (`session_id || packet_counter`)
- **Kết quả bắt buộc (`Total Wire Frame = 40 Bytes`):**
  - `Ciphertext (8B)`: `B6 97 5E 8F 16 68 E9 4E`
  - `Poly1305 Tag (16B)`: `3E E3 24 F1 E0 13 36 6E A4 16 65 91 25 C6 B0 52`
  - `Full 40B`: `53 58 08 00 78 56 34 12 00 00 00 00 00 00 00 00 B6 97 5E 8F 16 68 E9 4E 3E E3 24 F1 E0 13 36 6E A4 16 65 91 25 C6 B0 52`

### 8.3. Vector 3 — Tính `vendor_token` (HMAC-SHA256 Truncated 8B)
- `VendorSecret (32B)`: `10 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D 1E 1F 20 21 22 23 24 25 26 27 28 29 2A 2B 2C 2D 2E 2F`
- `app_salt (16B)`: `A0 A1 A2 A3 A4 A5 A6 A7 A8 A9 AA AB AC AD AE AF`
- `app_pubkey_xy (64B)`: `01 02 03 ... 3F 40` (64 byte tăng dần từ `0x01` đến `0x40`)
- **Kết quả bắt buộc (`HMAC-SHA256(VendorSecret, app_salt || app_pubkey_xy)[0..7]`):**
  - `vendor_token (8B)`: `ED E8 31 C9 0E 1B DC 62`

### 8.4. Vector 4 — Tính `CRC-32 (IEEE 802.3)` Cho Phân Vùng Flash 256 Bytes
- `Input (252 Bytes = bytes[0x00..0xFB])`: `43 4C 50 53` (`0x53504C43` LE) theo sau bởi `248` byte `0x00`.
- **Kết quả bắt buộc (`CRC-32 IEEE 802.3`, đa thức `0xEDB88320`, init `0xFFFFFFFF`, xorout `0xFFFFFFFF`):**
  - `uint32_t crc32`: `0xD5E47684` (lưu Little-Endian tại `0xFC..0xFF`: `84 76 E4 D5`).
