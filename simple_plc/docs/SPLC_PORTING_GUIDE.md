# SimplePLC (splc) – Hướng dẫn port thư viện sang thiết bị khác

Người đọc: lập trình viên firmware chưa quen với splc.
Nhãn: [ĐỌC] lấy từ code/header; [ĐO] đã chạy trên board; [SUY LUẬN]; [ĐỀ XUẤT]; [CHƯA XÁC MINH]. Mục nào chưa có ai chạy thử trên chip khác STM32H5 đều gắn [CHƯA XÁC MINH].

---

## 1. Bức tranh chung

splc là thư viện PLC/IoT viết bằng C, không dùng heap, chạy **một luồng** (một task hoặc vòng lặp `main`). Thư viện không biết phần cứng: mọi thứ chạm phần cứng đi qua các giao diện nhỏ `sx_*` (lớp `components/`), do từng chip hiện thực (lớp `platforms/`).

| Lớp | Thư mục | Vai trò |
|---|---|---|
| 4 | `app/`, `board/` | vòng quét (`plc_engine`), file board của từng thiết bị |
| 3 | `services/` | Modbus cấu hình, IO, retain, MQTT, HTTP, Wi-Fi, ... |
| 3.5 | `port/` | liên kết Modbus (`modbus_link`, `modbus_transport`, serial, TCP, USB) |
| 2 | `core/` | Tag, Rule Engine (không đụng phần cứng, chạy được trên PC) |
| 1 | `components/` | giao diện phần cứng `sx_*.h` (chỉ khai báo) |
| 0 | `platforms/` | hiện thực `sx_*` theo chip, được gọi HAL |
| U | `utils/`, `libs/` | thuật toán, thư viện bên thứ ba |

Include chỉ đi từ trên xuống. Chỉ lớp 0 được include header HAL/vendor [ĐỌC].

### 1.1 Ba kiểu port
| Kiểu | Khi nào | Việc phải làm |
|---|---|---|
| A. Board mới, cùng STM32H5 | thiết bị khác chân/ngoại vi, cùng chip | mục 3, 6, 8, 11 |
| B. Nhúng vào firmware host sẵn có | host đã có USB, mạng, logger, RTOS | mục 3, 7, 9, 10 (library mode) |
| C. Chip khác | MCU không phải STM32H5 | thêm mục 4, 5 |

[ĐỌC] `cmake_modules/splc_select.cmake` đã khai báo dòng cho STM32F1/F4/H7 và ESP32, nhưng trong repo chỉ có thư mục platform `stm32/stm32h5` và `freertos`. Không có platform nào khác để làm mẫu. Kiểu C là việc mới, chưa ai làm [CHƯA XÁC MINH].

## 2. Thông tin cần có trước khi bắt đầu
1. Chip, dung lượng Flash/RAM, kích thước sector Flash, có hai bank không.
2. Sơ đồ chân: DI, DO, AI, UART log, RS485 (+ chân DE), USB.
3. OS: bare-metal hay FreeRTOS.
4. Đường nối với App Studio: USB-CDC, RS485 hay Modbus TCP.
5. Mạng: module Wi-Fi/Ethernet nào, ai viết driver, host có MQTT/HTTP client sẵn không.
6. Có RTC ngoài, watchdog phần cứng, cảm biến sụt áp (PVD/brownout) không.
7. Có cần liên kết bảo mật (SPLC_SECURE_ENABLE) không: cần TRNG, SHA-256/HMAC, khối khóa xưởng.

## 3. Cấu hình sản phẩm: `splcopts.h`

Cấu hình sản phẩm chỉ nằm trong `splcopts.h` của dự án bạn, không sửa `config/splc_opt.h` (chứa mặc định và miền giá trị mọi tùy chọn).
1. Chép `config/splcopts_template.h` thành `splcopts.h` trong thư mục của dự án.
2. Truyền `-DSPLC_OPTS_DIR=<thư mục>` (mặc định `<thư mục project gốc>/splc_config`). Thiếu file thì CMake dừng với thông báo rõ.
3. Mở khóa từng dòng cần đổi.

[ĐỌC] CMake đọc `SPLC_BOARD`, `SPLC_PLATFORM` và các cờ 0/1 bằng regex trên dòng `#define`: viết **giá trị trực tiếp** (`#define SPLC_MBM_ENABLE 1`), không qua macro trung gian, và không để dòng đó trong comment.

Tối thiểu: `SPLC_PLATFORM`, `SPLC_BOARD`, `SPLC_FLASH_SIZE_KB`. Khuyến nghị: **bắt đầu mọi tính năng tùy chọn = 0**, build và chạy được rồi mới bật từng cái.

| Tùy chọn | Bật thì host/board phải có thêm |
|---|---|
| `SPLC_PORT_USB_CDC` | 1: splc giữ USB (TinyUSB + CDC); 0 (mặc định): host lo USB |
| `SPLC_MODBUS_MAX_TRANSPORTS` (1..3) | số liên kết App phục vụ cùng lúc (USB + RS485 + TCP) |
| `SPLC_MBM_ENABLE`, `SPLC_MBW_ENABLE` (cần MBM) | cổng RS485 qua `splc_mbm_set_rs485_port()`; UART gửi |
| `SPLC_MBM_PORT_COUNT` (1..4) | số cổng RS485 cho MB_READ/MB_WRITE |
| `SPLC_MODBUS_SLAVE_ENABLE` | phục vụ bản đồ Modbus Slave cố định trên cổng RS485 App đặt Slave |
| `SPLC_MQTT_ENABLE`, `SPLC_MQTT_SUB_ENABLE` | client MQTT của host (mục 9.1) |
| `SPLC_MQTT_TLS_CERT_ENABLE` | `splc_mqtt_tls_register()` (cần MQTT) |
| `SPLC_WIFI_ENABLE`, `SPLC_ZIGBEE_ENABLE` | `splc_wifi_register()`, `splc_zigbee_register()` |
| `SPLC_RTC_BUILTIN` / `SPLC_RTC_EXTERNAL` | RTC trong chip, hoặc RTC ngoài qua `plc_rtc_register()` |
| `SPLC_ADC_BUILTIN` | 0: host tự cấp `sx_adc_*` |
| `SPLC_WDG_ENABLE` | `plc_wdt_set_kick_fn()` và gọi `plc_wdt_service()` |
| `SPLC_INDICATOR_ENABLE` | file port LED do sản phẩm viết (`splc_indicators_port.{h,c}`) |
| `SPLC_REAL_ENABLE`, `SPLC_MATH_ENABLE` | số float32 trong Tag và Rule |
| `SPLC_LOGGER_BUILTIN` | 1 (mặc định): dùng logger của splc; 0: host cấp `logger.h` |
| `SX_OS_USE_FREERTOS` | 0 bare-metal (mặc định), 1 FreeRTOS |

Các tùy chọn quan trọng khác: `PLC_SCAN_INTERVAL_MS` (chu kỳ quét; cũng là độ phân giải dwell/interval của Rule), `MAX_RULES` (1..100), `SPLC_MODBUS_UNIT_ID`, `SPLC_LINK_RX_BUF_SIZE` (lũy thừa của 2, >= 256), `RETAIN_SNAPSHOT_PERIOD_MS`, `PLC_PVD_EMERGENCY_SAVE_ENABLE` (đặt 0 nếu board không có năng lượng dự phòng khi mất nguồn).

## 4. Hợp đồng phần cứng `sx_*` (dành cho chip mới)

Mỗi header trong `components/<tên>/sx_<tên>.h` là một hợp đồng. Chip mới hiện thực các hàm này trong `platforms/<dir>/` và khai báo target trong `CMakeLists.txt` của thư mục đó.

| Header | Hàm chính | Điểm cần chú ý |
|---|---|---|
| `sx_gpio.h` | `sx_gpio_init`, `sx_gpio_read`, `sx_gpio_write` | `sx_gpio_pin_t{port, pin, mode}`; mode: INPUT, INPUT_PULLUP, INPUT_PULLDOWN, OUTPUT_PP; `initial_value` chỉ dùng cho output |
| `sx_flash.h` | `sx_flash_read/write/erase/unlock/lock`, `sx_flash_write_quiet` | xem 4.1 |
| `sx_time.h` | `sx_get_tick_ms`, `sx_get_tick_s`, `sx_delay_ms`, `sx_delay_s` | tick phải tăng đều 1 ms; mọi thời gian quét, dwell, retain tính trên tick này |
| `sx_system.h` | `sx_system_reset()` | warm reset, không trở về; dữ liệu cần giữ phải đã lưu Flash trước đó |
| `sx_pwd.h` | `sx_power_register_low_voltage_callback(cb)` | cb chạy trong ngắt sụt áp, chỉ một callback; dùng để lưu retain khẩn |
| `sx_uart.h` | `sx_uart_init/read/available/write/set_rx_enabled/reconfigure` | RX từng byte vào hàng đợi vòng; xem 4.2 |
| `sx_adc.h` | `sx_adc_init`, `sx_adc_read` | đọc blocking một lần; trả 0 khi lỗi |
| `sx_rtc.h` | `sx_rtc_set_epoch/get_epoch/is_synced` | chỉ làm việc bằng epoch UTC giây; múi giờ do lớp trên xử lý |
| `sx_trng.h`, `sx_hash.h` | `sx_trng_read`, `sx_sha256`, `sx_hmac_sha256` | chỉ cần khi bật bảo mật; lỗi phần cứng phải xóa buffer và trả false |
| `sx_i2c.h`, `sx_spi.h` | | khi board cần |
| `sx_os.h` | `sx_os_is_running/sleep_ms/yield_wait` | bare-metal: các hàm no-op inline; FreeRTOS: có sẵn `platforms/freertos/` |

[ĐỌC] Nếu thiếu hiện thực một hàm mà code gọi, lỗi sẽ hiện ở bước link: hiện thực đúng ký hiệu thiếu.

### 4.1 Flash
- `sx_flash_read` đọc trực tiếp qua bộ nhớ ánh xạ, không cần unlock. Service đọc Flash chủ yếu qua hàm này, nhưng [ĐỌC, 12 kết quả đầu của grep] `services/plc_secure_service/plc_secure_service.c` đọc thẳng con trỏ tại `SPLC_FLASH_SECURITY_ADDR` và dùng `UID_BASE` của STM32. 
- `sx_flash_write` phải gọi sau `sx_flash_unlock()`, vùng đã được `sx_flash_erase()`. Flash chỉ xóa bit 1 → 0, không đặt lại được nếu không xóa.
- Bản STM32H5 ghi theo khối 16 B (quad-word), phần dư cuối được đệm `0xFF`. Chip có đơn vị ghi khác phải tự quy đổi và giữ nguyên ngữ nghĩa này.
- `sx_flash_erase` xóa **cả sector** chứa vùng, kể cả phần ngoài `len`. Mọi bản ghi của splc căn theo sector.
- `sx_flash_write_quiet()` chạy được trong ngắt sụt áp: không log, không xóa, trả kết quả bằng giá trị trả về. Gọi khi không có thao tác Flash khác đang chạy.
- [ĐỌC bản STM32H5] sau khi xóa hoặc ghi phải **invalidate ICACHE**, nếu không đọc lại có thể ra dữ liệu cũ (`sx_flash_clear_icache()` trong `stm32h5_flash.c`). Chip có cache lệnh/dữ liệu tương tự cần việc tương đương.

### 4.2 UART
- `sx_uart_init`: nhận byte một lần mỗi ngắt, đẩy vào `rxQueue` (hàng đợi vòng tĩnh; người gọi đặt `rxBuffer`/`rxBufferSize` **trước** khi gọi init).
- `sx_uart_write` là gửi blocking có timeout.
- Cho RS485 half-duplex: `sx_uart_set_rx_enabled(false)` khi gửi để echo của transceiver không lọt vào hàng đợi nhận.
- `sx_uart_reconfigure()` áp lại baudrate/bit/parity/stop (MB_READ: tốc độ bus do App chọn). Gọi từ ngữ cảnh thường, không gọi trong ngắt.
- `sx_uart_write_start()` (gửi không chặn, chỉ có khi `SPLC_MBM_ENABLE`): [ĐỌC comment trong header] hiện **không board nào dùng**; trên board Zigbee-IO (STM32H523, USART1) nó làm hỏng byte trên bus RS485; board dùng `sx_uart_write()` blocking.

## 5. Bản đồ Flash và linker

[ĐỌC `platforms/stm32/stm32h5/flash_define/splc_flash_define.h`] Hình học hiện tại giả định: sector **8 KB**, hai bank bằng nhau, vùng dữ liệu nằm trọn trong **bank 2**.

Vùng dữ liệu đặt **từ cuối Flash đi xuống**, mỗi vùng là số sector theo macro (mặc định mỗi cái 1):

| Vùng | Macro số sector | Ghi chú |
|---|---|---|
| Rule | `SPLC_FLASH_STORE_RULE_NUM` | một bản |
| Payload | `SPLC_FLASH_STORE_PAYLOAD_NUM` | template MQTT/HTTP |
| Retain | `SPLC_FLASH_STORE_RETAIN_NUM` | hiện chỉ hỗ trợ 1 |
| Retain backup | cố định 1 | hai sector đổi vai nhau |
| Cert | cố định 1 | chứng chỉ MQTT |
| Config | `SPLC_FLASH_STORE_CONFIG_NUM` | cấu hình truyền thông |
| Security | cố định 1 | nằm ngay dưới Config, ngoài các macro vùng dữ liệu |

Điểm cuối vùng dữ liệu là cuối Flash của chip (`SPLC_FLASH_SIZE_KB`), hoặc địa chỉ bạn đặt bằng `SPLC_FLASH_DATA_ADDR` (căn 8 KB) khi host chiếm cuối Flash. Firmware phải kết thúc **trước** `SPLC_FLASH_FIRMWARE_LIMIT_ADDR` (= `SPLC_FLASH_SECURITY_ADDR`). Với chip 256 KB, cấu hình mặc định, giới hạn này là 200 KB [ĐỌC].

Việc phải làm:
1. Sửa `FLASH LENGTH` trong linker script cho firmware không vượt `SPLC_FLASH_FIRMWARE_LIMIT_ADDR`. Mặc định CubeMX thường ghi dung lượng đầy đủ của chip: sai nếu để nguyên.
2. Các `_Static_assert` trong `splc_flash_define.h` sẽ dừng build khi: `SPLC_FLASH_SIZE_KB` không phải bội của 16 hoặc ngoài 128..2048, một vùng có 0 sector, vùng dữ liệu không nằm trọn trong bank 2, địa chỉ không căn sector, `RETAIN_NUM != 1`.
3. Công cụ nạp không được xóa toàn chip nếu muốn giữ cấu hình và khối khóa xưởng. Đổi bố cục Flash thì phải Deploy lại từ App; không có migrate.
4. Chip khác: sửa hình học (sector, số bank, `FLASH_BASE`) ngay trong file `splc_flash_define.h` hoặc thêm bản riêng cho platform. Chip có sector lớn hơn 8 KB cần xem lại cách chia vùng [CHƯA XÁC MINH].

## 6. Thêm board mới

1. `config/splc_opt.h`: thêm selector `SPLC_BOARD_<TÊN>` (số chưa dùng). `board/board_config.h`: thêm `BOARD_<TÊN>`.
2. `cmake_modules/splc_select.cmake`: thêm một dòng vào `SPLC_BOARD_TABLE` dạng `"SPLC_BOARD_<TÊN>|<sku>"`. CMake sẽ chọn `board/board_device/board_<sku>.c`.
3. `board/board_tag_define.h`: thêm khối cho board (`MAX_TAGS`, số lượng từng loại Tag).
4. Viết `board_<sku>.c`/`.h`. Bắt buộc theo `board/splc_board.h`:
   - `SPLC_BOARD_CHECK_SELECTED(BOARD_<TÊN>)` và `SPLC_BOARD_CHECK_TAG_COUNT(SPLC_TAG_LAYOUT_TOTAL(...))` ở phạm vi file, để build dừng nếu chọn nhầm board hoặc layout vượt `MAX_TAGS`.
   - `SPLC_TagLayout board_get_tag_layout(void)`: chỉ trả số lượng Tag (DI, DO, AI, VFLAG, VREG, VREG retain, COUNTER), **không** chạm phần cứng.
   - `void board_hw_init(void)`: khởi tạo log, điền thông tin thiết bị, đăng ký kênh bằng `plc_io_register_di/do/ai(tag_idx, ...)`, mở liên kết App, đặt cổng RS485 cho Modbus master nếu có.
   - `modbus_transport_t board_get_modbus_transport(void)`: trả transport của liên kết App.

Thứ tự gọi do `plc_engine_init()` bảo đảm: nạp Tag từ Flash (dùng `board_get_tag_layout()`) → nạp Rule → khôi phục Retain → `splc_board_init()` (gọi `board_hw_init()`) → `plc_modbus_cfg_init(board_get_modbus_transport())`. `plc_io_register_*` kiểm loại Tag nên bắt buộc phải chạy sau khi Tag đã nạp [ĐỌC].

[ĐỌC] Tag Table cố định lúc biên dịch theo board; chỉ Rule Table cấu hình lại được lúc chạy.

`device_class`, `device_variant`, `wire_profile` là hợp đồng với App: không tự đặt giá trị mới khi chưa thống nhất với team App.

## 7. Liên kết App ↔ thiết bị

### 7.1 Mô hình
Giống `netif` của lwIP [ĐỌC `port/modbus_link/modbus_link.h`]:

| lwIP | splc |
|---|---|
| `netif_add()` | `splc_link_register(&ops)` |
| `linkoutput` | `ops.output` (lõi → bên kia) |
| `netif->input()` | `splc_link_input(buf, len)` (bên kia → lõi) |
| timeout định kỳ | `ops.process` (tùy chọn) |

Lõi sở hữu: hàng đợi nhận (`SPLC_LINK_RX_BUF_SIZE`) và toàn bộ timeout (chờ khung nhiều gói, ghi lại khi link bận cho đến khi không tiến triển trong timeout). Port chỉ làm hai việc: đưa byte nhận được vào `splc_link_input()` và hiện thực `output()`.

### 7.2 Hợp đồng
- `output(buf, len, ctx)`: không chặn. Trả n (0 <= n <= len) là số byte nhận; 0 = link bận (lõi thử lại); < 0 = lỗi cứng (lõi hủy ghi).
- `process(ctx)`: tùy chọn, gọi mỗi vòng quét và khi lõi đang chờ. Dùng cho port bare-metal tự bơm driver (ví dụ `tud_task()`).
- `unit_id`: địa chỉ Modbus slave (1..247 cho RTU/ASCII; bỏ qua với TCP). Yêu cầu khung có `unit_id` khác thì bị bỏ qua không trả lời.
- `splc_link_input()` chỉ gọi từ **một** ngữ cảnh (một task hoặc một ISR, không trộn); không chặn, an toàn trong ISR.
- `output()`, `process()` và hàm transport chạy trong ngữ cảnh engine. Nếu driver vật lý không an toàn khi gọi từ task engine (TinyUSB do task khác giữ), `output()` phải chuyển byte qua hàng đợi sang task của driver, không gọi thẳng.
- `splc_link_register()` là hàm lúc khởi tạo.

### 7.3 Transport và khung Modbus
`splc_link_get_transport(&t)` trả `modbus_transport_t` với `kind = MODBUS_TRANSPORT_KIND_NONE`. **Board phải gán `kind`** (RTU, TCP hoặc ASCII) trước khi đưa cho `plc_modbus_cfg_init()`, nếu không sẽ bị từ chối kèm log [ĐỌC]. ASCII cần `SPLC_MODBUS_LIB == SPLC_MODBUS_LIB_MB`.

Phục vụ nhiều liên kết cùng lúc: đặt `SPLC_MODBUS_MAX_TRANSPORTS` (1..3), rồi gọi `plc_modbus_cfg_add_transport(&transport)` cho từng transport thêm. Nếu USB đang chạy liên kết bảo mật thì không mở thêm TCP không bảo mật; xem `docs/firmware/SPLC_SPEC_SECURITY_FIRMWARE.md`.

### 7.4 USB
`SPLC_PORT_USB_CDC = 1`: splc giữ USB bằng TinyUSB, board file chỉ gọi `splc_usb_irq()` trong ISR USB. `= 0`: host giữ USB, host tự đưa byte vào `splc_link_input()`.

## 8. Khởi động và vòng quét

```c
/* sau mọi bước khởi tạo ngoại vi của host */
/* đăng ký các dịch vụ host (mục 9) TRƯỚC plc_engine_init() */
plc_engine_init();           /* gọi board_hw_init() bên trong */
for (;;) {
    plc_engine_poll();       /* không chặn, tự giữ chu kỳ PLC_SCAN_INTERVAL_MS */
    /* việc khác của host */
}
```

[ĐỌC `plc_engine.h`]
- `plc_engine_poll()` chạy một chu kỳ quét khi đã đủ `PLC_SCAN_INTERVAL_MS` kể từ lần trước; còn lại trả về ngay. Dùng hiệu không dấu nên đúng khi tick tràn (~49,7 ngày). `main` không cần tự đo thời gian.
- Thứ tự một chu kỳ: `plc_modbus_cfg_diag_tick` → `input_scan` → `rule_scan` → `output_scan` → `modbus_config_service` → `retain_service` → `plc_system_cmd_service`. Dịch vụ cuối có thể gọi `sx_system_reset()` nên phải ở cuối.
- `rule_scan` bị bỏ qua khi App đang giữ DIAG_CONTROL.
- `plc_engine_poll()` không được gọi lồng nhau.

### 8.1 Luật luồng
- Thư viện **đơn luồng**: Tag, Rule Table, bản nháp Modbus không có khóa. Mọi hàm `splc_*`, `plc_*` gọi từ ngữ cảnh engine. Dữ liệu từ ngắt hoặc task khác phải xếp hàng rồi đưa vào từ ngữ cảnh đó.
- Callback không được chặn lâu; buffer truyền vào có thể bị dùng lại ngay sau khi callback trả về, cần giữ thì chép ra.
- Nếu một lời gọi mạng của host chặn lâu trong vòng lặp bare-metal, nó phải tiếp tục chạy engine và watchdog trong lúc chờ.

### 8.2 FreeRTOS [ĐỌC `sx_os.h`]
- `SX_OS_USE_FREERTOS = 1`; thêm `platforms/freertos` vào build; host cung cấp `FreeRTOS.h`/`task.h` và `FreeRTOSConfig.h` với `INCLUDE_vTaskDelay = 1`, `INCLUDE_xTaskGetSchedulerState = 1`, `configSUPPORT_DYNAMIC_ALLOCATION = 1` (mutex của logger).
- **Một task** gọi `plc_engine_init()` rồi `plc_engine_poll()` kèm `vTaskDelay` ngắn giữa các lần.
- `HAL_GetTick()` phải tăng đều 1 ms, độc lập `configTICK_RATE_HZ` (đặt HAL timebase trên một timer riêng, hoặc gọi `HAL_IncTick()` từ tick hook). Driver Flash của HAL cũng cần tick này.
- TinyUSB dùng `CFG_TUSB_OS = OPT_OS_NONE`, `tud_task()` chỉ gọi từ chính task PLC.
- Ngắt sụt áp không được gọi API RTOS.

## 9. Dịch vụ do host cung cấp

Mọi hàm đăng ký gọi **trước** `plc_engine_init()` (hoặc ít nhất trước chu kỳ quét đầu).

### 9.1 MQTT
- Publish: `splc_mqtt_register(fn, ctx)`, với `fn(topic, payload, len, qos, retain, ctx)` trả 0 = đã nhận, < 0 = bận (thư viện tự thử lại, không mất tin). Báo trạng thái bằng `splc_mqtt_set_status()`.
- Subscribe: đưa tin nhận được vào `splc_mqtt_input(topic, payload, len, retained)`.
- TLS: `splc_mqtt_tls_register(ops)` (cần `SPLC_MQTT_TLS_CERT_ENABLE`); chỉ đặt `SPLC_MQTT_TLS_SUPPORTED = 1` khi client của host thật sự hỗ trợ TLS.
- Giới hạn payload: `SPLC_MQTT_PAYLOAD_MAX` 128..512 gồm NUL, mặc định 512.

### 9.2 HTTP
`splc_http_register(fn, ctx)` trước engine. Khi nhận yêu cầu, host phải gọi `splc_http_complete(slot, req_id, http_status, transport_error)` đúng `req_id` (lệch `req_id` bị bỏ qua); `transport_error = true` cho lỗi DNS/TLS/timeout/kết nối (Tag trạng thái nhận 0). Host tự áp TimeoutSec.

### 9.3 Wi-Fi, Zigbee
`splc_wifi_register(const splc_wifi_ops_t*)`, `splc_zigbee_register(const splc_zigbee_ops_t*)`. Cấu hình lưu trong Config sector; host cung cấp lệnh nối/ngắt và trạng thái.

### 9.4 RTC ngoài
`SPLC_RTC_EXTERNAL = 1`, rồi `plc_rtc_register(&ops)` với `get_epoch`, `set_epoch` (bắt buộc) và `is_synced`, `tz_load`, `tz_save` (tùy chọn). Struct được copy. Chưa đăng ký thì đọc giờ báo không khả dụng.

### 9.5 Watchdog
`SPLC_WDG_ENABLE = 1`: host đăng ký hàm nuôi watchdog phần cứng bằng `plc_wdt_set_kick_fn()`, gọi `plc_wdt_service()` định kỳ. Kênh `PLC_WDT_CH_PLC` do thư viện tự nuôi; `PLC_WDT_CH_USER0..2` dành cho host (ví dụ task Wi-Fi) qua `plc_wdt_register()` và `plc_wdt_alive()`.

### 9.6 LED báo trạng thái
`SPLC_INDICATOR_ENABLE = 1`; sản phẩm viết `splc_indicators_port.{h,c}` (hàm đặt LED, bảng giao thức) và đăng ký bằng `splc_indicator_register()`. Thư viện không biết LED nằm ở chân nào.

### 9.7 Log
Thư viện chỉ gọi `log_error/warn/info/debug`, cuối cùng đi qua macro `SPLC_LOG_OUTPUT(level, tag, ...)`. Mặc định dẫn tới `log_func()` của `logger.h`:
- `SPLC_LOGGER_BUILTIN = 1`: logger của splc, board file khởi tạo bằng `logger_init()`.
- `SPLC_LOGGER_BUILTIN = 0`: host cung cấp `logger.h` và tự khởi tạo.
- Hoặc tự định nghĩa `SPLC_LOG_OUTPUT` trong `splcopts.h` để chuyển log vào logger của host; định nghĩa rỗng thì tắt log. Header macro cần dùng phải được include ngay trong `splcopts.h`.
- `SPLC_LOG_COMPILE_FILTER = 1` loại các lệnh log vượt `SPLC_LOG_LEVEL` khi biên dịch để tiết kiệm Flash.

## 10. Build với CMake

### 10.1 Chế độ độc lập
Dự án CubeMX gọi `add_subdirectory` vào thư mục thư viện, `-DSPLC_OPTS_DIR=<thư mục splcopts.h>`.

### 10.2 Library mode (nhúng vào host)
```cmake
set(SPLC_AS_LIBRARY ON)
set(SPLC_OPTS_DIR ${CMAKE_SOURCE_DIR}/splc_config)
add_subdirectory(path/to/simple_plc)
target_link_libraries(${CMAKE_PROJECT_NAME} splc)
```
Dùng cùng kiểu chữ ký `target_link_libraries` (plain hoặc keyword) với phần CubeMX đã có. [ĐỌC CMakeLists.txt] Với RTC trong chip (`SPLC_RTC_BUILTIN = 1`):
- chế độ độc lập: CMake tự thêm `-Wl,--wrap=HAL_RTC_SetTime` và `-Wl,--wrap=HAL_RTC_SetDate`;
- library mode: host phải tự thêm hai tùy chọn này, nếu không link lỗi `__real_HAL_RTC_SetTime`.

### 10.3 Thêm chip
1. Thêm một dòng vào `SPLC_PLATFORM_TABLE` trong `cmake_modules/splc_select.cmake`: `"SPLC_PLATFORM_<X>|<thư mục dưới platforms/>|<tên target>"`; thêm selector `SPLC_PLATFORM_<X>` trong `config/splc_opt.h`.
2. Tạo `platforms/<dir>/CMakeLists.txt` định nghĩa target đúng tên đó, liệt kê các file hiện thực `sx_*`.
3. Header chip (`<chip>_*.h`) phải include `sx_platform_config.h` trước, như các file STM32H5 [ĐỌC].
4. Các file STM32 chưa đủ tổng quát cho chip khác (xem 4.1, 5, 7). Mỗi chỗ liệt kê ở đó cần rà.

## 11. Kiểm thử theo thứ tự

Qua bước trước mới sang bước sau; ghi rõ bước nào [ĐO], bước nào [CHƯA XÁC MINH].
1. PC: Tag + Rule Engine (`core/` không đụng phần cứng), xem `docs/PORTING_PC_TEST.md` và các test host trong `test/`.
2. Build cho thiết bị thật, ghi lại FLASH và RAM.
3. Khởi động: log UART in dòng khởi tạo board; `plc_io_register_*` không báo lỗi.
4. App Studio kết nối, đọc đúng thông tin thiết bị và capability.
5. DI đổi thì Tag đổi; Rule điều khiển được DO.
6. Deploy, **ngắt nguồn**, bật lại: cấu hình và Rule còn nguyên; retain giữ giá trị. Thử rút nguồn khi PVD/brownout hoạt động.
7. RS485: Modbus master với slave thật hoặc `test/mbm_slave_sim.py`.
8. MQTT, rồi HTTP, từng cái một.
9. Chạy dài; rút mạng, rút slave; kiểm tra watchdog không reset oan.

## 12. Những chỗ dễ sai
- Linker `FLASH LENGTH` để mặc định của CubeMX nên firmware đè lên vùng dữ liệu.
- `kind` của transport không được gán: Modbus không bao giờ trả lời (bị từ chối kèm log).
- `unit_id` = 0 hoặc khác với App gửi: khung bị bỏ qua.
- Gọi `splc_*` từ ISR hoặc từ task thứ hai: Tag không có khóa, dữ liệu hỏng âm thầm.
- Callback lưu con trỏ buffer thay vì chép: buffer bị dùng lại ngay.
- Dùng `sx_uart_write_start()` trên RS485: đã làm hỏng byte trên board Zigbee-IO.
- Sau xóa/ghi Flash không làm sạch cache lệnh: đọc lại ra dữ liệu cũ (STM32H5).
- Xóa toàn chip khi nạp: mất cấu hình và khối khóa xưởng.
- Đổi bố cục Flash hoặc `ver` Config: phải Deploy lại, không migrate.
- Ghi vào vùng thanh ghi firmware không hỗ trợ trả exception `0x02`: kiểm tùy chọn đã bật và capability trước khi coi là lỗi firmware.
- Tag trạng thái của khối Modbus master chỉ nhận VFLAG, VREG, VREG retain, MB coil, MB holding; không nhận DO.

## 13. Bàn giao khi port xong
1. `splcopts.h` và các thay đổi CMake/linker.
2. File board (hoặc platform) mới; file host port nếu library mode.
3. Bảng chân đã dùng.
4. Số FLASH/RAM đo được.
5. Bảng kiểm mục 11 ghi rõ bước [ĐO] và bước [CHƯA XÁC MINH].
6. Danh sách chỗ phải sửa trong `core/` hoặc `services/` để port được (nếu có) và lý do.