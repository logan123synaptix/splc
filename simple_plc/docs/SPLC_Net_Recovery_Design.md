# Cơ chế tự phục hồi mạng (Wi-Fi + MQTT) của board wifi_io

Trạng thái tài liệu: **THIẾT KẾ, chưa có code, chưa chạy trên board.**
Ngày: 30/11/2026.
Đặt tại: `mesh_wf\docs\SPLC_Net_Recovery_Design.md` (thư mục `docs` chưa tồn tại trong repo `mesh_wf`, cần tạo).

Căn cứ đọc code (repo public, đã clone lại trong phiên này):

| Repo | HEAD đã đọc |
|---|---|
| mesh_wf | b01d3c6 |
| splc | 32a1d07 |

Quy ước: mục **[Đã xác minh]** là đọc code thật. Mục **[Suy luận]** và **[Đề xuất]** chưa được chứng minh, cần log hoặc test trên board.

---

## 1. Vấn đề

Board wifi_io điều khiển cửa cuốn ngoài xưởng, đặt xa router Wi-Fi. Board subscribe một topic MQTT để nhận lệnh, và publish phản hồi sau khi thực thi lệnh.

Hiện tượng: chạy bình thường khoảng 1,5 ngày, sau đó phần mạng bị treo, mọi lệnh người dùng gửi đều không được thực thi. Chỉ rút nguồn rồi cắm lại mới hết.

Chưa có log lúc board treo, nên **nguyên nhân gốc chưa xác nhận**. Mục tiêu tài liệu này là tự phục hồi mà không cần rút nguồn, nhanh và ổn định, phù hợp thiết bị công nghiệp.

## 2. Hiện trạng tự bảo vệ trong code

### 2.1 [Đã xác minh]

1. **Watchdog kênh NET** (`SPLC_WDT_CH_NET`, timeout 45000 ms, `splcopts.h`) chỉ được nuôi khi vòng lặp tác vụ ST67 chạy hết một lượt (`splc_port.c`, cuối `wifi_task`). Nó phát hiện tác vụ bị kẹt, **không** phát hiện trường hợp tác vụ vẫn chạy nhưng phiên MQTT đã chết.
2. **Kiểm tra phiên MQTT** trong `sx_mqtt.c`, trạng thái `S_CONNECTED`: mỗi `SX_MQTT_SESSION_CHECK_MS` (mặc định 5000 ms) gọi `st67_mqtt_query_session()`. Hàm này hỏi thẳng module (`W6X_MQTT_GetConnectionStatus`) và coi các trạng thái CONNECTED, CONNECTED_NO_SUB, CONNECTED_SUBSCRIBED là sống.
   - Trả `alive = false`: hạ phiên (`go_down`) và vào backoff.
   - Trả `ST67_MQTT_ERR_VENDOR` (không đọc được trạng thái): **bị bỏ qua**, không coi là lỗi.
3. `st67_mqtt_is_connected()` chỉ trả cờ `s_connected` trong RAM, do sự kiện CONNECTED/DISCONNECTED của module bật tắt. Nó **không phản ánh trạng thái thật** nếu module bỏ phiên mà không gửi sự kiện.
4. **Lỗi publish liên tiếp:** 3 lần `VENDOR/TIMEOUT` thì bỏ phiên và kết nối lại (`SX_MQTT_PUBLISH_FAILS_RECONNECT = 3`). Chính comment trong code nói rằng khi module bỏ phiên âm thầm thì publish vẫn trả OK.
5. **Reset module một lần:** sau `SX_MQTT_RECOVER_AFTER_FAILS = 3` lần kết nối thất bại, `maybe_recover_module()` gọi `st67_mqtt_recover_module()` (soft reset ST67). Cờ `s_recover_armed` khoá chức năng này cho đến khi MQTT kết nối thành công, nên nó chạy **tối đa một lần** mỗi chuỗi lỗi.
6. **Backoff kết nối MQTT:** 5000 ms đến 60000 ms (`sx_mqtt.h`). Keepalive MQTT trong log boot là 60 s.
7. Reset module làm rớt Wi-Fi, Modbus TCP và MQTT trong vài giây (comment trong `sx_mqtt.c`).
8. Hàm `sx_mqtt_service(now_ms, link_up)` nhận cờ Wi-Fi có IP từ `splc_wifi_port_has_ip()`. `splc_wifi_port.h` công khai các hàm `init`, `set_ready`, `service`, `has_ip`, `link_state`, `loop_tick`, `loop_age_ms`, `on_event`. **Chưa có hàm** cho tầng MQTT yêu cầu ngắt hoặc nối lại Wi-Fi.
9. Nguyên nhân reset đã log: `IWDG`, `WWDG`, `SOFT`, `PIN`, `BOR`, `LPWR` (`WDT_PORT : reset cause`).

### 2.2 [Suy luận] Vì sao board treo mà không tự phục hồi

Khi đường nhận chết, lệnh không tới board, nên board không có publish nào để thất bại. Ba lớp tự bảo vệ (đếm lỗi publish, kiểm tra phiên mỗi 5 s, watchdog NET) đều không thấy lỗi nếu module vẫn báo phiên sống hoặc nếu module không trả lời và bị bỏ qua (điểm 2 ở trên). Đây là sự **khớp giữa code và triệu chứng, chưa phải bằng chứng**.

## 3. Quyết định đã chốt

Các mục sau do người dùng đã đồng ý rõ.

### 3.1 Cấu hình và khởi động

- D1. **Bỏ `wifi_default` và `mqtt_default`.** Wi-Fi và MQTT chỉ cấu hình từ App Studio, lưu xuống Flash, khởi động thì nạp từ Flash lên cấu hình cho ST67.
- D2. Board mới hoặc sau `FACTORY_RESET` không có mạng cho đến khi Studio cấu hình.
- D3. Không thêm log lỗi và mã trạng thái riêng cho trường hợp cấu hình broker từ App bị lỗi (chuỗi quá dài). Người dùng đã quyết định bỏ mục này.

### 3.2 Giám sát phiên MQTT

- D4. Bỏ các kiểm tra "publish lỗi 3 lần" và "subscribe không nhận được". Không cần board tự publish heartbeat.
- D5. Dùng `st67_mqtt_query_session()` (hỏi thẳng module), chu kỳ **3 s** (hạ `SX_MQTT_SESSION_CHECK_MS` từ 5000 xuống 3000), trong trạng thái đang kết nối.
- D6. Chỉ kiểm tra khi Wi-Fi **đã có IP** và đã qua **20 s ổn định** sau lần reset trước.

### 3.3 Xử lý lỗi

- D7. **Không đọc được trạng thái** (`ST67_MQTT_ERR_VENDOR`): đọc **2 lần, cách nhau 2 s**. Vẫn không trả lời thì coi là module treo và **reset ST67**.
- D8. **Module báo rõ mất phiên** (`alive = false`) **3 lần liên tiếp**: ngắt Wi-Fi rồi nối lại. MQTT lên lại thì xoá bộ đếm lỗi phiên.
- D9. Ngắt Wi-Fi mà không nối lại được: reset module ST67 và xoá bộ đếm.
- D10. Nhánh "Wi-Fi không nối lại được" chỉ reset module khi **scan thấy SSID đã cấu hình, hoặc scan lỗi** (lỗi nghĩa là module không trả lời, coi là treo). Scan chạy bình thường mà không thấy SSID thì **không reset**, chờ với backoff dài rồi scan lại. Mục đích: không reset vô ích khi router mất sóng.

### 3.4 Giới hạn reset

- D11. Giãn cách tối thiểu **30 s** giữa hai lần reset module.
- D12. Sau **3 lần reset liên tiếp** mà MQTT vẫn không lên: giãn cách thành **5 phút**.
- D13. Bộ đếm số lần reset **chỉ xoá khi MQTT giữ liên tục 2 phút**, không xoá ngay lúc vừa kết nối. Lý do: nếu xoá ngay, trường hợp dao động nhanh (reset, MQTT lên vài giây, chết lại) sẽ không bao giờ leo thang. Với sự cố thưa (ví dụ treo lúc 12h, 17h, 8h sáng hôm sau) bộ đếm đã về 0 từ lâu, nên mỗi sự cố được xử lý như mới.
- D14. Mất MQTT hơn **10 phút**: watchdog reset cả board, **áp cùng điều kiện scan như D10**: chỉ reset khi scan thấy SSID đã cấu hình hoặc scan lỗi (module không trả lời). Scan chạy bình thường mà không thấy SSID (router mất sóng) thì **không reset**, chờ và scan lại. Người dùng chọn phương án A cho câu hỏi Q1.
- D15. **Không** giới hạn số lần reset cả board theo 24 giờ, nên không cần lưu số lần reset qua lần khởi động.
- D16. Chưa có hàm thì viết thêm: hàm tầng MQTT yêu cầu ngắt và nối lại Wi-Fi, và hàm reset cả board.

## 4. Đề xuất chưa được xác nhận

| Mục | Nội dung | Ghi chú |
|---|---|---|
| P1 | Bộ đếm lỗi phiên tính theo **thời gian** (khoảng 9 s) thay vì số lần thử | Backoff MQTT hiện tại là 5 đến 60 s nên 3 lần thử có thể kéo dài hơn một phút |
| P2 | Đường "không đọc được trạng thái" đi **riêng**, không dùng cờ `s_recover_armed` | Cờ này chỉ cho reset một lần, nên lần treo thứ hai sẽ không được cứu |
| P3 | Hạ backoff MQTT xuống khoảng 1 đến 15 s, có jitter | Để kết nối nhanh |
| P4 | Giảm keepalive từ 60 s xuống 15 đến 20 s | **Chưa kiểm App có chỉnh được keepalive không** |
| P5 | Khi board reset, ngõ ra cửa cuốn về OFF | Giả định, người dùng chưa xác nhận |
| P6 | Lệnh trả `ST67_MQTT_ERR_BUSY` không tính là lỗi, thử lại ở lần kiểm sau | Hàm này báo busy khi driver đang bận |

## 5. Quyết định còn mở

- Q1. **Đã chốt** (phương án A): reset cả board sau 10 phút cũng áp điều kiện scan, xem D14.
- Q2. SSID tại xưởng có bị **ẩn** không? SSID ẩn không hiện trong scan, nên điều kiện D10 và D14 sẽ chặn cả việc phục hồi. Cần xác nhận.
- Q3. **Hệ quả của phương án A [Suy luận từ thiết kế, chưa kiểm]:** nếu Wi-Fi vẫn tốt nhưng **broker MQTT không tới được** (broker tắt hoặc đường ra internet hỏng), scan vẫn thấy SSID, nên điều kiện D14 thoả và board vẫn bị reset cứ mỗi 10 phút, dù reset không giúp được gì. Thiết kế hiện chưa phân biệt "module hỏng" với "broker không tới được". Cần quyết định cách xử lý.

## 6. Thang xử lý (tổng hợp)

```
Mỗi 3 s, khi Wi-Fi có IP và đã qua 20 s ổn định sau lần reset trước:
    query_session()
    |
    +-- OK, alive = true ------> xoá bộ đếm lỗi phiên
    |
    +-- OK, alive = false -----> đếm lỗi phiên
    |                             đủ 3 lần liên tiếp:
    |                               ngắt Wi-Fi, nối lại
    |                               MQTT lên  -> xoá bộ đếm lỗi
    |                               không nối lại được Wi-Fi:
    |                                   scan: thấy SSID hoặc scan lỗi -> reset module
    |                                         không thấy SSID         -> chờ, backoff dài, không reset
    |
    +-- không đọc được --------> đọc lại sau 2 s
                                  vẫn không đọc được -> reset module

Reset module:
    cách lần reset trước tối thiểu 30 s
    3 lần reset liên tiếp mà MQTT không lên -> giãn cách 5 phút
    MQTT giữ liên tục 2 phút -> xoá bộ đếm reset

Mất MQTT hơn 10 phút -> reset cả board, CHỈ khi scan thấy SSID hoặc scan lỗi (D14).
    Scan chạy bình thường mà không thấy SSID -> không reset, chờ và scan lại.
    Lưu ý Q3: broker không tới được nhưng Wi-Fi tốt vẫn thoả điều kiện này.
```

## 7. Phạm vi file dự kiến

| File | Việc |
|---|---|
| `SynaptixSDK/services/mqtt/sx_mqtt.c` và `sx_mqtt.h` | Kiểm tra phiên, bộ đếm, giãn cách reset, gọi hàm Wi-Fi (viết đầu tiên) |
| `SynaptixSDK/ports/splc_port/splc_wifi_port.c` và `.h` | Hàm ngắt và nối lại Wi-Fi, scan kiểm tra SSID, bỏ nối Wi-Fi và broker mặc định |
| `SynaptixSDK/ports/splc_port/splc_port.c`, `splc_wdt_port.c` | Hàm reset cả board (cần đọc cách kích watchdog trước, chưa đọc) |
| `handoff.md` | Cập nhật sau khi có kết quả kiểm trên board |

## 8. Kế hoạch kiểm (chưa chạy)

Nguyên tắc: không ghi "chạy được" cho đến khi có log board.

| # | Tình huống | Kết quả mong đợi |
|---|---|---|
| T1 | Rút nguồn, cắm lại sau khi cấu hình | Board nối lại đúng Wi-Fi và broker từ Flash, không cần Studio |
| T2 | Board mới / sau FACTORY_RESET | Không có mạng cho đến khi Studio cấu hình, không thử nối mạng mặc định |
| T3 | Tắt broker 1 phút rồi bật lại | MQTT tự kết nối lại, không reset module |
| T4 | Tắt router 2 phút rồi bật lại | Board nối lại, không reset module vô ích (D10) |
| T5 | Mô phỏng module không trả lời `query_session` (dùng hook debug) | Thử 2 lần cách 2 s, rồi reset ST67 (D7) |
| T6 | Mô phỏng `alive = false` 3 lần liên tiếp | Ngắt rồi nối lại Wi-Fi (D8) |
| T7 | Dao động nhanh: MQTT lên vài giây rồi chết lại | Bộ đếm reset leo thang, giãn cách thành 5 phút (D12, D13) |
| T8 | Router tắt hơn 10 phút | Không thấy SSID trong scan: board **không** reset, chờ và scan lại (D14) |
| T10 | Tắt broker hơn 10 phút, Wi-Fi vẫn tốt | Theo thiết kế hiện tại board vẫn reset (Q3). Chốt cách xử lý Q3 trước khi test |
| T9 | Treo thật tại xưởng | Thu log USB-CDC lúc treo để xác nhận nguyên nhân gốc |

## 9. Ngoài phạm vi

- Cải thiện sóng Wi-Fi (anten ngoài, đưa AP gần hơn). Đây vẫn là cách chữa gốc hiệu quả hơn mọi cơ chế phần mềm.
- Thay đổi layout khối MQTT hay nâng payload lên 500 ký tự (tài liệu riêng).
- Lệnh cũ chạy muộn sau khi mất mạng: board kết nối với `clean=1` nên lệnh gửi lúc mất mạng bị mất, server nên chờ phản hồi và tự gửi lại kèm thời hạn.