#ifndef SPLCOPTS_H
#define SPLCOPTS_H

/* Target */
#define SPLC_PLATFORM                 SPLC_PLATFORM_STM32H5
#define SPLC_BOARD                    SPLC_BOARD_ZIGBEE_IO_4DI_4DO

/* Chip Flash size in KB (STM32H523CC = 256). The SPLC data sectors (Rule A/B, Payload
 * and backup, Retain, cert) are laid out downwards from its end, see
 * splc_flash_define.h. */
#define SPLC_FLASH_SIZE_KB            256

/* OS: 0 = bare-metal super-loop (main.c calls plc_engine_poll()),
 *     1 = FreeRTOS (one task calls plc_engine_poll()). */
#define SX_OS_USE_FREERTOS            1

/* App <-> device link: RS485 Modbus RTU slave on USART1 (DE = PB13), written in
 * board_zigbee_io.c. 0 = no USB code is built (no TinyUSB). Use the sibling
 * directory splc_config/ for the USB-CDC variant. */
#define SPLC_PORT_USB_CDC             1

/* Engine */
#define PLC_SCAN_INTERVAL_MS          10U

/* Retain: this board has no hold-up capacitor/PVD circuit yet, but the
 * emergency save is harmless when it never fires, so it stays on. */
#define PLC_PVD_EMERGENCY_SAVE_ENABLE 1

/* Retain: periodic snapshot of the retained tags every 10 minutes (library default is
 * 5 min). One erase of the 54-page log sector per ~54 saves. */
#define RETAIN_SNAPSHOT_PERIOD_MS     (10U*60U*1000U)

/* Logging */
#define SPLC_LOG_LEVEL                4

/*ON MQTT*/
#define SPLC_MQTT_ENABLE              1

/*ON MB*/
#define SPLC_MBM_ENABLE               1

/*ON REAL PROCESS*/
#define SPLC_REAL_ENABLE              1

/*ON MB WRITE*/
#define SPLC_MBW_ENABLE               1
#define SPLC_MODBUS_SLAVE_ENABLE      1

/* Modbus library for the App link: SPLC_MODBUS_LIB_NANO (default, nanoMODBUS) or
 * SPLC_MODBUS_LIB_MB (libs/mb_master_slave: RTU + ASCII + TCP; UDP not written).
 * CMake reads this line at CONFIGURE time: after changing it, run build.bat clean. */
#define SPLC_MODBUS_LIB               SPLC_MODBUS_LIB_MB//SPLC_MODBUS_LIB_NANO

/* Turn on Zigbee*/
#define SPLC_ZIGBEE_ENABLE            1

/* Turn on Indicator*/
#define SPLC_INDICATOR_ENABLE         0

#endif /* SPLCOPTS_H */