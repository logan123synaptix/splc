# SPLC-SPEC-MQTT-005: MQTT Client ID 48 ký tự (bản đồ Modbus MQTT v2.1 → v2.2)

| Mục | Nội dung |
|---|---|
| Trạng thái | **ĐỀ XUẤT, chờ App và Firmware xác nhận. Chưa có dòng code nào được sửa.** |
| Đích lưu | `simple_plc/docs/SPLC_SPEC_MQTT_005_CLIENT_ID_48.md` (repo splc) |
| Cơ sở | splc HEAD `b191819`, mesh_wf HEAD `fc7ec89` (đã kiểm tra trực tiếp trong code) |
| Ảnh hưởng | Firmware (splc), port và driver ST67 (mesh_wf), App (bản đồ Modbus) |
| Hướng thiết kế | **Hướng A**: nới client ID ngay trong khối Broker, dịch các vùng phía sau |

Quy ước: **[ĐÃ KIỂM]** = đọc trực tiếp trong code của repo. **[SUY LUẬN]** = kết luận từ code, chưa chạy thử. **[CHƯA BIẾT]** = cần xác nhận thêm.

---

## 1. Vấn đề

Dự án cần `device_id` dài hơn UUID 36 ký tự (ví dụ `afa081db-946c-461e-a535-161fd8e5550c`). Trong hệ thống, `device_id` chính là **MQTT Client ID** của khối Broker.

Hiện giới hạn là 32 ký tự trên đường truyền Modbus và 31 ký tự ở tầng kết nối ST67 **[ĐÃ KIỂM]**, nên UUID 36 ký tự không đi lọt từ App xuống module.

## 2. Quyết định

| Trường | Hiện tại | Đề xuất |
|---|---|---|
| **Client ID** | 32 ký tự (16 thanh ghi) | **48 ký tự (24 thanh ghi)** |
| Host | 64 ký tự | giữ nguyên |
| Username | 32 ký tự | giữ nguyên |
| Password | 32 ký tự | giữ nguyên |

Chọn 48 để chứa UUID 36 ký tự kèm hậu tố tối đa 12 ký tự (ví dụ `-xx`).

Lý do chọn hướng A (nới trong khối) thay vì tách cửa sổ Device ID riêng (hướng B):

- Khối Broker vẫn liền một cấu trúc, dùng chung cơ chế nháp (draft), COMMIT và ảnh Flash hiện có. [SUY LUẬN]
- Không để lại slot client ID cũ bị bỏ trống, App chỉ có một nơi cấu hình Broker.
- Bản đồ vẫn đang thay đổi (đã qua v2, v2.1) và không yêu cầu tương thích ngược, nên đổi một lần gọn bây giờ rẻ hơn mang nợ layout.
- Cái giá: App phải sửa địa chỉ (mục 3 và 4).

## 3. Bản đồ địa chỉ Modbus

Cửa sổ Publish và Subscribe **không đổi**. Từ Broker trở đi thay đổi như sau.

| Cửa sổ | v2.1 (hiện tại) [ĐÃ KIỂM] | v2.2 (đề xuất) | Kích thước |
|---|---|---|---|
| Publish (8 khối × 304) | `0x2000..0x297F` | `0x2000..0x297F` | không đổi |
| Subscribe (8 khối × 128) | `0x2980..0x2D7F` | `0x2980..0x2D7F` | không đổi |
| **Broker** | `0x2D80..0x2DDF` (96) | **`0x2D80..0x2DE7` (104)** | **+8 thanh ghi** |
| ↳ Config (R/W) | `0x2D80..0x2DD3` (84) | `0x2D80..0x2DDB` (92) | +8 |
| ↳ Status (RO) | `0x2DD4..0x2DDF` (12) | `0x2DDC..0x2DE7` (12) | dịch +8 |
| Last Will | `0x2DE0..0x2DFF` (32) | `0x2DE8..0x2E07` (32) | dịch +8 |
| TLS staging | `0x2E00..0x2E3F` (64) | `0x2E08..0x2E47` (64) | dịch +8 |
| TLS Ack, Status, Commit, ActiveMask, CRC | `0x2E40..0x2E46` (7) | `0x2E48..0x2E4E` (7) | dịch +8, offset trong khối không đổi |
| Không ánh xạ | `0x2E47..0x2E5F` (25) | `0x2E4F..0x2E67` (25) | dịch +8 |
| MQTT Commit & Status Control | `0x2E60..0x2E65` (6) | **`0x2E68..0x2E6D`** (6) | dịch +8, offset trong khối không đổi |

Mọi địa chỉ từ Last Will trở đi chỉ cộng đúng +8. Offset bên trong từng cửa sổ (Will, TLS, Commit) **không đổi**.

## 4. Layout khối Broker (offset tính từ `0x2D80`)

| Offset v2.1 | Offset v2.2 | Địa chỉ v2.2 | Trường | Ghi chú |
|---|---|---|---|---|
| +0 | +0 | `0x2D80` | `broker_control` | không đổi |
| +1 | +1 | `0x2D81` | `port` | không đổi |
| +2 | +2 | `0x2D82` | `keepalive_sec` | không đổi |
| +3 | +3 | `0x2D83` | `reserved_0` (luôn 0) | không đổi |
| +4..+35 | +4..+35 | `0x2D84..0x2DA3` | `broker_host` (64 ký tự) | không đổi |
| +36..+51 | **+36..+59** | `0x2DA4..0x2DBB` | **`client_id` (48 ký tự, 24 thanh ghi)** | **dài ra** |
| +52..+67 | **+60..+75** | `0x2DBC..0x2DCB` | `username` (32 ký tự) | dịch +8 |
| +68..+83 | **+76..+91** | `0x2DCC..0x2DDB` | `password` (32 ký tự) | dịch +8; đọc lại vẫn trả 0 |
| +84 | **+92** | `0x2DDC` | `status_flags` | dịch +8 (RO) |
| +85 | **+93** | `0x2DDD` | `connection_latency` | dịch +8 (RO) |
| +86..+87 | **+94..+95** | `0x2DDE..0x2DDF` | `tx_message_count` (High Word trước) | dịch +8 (RO) |
| +88..+89 | **+96..+97** | `0x2DE0..0x2DE1` | `tx_byte_count` (High Word trước) | dịch +8 (RO) |
| +90 | **+98** | `0x2DE2` | `last_error_code` | dịch +8 (RO) |
| +91..+95 | **+99..+103** | `0x2DE3..0x2DE7` | reserved status | dịch +8 (RO) |

Quy ước chuỗi (giữ nguyên quy ước hiện hành): ASCII, big-endian trong từng thanh ghi (ký tự đầu ở byte cao), đệm NUL. **Khi dùng đủ 48 ký tự thì không có NUL cuối**, giống quy ước của mẫu payload (`SPLC_MQTT_MAX_TEMPLATE_CHARS`) **[ĐÃ KIỂM]**.

Hành vi không đổi:

- FC03/FC16, cơ chế nháp và COMMIT (`0x2E68`, magic `0xA5A5`).
- Ghi phủ cả vùng status vẫn được chấp nhận và các thanh ghi status bị bỏ qua.
- Client ID rỗng: firmware dùng tên thiết bị mặc định của port cho `{device}` và khi kết nối **[ĐÃ KIỂM]**.

## 5. Ảnh Flash

| Hằng | Hiện tại | Đề xuất |
|---|---|---|
| `SPLC_MQTT_BROKER_CONFIG_REGS` / `_BYTES` | 96 / 192 | 104 / 208 |
| `PLC_MQTT_BROKER_CFG_REGS` (ghi được) | 84 | 92 |
| `PLC_MQTT_FLASH_SIZE` | 960 B | **976 B** |
| `SPLC_RULE_FLASH_MQTT_SIZE` | 964 B | **980 B** |
| Bản ghi Rule tối đa khi bật hết | 7376 B (theo chú thích trong `splc_flash_define.h`) | 7392 B |

- Sector Rule A/B cách nhau `0x2000` (8 KB) trong flash layout V2, nên bản ghi tối đa 7392 B vẫn vừa. [SUY LUẬN, sẽ kiểm bằng `_Static_assert` khi code]
- Định dạng bản ghi MQTT đổi, nên **cấu hình MQTT đã lưu bằng firmware cũ sẽ không đọc lại được**. App cần ghi lại cấu hình MQTT sau khi nạp firmware mới. [SUY LUẬN, sẽ xác nhận khi code]

## 6. Ảnh hưởng tới App

1. **Địa chỉ**: dịch +8 cho Last Will, TLS (cả staging lẫn khối điều khiển), vùng không ánh xạ và Commit & Status (`0x2E68`).
2. **Offset trong khối Broker**: username, password, status đều +8 (mục 4). Chuỗi client ID dài 24 thanh ghi.
3. **Token `{device}`**:
   - Firmware cắt `{device}` ở 48 ký tự (trước là 32).
   - Hàm kiểm tra mẫu lúc COMMIT tính độ dài **tối đa** của mỗi `{device}` là 48 **[ĐÃ KIỂM]**. Một mẫu payload gần 512 ký tự và có `{device}` có thể đạt chuẩn ở 32 nhưng bị từ chối (`SPLC_MQTT_COMMIT_ERR_TOO_LONG` = 4) ở 48. Mỗi `{device}` làm tăng tối đa 16 ký tự.
4. **Last Will**: ICD MQTT-004 nói App tự thay `{device}` bằng Client ID **[ĐÃ KIỂM]**. Topic Will chỉ dài **32 ký tự** (`PLC_MQTT_WILL_TOPIC_MAX_CHARS`) **[ĐÃ KIỂM]**, nên Client ID 48 ký tự **không thể** nằm trọn trong topic Will. App phải kiểm tra độ dài sau khi thay.
5. **Tài liệu cũ**: `SimplePLC_App_MCU_Structs_MQTT_IIoT_Profile.md` và `..._v2.0_Self_Describing_Profile.md` vẫn ghi địa chỉ `0x0E00` và `client_id[32]`, đã lỗi thời so với bản đồ v2.1. Nên đánh dấu cũ hoặc cập nhật sau khi chốt tài liệu này.

## 7. Phạm vi sửa code (sau khi hai bên xác nhận)

**Firmware (repo splc)**

- `services/plc_mqtt/splc_mqtt_wire.h` và bản sao `docs/firmware/splc_mqtt_wire.h`: tách hằng `SPLC_MQTT_BROKER_CLIENT_ID_MAX_CHARS` (48) khỏi `SPLC_MQTT_BROKER_CRED_MAX_CHARS` (32, dành cho username/password), cập nhật cấu trúc và các `_Static_assert`.
- `services/plc_mqtt/plc_mqtt.c`, `plc_mqtt.h`: hằng `BK_*`, kích thước Flash, `regs_to_str` cho client ID, tên thiết bị mặc định.
- `utils/mqtt_fmt/splc_mqtt_fmt.h`: `SPLC_MQTT_FMT_DEVICE_MAX` 32 → 48.
- `platforms/stm32/stm32h5/flash_define/splc_flash_define.h`: các hằng kích thước bản ghi MQTT.
- `services/plc_modbus_cfg/plc_modbus_cfg.c`, `plc_mqtt_tls.[ch]`, `plc_mqtt_sub.h`: địa chỉ dịch +8 (sửa theo hằng gốc, không thay chuỗi hàng loạt).
- `test/test_mqtt_map_host.py`: cập nhật bản đồ và thêm test (mục 9).

**Port và driver ST67 (repo mesh_wf, `SynaptixSDK/`)**

- `components/st67/st67_mqtt.h`: tách `ST67_MQTT_CLIENT_ID_MAX` (48) khỏi `ST67_MQTT_CRED_MAX` (31); `client_id[]` thành 49 byte.
- `services/mqtt/sx_mqtt.c`: kiểm tra độ dài client ID theo hằng mới.
- `libs/x-cube-st67w61/.../Api/w6x_types.h`: `MQClientId[32]` → `[64]` (**không** để 49 hoặc 48, dùng 64 cho căn lề và dư chỗ).
- `libs/x-cube-st67w61/.../W61_at/w61_at_api.h` và `w61_at_mqtt.c`: tham số `ClientId[32]` của `W61_MQTT_GetUserConfiguration` đổi theo.
- `libs/simple_plc/` là bản sao của splc: người dùng tự đồng bộ từ splc sang.

## 8. Rủi ro và điểm chưa biết

| # | Rủi ro | Tình trạng |
|---|---|---|
| R1 | Firmware AT của module ST67W611 có thể cắt hoặc từ chối client ID dài hơn một ngưỡng | **[CHƯA BIẾT]** cần tài liệu AT hoặc test trên board (mục 9) |
| R2 | Bộ đệm lệnh `W61_CMDRSP_STRING_SIZE` = 192 B (`w61_at_net.c`/`w61_at_common.h`). `AT+MQTTUSERCFG` gộp 6 chuỗi. Phần cố định khoảng 38 B, cộng client ID 48 + username 31 + password 31 = khoảng 148 B. Nếu có 3 tên chứng chỉ dài 31 thì tổng khoảng 241 B và `snprintf` cắt im lặng, lệnh sai | **[SUY LUẬN]** an toàn khi tên chứng chỉ ngắn. Đề xuất bộ đệm cục bộ 256 B trong `W61_MQTT_SetUserConfiguration` (chưa xác minh port đang truyền tên chứng chỉ nào) |
| R3 | Broker đích có thể giới hạn độ dài Client ID. MQTT 3.1.1 chỉ bắt buộc broker chấp nhận 23 ký tự, thực tế nhiều broker cho phép dài hơn | **[CHƯA BIẾT]** App xác nhận broker của dự án |
| R4 | `{device}` 48 ký tự làm mẫu payload sát giới hạn bị từ chối lúc COMMIT (mục 6.3) | **[ĐÃ KIỂM]** App cần biết |
| R5 | App chạy với firmware v2.1 và v2.2 lẫn lộn sẽ ghi sai thanh ghi | **[CHƯA BIẾT]** chưa thấy thanh ghi phiên bản bản đồ nào trong v2.1; cần chốt cách App phân biệt |
| R6 | Cấu hình MQTT cũ trong Flash không đọc lại được (mục 5) | **[SUY LUẬN]** |

## 9. Kế hoạch kiểm thử

Test mới viết bằng Python (host), kèm mutation sau khi viết test.

1. Bản đồ địa chỉ v2.2: mọi cửa sổ liền nhau, đúng kích thước, đúng địa chỉ trong mục 3 và 4.
2. Client ID đi vòng ghi → COMMIT → đọc lại với độ dài 0, 1, 31, 32, 36, 47, 48 ký tự; trường hợp 48 ký tự không có NUL cuối, không tràn sang username.
3. Username và password không bị ghi đè khi ghi client ID 48 ký tự và ngược lại.
4. Password đọc lại luôn trả 0; ghi phủ vùng status vẫn được chấp nhận.
5. Ảnh Flash: `export` đúng 976 B, `import` từ chối khi 12 thanh ghi dự trữ khác 0, tải lại đúng client ID 48 ký tự.
6. `{device}` 48 ký tự: cắt đúng ở 48; kiểm tra mẫu từ chối đúng khi vượt 512 ký tự.
7. Mutation: sửa lệch từng hằng (BK_*, địa chỉ cửa sổ, kích thước Flash, giới hạn 48) và xác nhận ít nhất một test đỏ.

Kiểm thử trên board (người dùng thực hiện, build ARM do người dùng làm): kết nối broker thật với client ID 31, 32, 36 và 48 ký tự để biết giới hạn thật của module (R1) và của broker (R3).

## 10. Xác nhận thiết kế

| Câu hỏi | App | Firmware |
|---|---|---|
| Đồng ý Client ID 48 ký tự, username/password giữ 32? | ☐ | ☐ |
| Đồng ý bản đồ v2.2 như mục 3 và 4 (dịch +8 từ Broker status trở đi)? | ☐ | ☐ |
| App đã phát hành hoặc đã test với địa chỉ v2.1 chưa? Nếu rồi, cách phân biệt v2.1/v2.2 (R5)? | ☐ | — |
| Broker đích chấp nhận Client ID tối đa bao nhiêu ký tự (R3)? | ☐ | — |
| App xử lý topic Last Will khi Client ID dài hơn 32 ký tự thế nào (mục 6.4)? | ☐ | — |
| Chấp nhận phải ghi lại cấu hình MQTT sau khi nạp firmware mới (R6)? | ☐ | ☐ |

Sau khi hai bên xác nhận, firmware mới bắt đầu code theo mục 7 và cập nhật `SPLC_SPEC_MQTT_003`, `SPLC_SPEC_MQTT_004` cho khớp địa chỉ v2.2.