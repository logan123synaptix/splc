#ifndef SPLCOPTS_H
#define SPLCOPTS_H

/*
 * splcopts.h - YOUR product's SimplePLC configuration (template).
 *
 * Copy this file to a directory of your own project, name it splcopts.h and
 * tell CMake where it is:
 *
 *     cmake ... -DSPLC_OPTS_DIR=<that directory>
 *
 * (default: <top-level source dir>/splc_config). Uncomment and edit only
 * what you want to change; everything else keeps the default from the
 * library's config/splc_opt.h, which also documents every option and its
 * legal range. Never edit splc_opt.h itself.
 */

/* --- Target ---------------------------------------------------------- */
/* #define SPLC_PLATFORM                 SPLC_PLATFORM_STM32H5 */
/* #define SPLC_BOARD                    SPLC_BOARD_ZIGBEE_IO_4DI_4DO */   /* also CMake -DSPLC_BOARD_SKU */

/* #define SPLC_FLASH_SIZE_KB            256 */    /* chip Flash in KB; data sectors are the last 5 */
/* #define SPLC_FLASH_DATA_ADDR          0x081F0000UL */ /* optional: 8 KB-aligned address of the 5 data sectors when the host owns the end of Flash */

/* --- Operating system ------------------------------------------------ */
/* #define SX_OS_USE_FREERTOS            1 */      /* 0 bare-metal (default), 1 FreeRTOS */

/* --- Engine ---------------------------------------------------------- */
/* #define PLC_SCAN_INTERVAL_MS          10U */
/* #define MAX_RULES                     100 */    /* 1..100 */
/* #define PLC_REBOOT_DELAY_MS           300U */

/* --- Retain ---------------------------------------------------------- */
/* #define RETAIN_SNAPSHOT_PERIOD_MS     (5U * 60U * 1000U) */
/* #define PLC_PVD_EMERGENCY_SAVE_ENABLE 1 */      /* 0 if the board has no hold-up energy */
/* #define RETAIN_EMERGENCY_MIN_INTERVAL_MS 5000U */

/* --- App <-> device link --------------------------------------------- */
/* #define SPLC_PORT_USB_CDC             1 */      /* 1 = SimplePLC owns USB (TinyUSB + CDC port module); 0 = host owns it (default) */
/* #define SPLC_MODBUS_UNIT_ID           1 */
/* #define SPLC_LINK_RX_BUF_SIZE         512 */   /* power of two, >= 256 */

/* --- Remote I/O (Gateway) -------------------------------------------- */
/* #define SPLC_REMOTE_MAX_NODES         8 */       /* 1..32 I/O boards on RS485 */
/* #define SPLC_REMOTE_TIMEOUT_MS        100U */    /* 20..2000 per request */
/* #define SPLC_REMOTE_POLL_MS           50U */     /* 10..1000 DI read period per node */
/* #define SPLC_REMOTE_OFFLINE_AFTER     3U */      /* failed requests -> node offline */
/* #define SPLC_REMOTE_RETRY_MS          1000U */   /* retry period of an offline node */

/* --- Modbus master blocks (MB_READ) ----------------------------------- */
/* #define SPLC_MBM_ENABLE               0 */      /* 1 = Modbus-master service + 125-register master buffers; 0 = no change at all */
/* #define SPLC_MODBUS_MAX_TRANSPORTS    1 */      /* 1..3 App-link transports served at once (USB + RS-485 + TCP); 1 = no change at all */
/* #define SPLC_WIFI_ENABLE              0 */      /* 1 = Wi-Fi block 0x1300..0x13FF through host callbacks (splc_wifi_register()); 0 = no change at all */
/* #define SPLC_MQTT_TLS_CERT_ENABLE     0 */      /* 1 = TLS certificate block 0x0F00..0x0F46 through host callbacks (splc_mqtt_tls_register(); needs SPLC_MQTT_ENABLE 1); 0 = no change at all */
/* #define SPLC_MBW_ENABLE               0 */      /* 1 = MB_WRITE blocks 0x1100..0x11FF (needs SPLC_MBM_ENABLE 1); 0 = no change at all */
/* #define SPLC_MODBUS_SLAVE_ENABLE      0 */      /* 1 = serve the fixed Modbus Slave map (plc_mbs.h) on RS-485 ports the App set to Slave, and declare capability 0x4000 (needs SPLC_MBM_ENABLE 1); 0 = no change at all */
/* #define SPLC_MBM_PORT_COUNT           1 */      /* 1..4 RS-485 ports for MB_READ/MB_WRITE (reported at 0x0A0A); the host registers one UART per port with splc_mbm_set_rs485_port(); line settings come from the App (0x1400) */
/* #define SPLC_MODBUS_TCP_MASTER_ENABLE 0 */      /* 1 = Modbus TCP master API modbus_tcp_master_* (host registers the sockets; needs SPLC_MODBUS_LIB_MB); 0 = no change at all. Also SPLC_MODBUS_TCP_MASTER_COUNT 1..4, _CONNECT_MS, _RETRY_MS, _HOST_MAX */

/* --- MQTT Subscribe ----------------------------------------------------- */
/* #define SPLC_MQTT_SUB_ENABLE          0 */      /* 1 = remote commands/setpoints from MQTT into tags (needs SPLC_MQTT_ENABLE 1); 0 = no change at all */
/* #define SPLC_MQTT_SUB_FIFO_DEPTH      1 */      /* 1..8 queued messages per block for FIFO delivery; 1 = latest only */
/* #define SPLC_PULSE_ENABLE             0 */      /* 1 = store/read back the PULSE_OUT config 0x1200..0x12FF (storage only, no pulse behaviour); 0 = no change at all */

/* --- Zigbee port configuration (SPLC-SPEC-ZIGBEE-006) -------------------- */
/* #define SPLC_ZIGBEE_ENABLE            0 */      /* 1 = Zigbee configuration block 0x1700..0x173F (role, slave id, PAN id, channel, antenna, network key) saved with the Rule Table; the host registers its Zigbee port; 0 = no change at all */

/* --- Connection indicator (docs/plc_indicator_design.md) ------------------ */
/* #define SPLC_INDICATOR_ENABLE         0 */      /* 1 = POWER / STATUS / LINK LEDs report connection state; the product writes splc_indicators_port.{h,c} (LED function + one get_state() per protocol); 0 = no change at all */
/* #define SPLC_INDICATOR_MAX_PROTOCOLS  4 */      /* 1..8 rows of the protocol table */
/* #define SPLC_IND_SLOT_MS              8000 */   /* ms each protocol stays on LED LINK when several are not OK (rounded up to whole pattern cycles) */
/* #define SPLC_IND_GAP_MS               1000 */   /* ms with BOTH LEDs off between two protocols (0 = none) */
/* #define SPLC_IND_STATUS_CONNECTING_MS 1000 */   /* STATUS flashes once per this period while connecting */
/* #define SPLC_IND_STATUS_FAILED_MS     2000 */   /* STATUS flashes once per this period on failure */
/* #define SPLC_LED_FLASH_ON_MS          100 */    /* length of one STATUS flash */

/* #define SPLC_IND_STATUS_STALLED_MS    2000 */   /* STALLED: STATUS period (default = SPLC_IND_STATUS_FAILED_MS) */
/* #define SPLC_IND_STATUS_STALLED_ON_MS 100 */    /* STALLED: STATUS on-time (default = SPLC_LED_FLASH_ON_MS), 10..below the period */

/* --- Connection indicator heartbeat ------------------------------------------------ */
/* #define SPLC_IND_HEARTBEAT_PERIOD_MS  0 */    /* 0 = STATUS steady on when all OK; 200..10000 = STATUS pulses once per period (LINK stays on) */
/* #define SPLC_IND_HEARTBEAT_ON_MS      100 */  /* length of the pulse, 20..PERIOD/2 */

/* --- Watchdog supervisor (docs/SPLC_Watchdog_Design.md) -------------------- */
/* #define SPLC_WDG_ENABLE               0 */      /* 1 = build plc_wdt: the host registers the hardware-watchdog kick (plc_wdt_set_kick_fn) and calls plc_wdt_service(); 0 = no code */
/* #define SPLC_WDG_HW_TIMEOUT_MS        5000U */  /* hardware watchdog timeout the host configured; used for compile-time checks only */
/* #define SPLC_WDG_SERVICE_MS           500U */   /* 50..5000: period of plc_wdt_service() */
/* #define SPLC_WDG_PLC_TIMEOUT_MS       2000U */  /* longest gap between two plc_engine_poll() calls */
/* #define SPLC_WDG_BOOT_GRACE_MS        30000U */ /* time until the first plc_wdt_alive() of a channel */
/* #define SPLC_WDG_FLASH_GRACE_MS       3000U */  /* extra time for channel PLC around a Flash erase+write */

/* --- REAL (float32) tags ---------------------------------------------- */
/* #define SPLC_MATH_ENABLE              0 */      /* default 1 (needs SPLC_REAL_ENABLE=1): MATH rule block (action 8) + verbatim wire reg 13 low byte / regs 14..15; 0 = exact pre-MATH binary */
/* #define SPLC_MATH_FAULT_HOLD_MS       3000U */  /* ms health bit 3 (MATH_FAULT) stays set after the last MATH fault (100..60000) */
/* #define SPLC_REAL_ENABLE              0 */      /* 1 = Tag DataType Registry 0x0080 (BOOL/INT32/REAL per tag) + float32 Rule Engine (rule flags bit 0); 0 = no change at all */

/* --- MQTT Publish ---------------------------------------------------- */
/* #define SPLC_MQTT_ENABLE              0 */      /* 1 = build plc_mqtt (Gateway); 0 = no change at all */
/* #define SPLC_MQTT_PAYLOAD_MAX         512 */    /* 128..512 render buffer (with NUL); default 512 */
/* #define SPLC_MQTT_RETRY_MS            200U */   /* wait before retrying after publish returned < 0 */
/* #define SPLC_MQTT_MIN_INTERVAL_MS     100U */   /* floor of interval_ms for PERIODIC blocks */
/* #define SPLC_MQTT_TLS_SUPPORTED       0 */      /* 1 only if the host client really does TLS */

/* --- Logging --------------------------------------------------------- */
/* #define SPLC_RTC_BUILTIN              1 */      /* 0 = host supplies sx_rtc_*() (no CubeMX RTC needed) */
/* #define SPLC_ADC_BUILTIN              1 */      /* 0 = host supplies sx_adc_*() (no CubeMX ADC needed) */
/* #define SPLC_RTC_EXTERNAL             0 */      /* 1 = external RTC chip: register get/set hooks with plc_rtc_register() (implies SPLC_RTC_BUILTIN 0) */
/* #define SPLC_RTC_EXT_READ_PERIOD_MS   1000U */  /* 100..60000: how often the registered hooks are called */
/* #define SPLC_LOG_LEVEL                4 */      /* 0 OFF .. 4 DEBUG */
/* #define SPLC_LOG_BUFFER_SIZE          4096 */

#endif /* SPLCOPTS_H */