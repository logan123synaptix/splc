# SimplePLC (splc): hướng dẫn porting sang thiết bị khác

Tài liệu cho người hoặc phiên AI **chưa biết gì** về dự án. Nhãn: [ĐỌC] đã đọc trong code; [ĐO] đã đo/chạy; [SUY LUẬN]; [CHƯA XÁC MINH]. Soạn 11/12/2026 theo mesh_wf `non_os` `92e2d34`. Code khác tài liệu thì **tin code**.

## 0. Quy tắc cho phiên AI

1. Đọc mã trước khi viết: các file ở mục 2. Không đoán tên hàm hay chữ ký.
2. Cấu hình sản phẩm chỉ nằm ở `splcopts.h`. Không sửa `config/splc_opt.h`, không sửa thư viện chép sẵn trong `libs/`.
3. Phần phụ thuộc phần cứng chỉ nằm ở `platforms/`, `board/` và host port. Cần sửa `core/` hoặc `services/` để port được thì nói rõ lý do trước.
4. Không nói "đã build" hay "đã chạy" khi chưa làm. Báo cáo bằng nhãn ở trên.
5. Đưa file đầy đủ kèm đường dẫn đích, giữ kiểu xuống dòng của file gốc.
6. Không dán khóa hay Vendor Secret vào chat. Khóa Dev chỉ để test.

Hỏi người dùng một lượt nếu chưa có: chip và dung lượng Flash/RAM; sơ đồ chân (DI, DO, AI, UART log, RS485 + DE, USB); RTOS hay non-OS; liên kết App (USB-CDC, RS485, TCP); mạng (module, ai viết driver); cần MQTT, HTTP, Modbus master, bảo mật không; toolchain.

## 1. Nguồn mã
- Repo hay bị force-push: `git fetch` rồi `git reset --hard origin/<nhánh>` (chỉ khi không có thay đổi cục bộ cần giữ).

## 2. File phải đọc

| File (trong `simple_plc/`) | Nội dung |
|---|---|
| `docs/architecture.md` | phân lớp |
| `config/splcopts_template.h`, `config/splc_opt.h` | mọi tùy chọn và miền giá trị |
| `CMakeLists.txt`, `cmake_modules/splc_select.cmake` | chọn board, platform, driver |
| `components/*/sx_*.h` | giao diện phần cứng |
| `platforms/stm32/stm32h5/` | bản hiện thực mẫu (platform duy nhất đang có) |
| `board/splc_board.h`, `board/board_tag_define.h`, `board/board_device/board_wifi_io.c` | hợp đồng board và board mẫu |
| `platforms/stm32/stm32h5/flash_define/splc_flash_define.h` | bản đồ Flash |
| `app/plc_app/plc_engine.h` | vòng quét |
| `docs/PORTING_PC_TEST.md` | chạy Tag + Rule Engine trên PC |
| `docs/firmware/` | giao thức thanh ghi, Flash, bảo mật |

Lớp: `components/` (giao diện) → `platforms/` (theo chip) → `core/` (Tag, Rule; không đụng phần cứng) → `services/` (Modbus cấu hình, IO, retain, MQTT, HTTP...) → `port/` (liên kết Modbus, USB) → `board/` (theo sản phẩm) → `app/` (engine).

## 3. Chọn đường porting

| Trường hợp | Việc phải làm |
|---|---|
| A. Board mới, cùng STM32H5 | mục 4, 5, 8 |
| B. Nhúng vào firmware host có sẵn | thêm mục 7 |
| C. Chip khác | thêm mục 6 |

[ĐỌC] `splc_select.cmake` có dòng cho F1, F4, H7, ESP32 nhưng **chưa có thư mục platform** nào ngoài STM32H5. Một số selector board cũng chưa có file `.c`.

## 4. `splcopts.h`

Chép `config/splcopts_template.h` thành `splcopts.h` trong project, truyền `-DSPLC_OPTS_DIR=<thư mục>` (mặc định `<gốc project>/splc_config`). Mẫu thật: `mesh_wf/SynaptixSDK/ports/splc_port/splcopts.h`.

Tối thiểu: `SPLC_PLATFORM`, `SPLC_BOARD`, `SPLC_FLASH_SIZE_KB`. CMake đọc các dòng `#define` này bằng regex, nên viết trực tiếp giá trị, không qua macro trung gian.

**Bắt đầu với mọi tính năng tùy chọn TẮT**, build và chạy được rồi mới bật từng cái.

| Tùy chọn | Cần thêm |
|---|---|
| `SPLC_SECURE_ENABLE` | TRNG, SHA-256/HMAC, khóa, khối xưởng |
| `SPLC_MBM_ENABLE`, `SPLC_MBW_ENABLE` (cần MBM) | cổng RS485, UART gửi không chặn hoặc `write_start`/`tx_done` |
| `SPLC_MQTT_ENABLE`, `SPLC_MQTT_SUB_ENABLE` | client MQTT của host |
| `SPLC_MQTT_TLS_CERT_ENABLE` | `splc_mqtt_tls_register()` |
| `SPLC_WIFI_ENABLE`, `SPLC_ZIGBEE_ENABLE` | `splc_wifi_register()`, `splc_zigbee_register()` |
| `SPLC_PORT_USB_CDC` | 1: splc giữ USB (TinyUSB); 0: host lo |
| `SPLC_RTC_BUILTIN`, `SPLC_RTC_EXTERNAL` | RTC trong, hoặc `plc_rtc_register()` |
| `SPLC_ADC_BUILTIN`, `SPLC_UART_BUILTIN` | 0: host cấp `sx_adc_*`, hoặc giữ toàn bộ UART |
| `SPLC_WDG_ENABLE` | `plc_wdt_set_kick_fn()`, gọi `plc_wdt_service()` |

## 5. Thêm board

1. `config/splc_opt.h`: thêm `SPLC_BOARD_<TÊN>` (số chưa dùng). `board/board_config.h`: thêm `BOARD_<TÊN>`.
2. `cmake_modules/splc_select.cmake`: thêm dòng `"SPLC_BOARD_<TÊN>|<sku>"`.
3. `board/board_tag_define.h`: thêm khối cho board (`MAX_TAGS`, số lượng từng loại tag).
4. Viết `board/board_device/board_<sku>.c` và `.h`, lấy `board_wifi_io.*` làm mẫu.

File board phải có:

- `SPLC_BOARD_CHECK_SELECTED(...)` và `SPLC_BOARD_CHECK_TAG_COUNT(...)`.
- `board_get_tag_layout()`.
- `board_hw_init()`: log UART, điền `g_device_descriptor` và `g_device_resource_info`, khai DI/DO/AI bằng `plc_io_register_di/do/ai()`, mở liên kết App, `splc_mbm_set_rs485_port()` nếu có Modbus master.
- `board_get_modbus_transport()`: lấy từ `splc_link_get_transport()` rồi đặt `kind` (RTU hoặc TCP).
- ISR cần thiết (ví dụ USB gọi `splc_usb_irq()`).

Liên kết App không phải USB: `splc_link_register()` với `output`, `process`, `unit_id`; byte nhận đưa vào `splc_link_input()`.

`device_class`, `device_variant`, `wire_profile` là hợp đồng với App: không tự đặt giá trị mới khi chưa thống nhất với App. Board mới theo bản đồ MQTT/HTTP hiện tại thì xem `board_wifi_io.c` (`SPLC_WIRE_PROFILE_V3`) và chỉ khai V3 sau khi đã thử commit MQTT/HTTP trên board đó.

## 6. Chip mới

1. Tạo `platforms/<dir>/CMakeLists.txt` định nghĩa target đúng tên trong `SPLC_PLATFORM_TABLE`.
2. Hiện thực các header `sx_*` đang dùng:

| Header | Bắt buộc khi |
|---|---|
| `sx_gpio`, `sx_flash`, `sx_time`, `sx_system` | luôn luôn |
| `sx_uart` | board dùng UART qua splc |
| `sx_pwd` | lưu retain khẩn khi sụt áp |
| `sx_trng`, `sx_hash` | bảo mật |
| `sx_adc`, `sx_rtc`, `sx_i2c`, `sx_spi`, `sx_timer` | board hoặc tùy chọn cần |
| `sx_os` | dùng RTOS |

[ĐỌC] `stm32h5_platform` liệt kê sẵn gpio, flash, time, system, pwd, spi, i2c, trng, hash; link lỗi thiếu ký hiệu nào thì hiện thực ký hiệu đó.

3. Những chỗ gắn với STM32 cần rà:
   - `splc_flash_define.h`: `FLASH_BASE`, sector **8 KB**, hai bank bằng nhau. Chip khác phải sửa hình học Flash tại đây. Các bản ghi được tính theo sector 8 KB; chip có sector lớn hơn (F4) cần thiết kế lại, không chỉ đổi hằng số [SUY LUẬN].
   - `sx_flash`: bản H5 ghi theo quad-word 16 B và **phải invalidate ICACHE sau khi xóa/ghi**, nếu không đọc lại ra dữ liệu cũ.
   - `sx_flash_write_quiet()` chạy trong ngắt sụt áp: không log, không chờ lock.
   - `sx_uart_config_t.pDriver` trỏ tới handle HAL của chip.
   - `components/os/sx_os.h`: giả định về tick 1 ms.
   - `SPLC_RTC_BUILTIN` trên H5 cần `-Wl,--wrap=HAL_RTC_SetTime,--wrap=HAL_RTC_SetDate`.
4. [CHƯA XÁC MINH] chưa ai port sang chip khác H5. Kiểm `services/` có đọc Flash trực tiếp qua con trỏ hay không nếu Flash không ánh xạ bộ nhớ.

## 7. Nhúng vào firmware host (library mode)

```cmake
set(SPLC_AS_LIBRARY ON)
set(SPLC_OPTS_DIR ${CMAKE_SOURCE_DIR}/splc_config)
add_subdirectory(path/to/simple_plc)
target_link_libraries(${CMAKE_PROJECT_NAME} splc)
```

Dùng chữ ký `target_link_libraries` cùng kiểu (plain hoặc keyword) với phần CubeMX đã có. FreeRTOS: thêm `$<TARGET_OBJECTS:splc_platform_freertos>` vào target của host.

Thứ tự khởi động (mẫu `splc_port.c`):

```c
/* sau mọi MX_*_Init() */
sx_mqtt_init();        /* hàm của host: gọi splc_mqtt_register() */
sx_http_init();        /* hàm của host: gọi splc_http_register() */
plc_engine_init();     /* gọi board_hw_init() bên trong */
/* đăng ký RTC, Wi-Fi, indicator, transport thêm */
for (;;) {
    plc_engine_poll(); /* không chặn, tự giữ chu kỳ quét */
    /* dịch vụ mạng của host */
}
```

Hợp đồng chung:

- Mọi hàm `splc_*` gọi từ **ngữ cảnh engine**. Dữ liệu từ ngắt hoặc task khác phải xếp hàng rồi đưa vào từ đó.
- Callback không được chặn; buffer truyền vào bị dùng lại ngay, cần giữ thì chép ra.
- Vòng lặp non-OS: lời gọi mạng chặn lâu phải tiếp tục chạy engine và watchdog (mesh_wf dùng `nos_pump()`).
- `plc_engine_poll()` không được bị gọi lồng.

| Dịch vụ | Host làm |
|---|---|
| MQTT publish | `splc_mqtt_register()`; trả 0 = nhận, < 0 = bận; báo trạng thái bằng `splc_mqtt_set_status()` |
| MQTT subscribe | đưa bản tin vào `splc_mqtt_input()` (xem `plc_mqtt_sub.h`) |
| HTTP | `splc_http_register()` trước engine (bật capability bit 12); luôn gọi `splc_http_complete(slot, req_id, status, transport_error)` đúng `req_id`; tự áp TimeoutSec; mẫu `mesh_wf/SynaptixSDK/services/http/sx_http.c`; chi tiết `docs/firmware/SPLC_LAYOUT_HTTP.md` |
| Modbus TCP | tạo transport, bọc `plc_secure_service_wrap()`, rồi `plc_modbus_cfg_add_transport()`; đặt `SPLC_MODBUS_MAX_TRANSPORTS` |

Nếu liên kết USB đang bật bảo mật thì **không mở TCP không bọc bảo mật**.

## 8. Flash và linker

splc giữ các sector cuối Flash: Config, Cert, Retain backup, Retain, Payload, Rule, và 1 sector Security ngay bên dưới. Với cấu hình mặc định trên chip 256 KB: firmware tối đa **200 KB**, khối bảo mật tại `0x08032000` [ĐỌC].

- Sửa linker script để vùng FLASH của firmware không vượt `SPLC_FLASH_FIRMWARE_LIMIT_ADDR`.
- Host cần chiếm cuối Flash: dùng `SPLC_FLASH_DATA_ADDR` (căn 8 KB).
- Công cụ nạp không được xóa toàn chip nếu muốn giữ cấu hình và khối xưởng.

Bảo mật: đọc `docs/firmware/SPLC_SPEC_SECURITY_FIRMWARE.md` trước. Khối xưởng toàn `0xFF` thì chạy Modbus thường; khối sai thì Fail-Safe, từ chối giao tiếp. Không bật Write Protection hay đổi PRODUCT_STATE khi đang phát triển.

## 9. Kiểm thử theo thứ tự

Mỗi bước qua rồi mới sang bước sau.

1. PC: Tag + Rule theo `docs/PORTING_PC_TEST.md`; chạy test host trong `test/`.
2. Build ARM, ghi lại FLASH và RAM.
3. Boot: log UART có dòng khởi tạo board, đăng ký DI/DO không lỗi.
4. App Studio kết nối, đọc đúng thông tin thiết bị và capability.
5. DI đổi thì tag đổi; Rule điều khiển được DO.
6. Deploy, **ngắt nguồn**, bật lại: cấu hình và Rule còn nguyên; retain giữ giá trị.
7. RS485: Modbus read/write với slave thật hoặc `test/mbm_slave_sim.py`.
8. MQTT, rồi HTTP (`python test/test_http_live.py <COM hoặc IP> --keys-h <đường dẫn splc_dev_keys.h> --ip <IP PC>`; script cần link bảo mật, có ghi Flash).
9. Chạy dài, rút mạng/rút slave, kiểm watchdog.

## 10. Bẫy đã gặp

- Windows + gcc MSYS2: gcc chết im lặng do xung đột DLL. Trong cmd: `set PATH=C:\msys64\ucrt64\bin;C:\Windows\System32;C:\Windows`.
- Tag trạng thái của khối Modbus chỉ nhận VFLAG, VREG, VREG retain, MB coil, MB holding; **không nhận DO** [ĐỌC].
- Done/Valid là xung 1 chu kỳ quét: muốn thấy trên DO thì chốt hoặc kéo dài bằng Rule.
- HTTP chế độ Raw/Custom bắt buộc DataTagIndex là tag có thật [ĐO].
- HTTP giai đoạn 1 chỉ `http://`, không theo 3xx.
- Ghi vào vùng thanh ghi firmware không hỗ trợ trả exception `0x02`: kiểm tùy chọn và capability trước khi coi là lỗi firmware.
- Đổi layout Flash thì phải Deploy lại, không migrate.

## 11. Kết quả phải bàn giao

`splcopts.h`; file board (hoặc platform) mới; host port và thay đổi CMake, linker; bảng chân đã dùng; số FLASH/RAM đo được; bảng kiểm mục 9 ghi rõ bước nào [ĐO], bước nào [CHƯA XÁC MINH].