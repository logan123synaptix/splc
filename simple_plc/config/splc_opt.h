#ifndef SPLC_OPT_H
#define SPLC_OPT_H

/*
 * splc_opt.h - SimplePLC compile-time options and their DEFAULTS.
 *
 * Same idea as lwIP's opt.h / lwipopts.h:
 *
 *   - THIS file belongs to the library. Do not edit it to configure a
 *     product. Every option below is wrapped in #ifndef, so it only supplies
 *     a default.
 *   - Your product provides its own "splcopts.h" (copy
 *     config/splcopts_template.h) and puts the directory that holds it on
 *     the include path (CMake: -DSPLC_OPTS_DIR=<dir>, default
 *     <top-level source dir>/splc_config). Anything you #define there wins.
 *   - An option can also be passed on the compiler command line
 *     (-DPLC_SCAN_INTERVAL_MS=1U) as long as splcopts.h does not set the same
 *     option unguarded; wrap it in #ifndef there if CI should be able to
 *     override it.
 *
 * Every library file that needs an option includes THIS header and nothing
 * else for configuration. To add a new option: add it here with a default,
 * a one-line meaning and (if it has a legal range) a check at the bottom,
 * then add it to config/splcopts_template.h.
 *
 * What is NOT an option: wire-protocol constants (register addresses, struct
 * sizes, diagnostic lease limits), Flash sector layout of a chip
 * (platforms/<family>/<chip>/flash_define) and the tag layout of a board
 * (board/board_tag_define.h). They are fixed by the Wire Profile or by the
 * silicon/board and are not meant to be tuned from a config file.
 */

/* The product's own options. A missing file is a configuration error, not
 * something to silently default around (same as lwipopts.h). */
#include "splcopts.h"

/* ======================================================================
 * Selectors (values to compare against; do not change)
 * ==================================================================== */
#define SPLC_PLATFORM_STM32H5            1
#define SPLC_PLATFORM_STM32F1            2
#define SPLC_PLATFORM_STM32F4            3
#define SPLC_PLATFORM_STM32H7            4
#define SPLC_PLATFORM_ESP32              5

#define SPLC_BOARD_ZIGBEE_IO_4DI_4DO     1
#define SPLC_BOARD_REMOTE_IO_8DI_8DO     2
#define SPLC_BOARD_DATALOGGER            3
#define SPLC_BOARD_GATEWAY               4
#define SPLC_BOARD_WIFI_IO               5
#define SPLC_BOARD_DTU_ZIGBEE            6
#define SPLC_BOARD_DTU_WIFI              7

/* Modbus protocol library behind the App link (plc_modbus_cfg). */
#define SPLC_MODBUS_LIB_NANO             1   /* nanoMODBUS (libs/nanomodbus): RTU + TCP */
#define SPLC_MODBUS_LIB_MB               2   /* mb_master_slave (libs/mb_master_slave): RTU + ASCII + TCP (UDP not written) */

/* ======================================================================
 * Target
 * ==================================================================== */
/* Chip family the Layer 0 (platforms/) implementation is built for.
 * Only STM32H5 has an implementation today. */
#ifndef SPLC_PLATFORM
#define SPLC_PLATFORM                    SPLC_PLATFORM_STM32H5
#endif

/* Total on-chip Flash of THIS chip, in KB (e.g. 256 for STM32H523CC, 512 for
 * STM32H523/H533 "E" parts, 2048 for STM32H563/H573). The Flash data regions
 * (Rule + config A/B, Payload + backup, Retain, certificate store) are placed
 * at the END of the Flash and counted backwards from this size, so this is the
 * only number a product has to state to place them (platforms/<family>/<chip>/
 * flash_define; the layout is in docs/SPLC_Flash_Layout_Design.md). The sector
 * size is a property of the chip family, not an option. The firmware image
 * must stay below the Security sector, which sits directly under the data area:
 * set the linker's FLASH LENGTH to at most SPLC_FLASH_FIRMWARE_LIMIT_ADDR -
 * FLASH_BASE (splc_flash_define.h; 0x32000 = 200 KB on a 256 KB chip with the
 * NUM options below at 1). */
#ifndef SPLC_FLASH_SIZE_KB
#define SPLC_FLASH_SIZE_KB               256
#endif

/* OPTIONAL: absolute address where the data area ENDS (one byte past its last
 * sector). CHANGED in flash layout v2: before, this was the LOWEST address of a
 * 40 KB hole; now the regions are laid out DOWNWARDS from this address.
 * Leave it undefined (default) and the data area ends at the end of the Flash
 * (SPLC_FLASH_SIZE_KB). Define it when a host firmware (bootloader, A/B app
 * slots, ...) already owns the end of the Flash and has carved a hole elsewhere:
 * it must be 8 KB aligned, and the whole data area (the sectors below, plus 1
 * certificate sector) must lie inside bank 2 and belong to SimplePLC alone.
 * Example (a 2 MB part whose last 64 KB belong to the host, so the data area
 * ends at 0x081F0000): #define SPLC_FLASH_DATA_ADDR 0x081F0000UL */
/* #define SPLC_FLASH_DATA_ADDR          0x081F0000UL */

/* Size of the Flash data regions, in 8 KB sectors (flash layout v2.1). Every region
 * has ONE copy; besides these options there is a Retain backup (always 1 sector)
 * and the certificate store (1 sector), so the data area is
 *     RULE_NUM + PAYLOAD_NUM + RETAIN_NUM + 1 (retain backup) + 1 (cert) + CONFIG_NUM sectors.
 *   SPLC_FLASH_STORE_RULE_NUM     the Rule record. It must hold SPLC_RULE_FLASH_RECORD_MAX_SIZE
 *                                 (checked at compile time). Values above 1: host-tested only.
 *   SPLC_FLASH_STORE_PAYLOAD_NUM  the MQTT/HTTP payload record.
 *   SPLC_FLASH_STORE_RETAIN_NUM   the Retain log; plc_retain.c implements 1 sector only,
 *                                 anything else stops the build.
 *   SPLC_FLASH_STORE_CONFIG_NUM   the Config record (MB_READ, MB_WRITE, tag types, Zigbee, Last Will;
 *                                 services/plc_config_flash). */
#ifndef SPLC_FLASH_STORE_RULE_NUM
#define SPLC_FLASH_STORE_RULE_NUM        1
#endif
#ifndef SPLC_FLASH_STORE_PAYLOAD_NUM
#define SPLC_FLASH_STORE_PAYLOAD_NUM     1
#endif
#ifndef SPLC_FLASH_STORE_RETAIN_NUM
#define SPLC_FLASH_STORE_RETAIN_NUM      1
#endif
#ifndef SPLC_FLASH_STORE_CONFIG_NUM
#define SPLC_FLASH_STORE_CONFIG_NUM      1
#endif

/* Product/board. Must agree with the board source CMake builds
 * (-DSPLC_BOARD_SKU=..., default zigbee_io); the board .c checks this and
 * stops with #error if they disagree. */
#ifndef SPLC_BOARD
#define SPLC_BOARD                       SPLC_BOARD_ZIGBEE_IO_4DI_4DO
#endif

/* ======================================================================
 * Operating system
 * ==================================================================== */
/* 0 = bare-metal: the host calls plc_engine_init() once and
 *     plc_engine_poll() from its main loop.
 * 1 = FreeRTOS: the host calls both from ONE task (+ a short vTaskDelay).
 *     The library creates no task. See components/os/sx_os.h for what the
 *     host project must provide (FreeRTOS headers via CMake
 *     SPLC_OS_INCLUDE_DIRS, a 1 ms HAL timebase, FreeRTOSConfig.h flags). */
#ifndef SX_OS_USE_FREERTOS
#define SX_OS_USE_FREERTOS               0
#endif

/* ======================================================================
 * Engine
 * ==================================================================== */
/* Scan period in ms. Rule dwell/interval resolution equals this value.
 * 0 = scan as fast as the loop spins (not recommended). */
#ifndef PLC_SCAN_INTERVAL_MS
#define PLC_SCAN_INTERVAL_MS             10U
#endif

/* Maximum number of rules. Sizes the Modbus staging table, the RAM rule
 * table and the rule record in Flash (all derived from this value). It can
 * only be LOWERED: the Wire Profile fixes the Active Rule Table window
 * (0x0100..0x073F) and the Staging Rule Buffer (0x9010..0x964F) at 100
 * rules, and the device reports this value to the App as max_rules. */
#ifndef MAX_RULES
#define MAX_RULES                        100
#endif

/* Delay between a REBOOT command being accepted and the reset, so the
 * Modbus reply can leave the USB FIFO first. Do not set to 0. */
#ifndef PLC_REBOOT_DELAY_MS
#define PLC_REBOOT_DELAY_MS              300U
#endif

/* ======================================================================
 * Retain (VREG_RETAIN) storage
 * ==================================================================== */
/* Period of the routine snapshot (written only when the data changed).
 * Shortening it spends Flash endurance: the endurance estimate in
 * flash_define assumes 10 minutes (the product sets that in its splcopts.h;
 * this library default is still 5 minutes). */
#ifndef RETAIN_SNAPSHOT_PERIOD_MS
#define RETAIN_SNAPSHOT_PERIOD_MS        (5U * 60U * 1000U)
#endif

/* 1 = plc_engine_init() registers the emergency snapshot on the PVD
 *     (power-fail) interrupt and arms it in the NVIC.
 * 0 = PVD interrupt left disarmed (board without hold-up energy). */
#ifndef PLC_PVD_EMERGENCY_SAVE_ENABLE
#define PLC_PVD_EMERGENCY_SAVE_ENABLE    1
#endif

/* Minimum time between two PVD emergency writes (bounds Flash wear when
 * the supply chatters around the threshold). */
#ifndef RETAIN_EMERGENCY_MIN_INTERVAL_MS
#define RETAIN_EMERGENCY_MIN_INTERVAL_MS 5000U
#endif

/* ======================================================================
 * App <-> device link (Modbus RTU)
 * ==================================================================== */
/* 1 = build the optional USB-CDC port module (port/usb/): TinyUSB, the CDC
 *     descriptors, and splc_usb_cdc_init(), which registers the USB-CDC pipe
 *     with the App link (port/modbus_link). SimplePLC then OWNS the USB
 *     peripheral and its interrupt: the board file calls splc_usb_cdc_init()
 *     and forwards USB_DRD_FS_IRQHandler to splc_usb_irq(). Needed by the
 *     Zigbee-IO board.
 * 0 = no USB code at all (no TinyUSB, no descriptors). Use this when the host
 *     firmware already owns the USB peripheral: it then feeds the link with
 *     splc_link_input() and installs output() itself (port/modbus_link).
 * USB, UART and interrupts have exactly one owner, so a firmware that already
 * contains TinyUSB must leave this at 0. CMake reads this option from
 * splcopts.h. */
#ifndef SPLC_PORT_USB_CDC
#define SPLC_PORT_USB_CDC                0
#endif

/* Which Modbus library serves the App link. Both sit behind the same public
 * API (plc_modbus_cfg_init / plc_modbus_cfg_add_transport / modbus_config_service)
 * and the same register-map logic; only the thin adapter at the bottom of
 * plc_modbus_cfg.c differs. Default NANO = behaviour (and binary) unchanged.
 * MB is not wired up yet: building with it stops at a clear #error until its
 * adapter (mb_port) lands. ASCII framing (MODBUS_TRANSPORT_KIND_ASCII) needs MB. */
#ifndef SPLC_MODBUS_LIB
#define SPLC_MODBUS_LIB                  SPLC_MODBUS_LIB_NANO
#endif

/* SPLC_MODBUS_LIB_MB, RTU only: floor (ms) for the end-of-frame (T3.5) timer.
 * The timer is max(library T3.5, this). 0 = exactly the library's T3.5
 * (2 ms above 19200 baud, else 38500/baud ms). A master whose bytes arrive in
 * bursts (e.g. a USB-RS485 dongle) can need ~15 ms; the cost is the same
 * amount of extra reply latency. Ignored by SPLC_MODBUS_LIB_NANO. */
#ifndef SPLC_MODBUS_RTU_GAP_MS
#define SPLC_MODBUS_RTU_GAP_MS           0
#endif

/* SPLC_MODBUS_LIB_MB, TCP: a request that stops half-way (the host replaced or
 * dropped the connection; the byte pipe tells the adapter nothing) would glue
 * the NEXT connection's bytes onto it. After this many ms without a byte, while
 * the library holds a partial frame, the adapter drops that frame (it re-opens
 * its single virtual client). Ignored by SPLC_MODBUS_LIB_NANO. */
#ifndef SPLC_MODBUS_TCP_PARTIAL_MS
#define SPLC_MODBUS_TCP_PARTIAL_MS       1000
#endif

/* SPLC_MODBUS_LIB_MB only: Modbus TCP MASTER (port/modbus_tcp_master/, API modbus_tcp_master_*).
 * The HOST owns the sockets (lwIP style): it registers connect/read/write/close callbacks
 * per master; SimplePLC owns the MBAP framing, transaction ids and timeouts. 0 = nothing is
 * built or linked and the binary does not change. Not wired to MB_READ/MB_WRITE yet (the
 * wire has no IP/port field): the host or a board file calls the API itself.
 *   COUNT      : 1..4 TCP masters (one connection / one request in flight each),
 *   CONNECT_MS : how long one request may wait for the host to finish connecting,
 *   RETRY_MS   : pause after a failed connect before the next attempt,
 *   HOST_MAX   : room for the target host string kept inside each master (with NUL). */
#ifndef SPLC_MODBUS_TCP_MASTER_ENABLE
#define SPLC_MODBUS_TCP_MASTER_ENABLE    0
#endif
#ifndef SPLC_MODBUS_TCP_MASTER_COUNT
#define SPLC_MODBUS_TCP_MASTER_COUNT     1
#endif
#ifndef SPLC_MODBUS_TCP_MASTER_CONNECT_MS
#define SPLC_MODBUS_TCP_MASTER_CONNECT_MS 3000
#endif
#ifndef SPLC_MODBUS_TCP_MASTER_RETRY_MS
#define SPLC_MODBUS_TCP_MASTER_RETRY_MS  1000
#endif
#ifndef SPLC_MODBUS_TCP_MASTER_HOST_MAX
#define SPLC_MODBUS_TCP_MASTER_HOST_MAX  40
#endif

/* Modbus slave address the device answers to (1..247). */
#ifndef SPLC_MODBUS_UNIT_ID
#define SPLC_MODBUS_UNIT_ID              1
#endif

/* RX byte ring of the generic App link (port/modbus_link). The port feeds it
 * with splc_link_input(); nanoMODBUS drains it. Must be a power of two and
 * hold at least one maximum Modbus RTU frame (256 bytes). It is the only RX
 * buffer of the App link, whatever the transport (USB-CDC, UART, ...). */
#ifndef SPLC_LINK_RX_BUF_SIZE
#define SPLC_LINK_RX_BUF_SIZE            512
#endif

/* ======================================================================
 * Remote I/O (Gateway: virtual DI/DO carried to I/O boards over RS485)
 * Used by services/plc_io/plc_io_remote.c. Unused (no node added) on boards
 * with local I/O, where it costs a few hundred bytes of RAM.
 * ==================================================================== */
/* Max I/O boards (RS485 slaves) one gateway talks to. */
#ifndef SPLC_REMOTE_MAX_NODES
#define SPLC_REMOTE_MAX_NODES            8
#endif

/* How long to wait for a slave's answer before the request counts as failed. */
#ifndef SPLC_REMOTE_TIMEOUT_MS
#define SPLC_REMOTE_TIMEOUT_MS           100U
#endif

/* Interval between DI/status reads of one node (ms). */
#ifndef SPLC_REMOTE_POLL_MS
#define SPLC_REMOTE_POLL_MS              50U
#endif

/* Consecutive failed requests after which a node is reported offline. */
#ifndef SPLC_REMOTE_OFFLINE_AFTER
#define SPLC_REMOTE_OFFLINE_AFTER        3U
#endif

/* While a node is offline, how often to try it again (ms). */
#ifndef SPLC_REMOTE_RETRY_MS
#define SPLC_REMOTE_RETRY_MS             1000U
#endif

/* ======================================================================
 * System Tags
 * ==================================================================== */
/* System Tags (ICD SPLC-SPEC-SYSTEM-TAGS-006): tags 1000..1007 for the Rule Engine and the
 * read-only Modbus block 0x0820..0x0827 (services/plc_systag/). 0 = no code, no Modbus block;
 * a rule that names tag 1000..1007 then fails COMMIT only for the reason tags >= MAX_TAGS always did. */
#ifndef SPLC_SYSTAG_ENABLE
#define SPLC_SYSTAG_ENABLE               1
#endif

/* ======================================================================
 * Watchdog supervisor (docs/SPLC_Watchdog_Design.md)
 * ==================================================================== */
/* 1 = build services/plc_wdt: software supervisor in front of a hardware watchdog (IWDG). The
 * host registers the kick function and calls plc_wdt_service(). 0 = no code, no RAM. */
#ifndef SPLC_WDG_ENABLE
#define SPLC_WDG_ENABLE                  0
#endif
/* Hardware watchdog timeout the host configured (IWDG prescaler/reload), in ms. The library only
 * uses it for the compile-time checks below; the host port compares it with the real register
 * values at boot. */
#ifndef SPLC_WDG_HW_TIMEOUT_MS
#define SPLC_WDG_HW_TIMEOUT_MS           5000U
#endif
/* How often the host calls plc_wdt_service(). */
#ifndef SPLC_WDG_SERVICE_MS
#define SPLC_WDG_SERVICE_MS              500U
#endif
/* Channel PLC (the engine task): longest allowed gap between two plc_engine_poll() calls. */
#ifndef SPLC_WDG_PLC_TIMEOUT_MS
#define SPLC_WDG_PLC_TIMEOUT_MS          2000U
#endif
/* Time a channel may take until its FIRST plc_wdt_alive() after registration. */
#ifndef SPLC_WDG_BOOT_GRACE_MS
#define SPLC_WDG_BOOT_GRACE_MS           30000U
#endif
/* Extra time given to channel PLC before a Flash erase+write (rule table, retain sector). */
#ifndef SPLC_WDG_FLASH_GRACE_MS
#define SPLC_WDG_FLASH_GRACE_MS          3000U
#endif

/* ======================================================================
 * MQTT Publish (docs/plc_mqtt_design.md section 9)
 * ==================================================================== */
/* 1 = build plc_mqtt and route Modbus 0x0C00..0x0D7F / 0x0E00..0x0E5F to it.
 * 0 = nothing changes (those addresses keep answering exception 0x02). */
#ifndef SPLC_MQTT_ENABLE
#define SPLC_MQTT_ENABLE                 0
#endif

/* ======================================================================
 * REAL (IEEE-754 float32) tags: Tag DataType Registry 0x0080..0x00BF
 * (docs/handoff.md decisions 40 and 41)
 * ==================================================================== */
/* 1 = build plc_tagtype (the table that says which tag is BOOL / INT32 / REAL;
 * staged with the Deploy, saved in the Flash Rule Table record as flag bit 11)
 * AND the float Rule Engine (step R2): the rule record's `flags` byte (wire
 * register 13, high byte) is carried over the wire / CRC / Flash / RAM, and a rule
 * with SPLC_RULE_FLAG_TRIGGER_FLOAT compares float32, and one with both float
 * flags (0x03) scales in float32 (handoff decision 55).
 * 0 = nothing changes: no table, no Flash flag, no rule flags byte, the exact
 * baseline binary (byte-identical, checked with md5 of the .bin). */
#ifndef SPLC_REAL_ENABLE
#define SPLC_REAL_ENABLE                 1
#endif

/* ======================================================================
 * MATH rule block (action_type = 8, SPLC-SPEC-MATH-007): OUT = Op1 <op> Op2 on INT32 or float32.
 * Needs SPLC_REAL_ENABLE = 1 (the rule `flags` byte only exists then).
 * With MATH = 1 the rule's wire reg 13 LOW byte and regs 14..15 (the constant Op2, "aux")
 * are stored and echoed back verbatim through staging / CRC / Flash / read-back; with
 * MATH = 0 they are dropped as before (read back as 0), the exact baseline binary
 * (byte-identical, checked with md5 of the .bin). Default 1: a product that does not set it
 * gets the MATH code, so its binary differs from the pre-MATH one; to compare md5 with the old
 * binary set SPLC_MATH_ENABLE 0 explicitly. */
#ifndef SPLC_MATH_ENABLE
#define SPLC_MATH_ENABLE                 1
#endif

/* How long health bit 3 (MATH_FAULT, 0x0803) stays set after the last MATH fault, in ms.
 * A fault can last one scan (10 ms); the bit must outlive the polling period of the Host. */
#ifndef SPLC_MATH_FAULT_HOLD_MS
#define SPLC_MATH_FAULT_HOLD_MS          3000U
#endif

/* ======================================================================
 * MQTT Subscribe (0x0D80..0x0DFF, ICD SPLC-SPEC-MQTT-002): commands / setpoints
 * from the broker land in tags. Needs SPLC_MQTT_ENABLE = 1 (the broker config and
 * the connection status live there). The library holds the LOGIC and the data;
 * the host subscribes the topics it is asked for (splc_mqtt_sub_get()) and hands
 * every message to splc_mqtt_input() (plc_mqtt_sub.h).
 * 0 = nothing changes: no code, no Flash flag, the exact baseline binary. */
#ifndef SPLC_MQTT_SUB_ENABLE
#define SPLC_MQTT_SUB_ENABLE             0
#endif
/* ======================================================================
 * TCP Client (0x3C00..0x3D9F, docs/firmware/SPLC_LAYOUT_TCP_CLIENT.md): 2 persistent
 * connections the host keeps open. Needs SPLC_MQTT_ENABLE = 1 (its commit goes through the
 * MQTT commit window 0x38E0). The library holds the LOGIC and the data (plc_tcp_client.h);
 * there is no network client in it.
 * 0 = nothing changes: no code, no Flash section, the exact baseline binary. */
#ifndef SPLC_TCP_ENABLE
#define SPLC_TCP_ENABLE                  0
#endif
/* Messages queued per block when the App asks for FIFO delivery (1..8). One is
 * applied per scan. 1 = latest message only (a FIFO request then behaves as such).
 * RAM: 2 blocks x depth x (128 payload + length) bytes. */
#ifndef SPLC_MQTT_SUB_FIFO_DEPTH
#define SPLC_MQTT_SUB_FIFO_DEPTH         1
#endif

/* ======================================================================
 * PULSE_OUT configuration storage (phase 2, window 0x1200..0x12FF)
 * ======================================================================
 * 1 = the library STORES and reads back the PULSE_OUT configuration: 8 blocks x 32 B
 * (16 registers each, 0x1200..0x127F; 0x1280..0x12FF read as 0). It does NOT drive any
 * pulse output: the PULSE_OUT behaviour is ported by the user (services/plc_pulse/plc_pulse.h).
 * The blocks go through the same draft / COMMIT / discard path as the MQTT blocks and are saved
 * in the phase-2 EXT section of the Flash Rule Table record (written only when a block has
 * content, see splc_flash_define.h). Adds up to 256 B to a record.
 * 0 = nothing changes: no code, no Flash segment, the exact baseline binary. The default is 0,
 * like every other optional feature; a product turns it on in its splcopts.h. */
#ifndef SPLC_PULSE_ENABLE
#define SPLC_PULSE_ENABLE                0
#endif

/* ======================================================================
 * Zigbee port configuration (SPLC-SPEC-ZIGBEE-006 v0.2, handoff decision 98)
 * ======================================================================
 * 1 = the Zigbee configuration block 0x1700..0x173F: the App writes role, slave
 * id, PAN id, channel, antenna and the network key through the draft + COMMIT
 * path; the configuration is saved in the Flash Rule Table record (flag bit 8,
 * SPLC_RULE_FLASH_ZIGBEE_FLAG, the LAST section). The library holds the LOGIC and
 * the data only: the host registers its Zigbee port, applies the configuration to
 * the radio module and reports the link state (like Wi-Fi / TLS). The capability
 * bit 0x8000 is declared only after the host has registered a port.
 * 0 = nothing changes: no code, no Flash flag, the exact baseline binary. */
#ifndef SPLC_ZIGBEE_ENABLE
#define SPLC_ZIGBEE_ENABLE               0
#endif

/* ======================================================================
 * Connection indicator (docs/plc_indicator_design.md, handoff decision 99)
 * ======================================================================
 * 1 = three-LED connection indicator (POWER / STATUS / LINK). The library decides what
 * each LED shows; the product registers an LED function and one get_state() per protocol
 * from its own port file (splc_indicators_port.{h,c}, outside the library).
 * 0 = nothing changes: no code, the exact baseline binary. */
#ifndef SPLC_INDICATOR_ENABLE
#define SPLC_INDICATOR_ENABLE            0
#endif
/* Rows of the protocol table (1..8). Static RAM, no heap. */
#ifndef SPLC_INDICATOR_MAX_PROTOCOLS
#define SPLC_INDICATOR_MAX_PROTOCOLS     4
#endif
/* How long one protocol stays on LED LINK when several are not OK (rounded up to whole
 * pattern cycles), and the pause with BOTH LEDs off between two of them. */
#ifndef SPLC_IND_SLOT_MS
#define SPLC_IND_SLOT_MS                 8000
#endif
#ifndef SPLC_IND_GAP_MS
#define SPLC_IND_GAP_MS                  1000
#endif
/* LED STATUS: one flash per this period while CONNECTING / FAILED. */
#ifndef SPLC_IND_STATUS_CONNECTING_MS
#define SPLC_IND_STATUS_CONNECTING_MS    1000
#endif
#ifndef SPLC_IND_STATUS_FAILED_MS
#define SPLC_IND_STATUS_FAILED_MS        2000
#endif
/* STALLED (the task behind a protocol's state stopped): STATUS has its own rhythm. Defaults keep it
 * the same as FAILED. */
#ifndef SPLC_IND_STATUS_STALLED_MS
#define SPLC_IND_STATUS_STALLED_MS       SPLC_IND_STATUS_FAILED_MS
#endif
#ifndef SPLC_IND_STATUS_STALLED_ON_MS
#define SPLC_IND_STATUS_STALLED_ON_MS    SPLC_LED_FLASH_ON_MS
#endif
/* Heartbeat: with every connection OK, STATUS pulses instead of staying on (LINK stays on), so a
 * frozen engine is visible: a pulsing LED is alive, an LED that stopped (on or off) is not.
 * The pulse is drawn by splc_indicator_scan(), i.e. by the PLC scan itself, never by a timer.
 * PERIOD_MS = 0: old behaviour, STATUS steady on. */
#ifndef SPLC_IND_HEARTBEAT_PERIOD_MS
#define SPLC_IND_HEARTBEAT_PERIOD_MS     0
#endif
#ifndef SPLC_IND_HEARTBEAT_ON_MS
#define SPLC_IND_HEARTBEAT_ON_MS         100
#endif

/* Length of one STATUS flash. The scan runs every PLC_SCAN_INTERVAL_MS, so this is also the
 * shortest visible pulse. */
#ifndef SPLC_LED_FLASH_ON_MS
#define SPLC_LED_FLASH_ON_MS             100
#endif

/* ======================================================================
 * Modbus master blocks: MB_READ (0x1000..0x10FF), later MB_WRITE (0x1100..)
 * ==================================================================== */
/* 1 = build the Modbus-master service and enlarge the RS485 master buffers to
 * the protocol maximum (125 registers / 256-byte frame: ~450 bytes more RAM
 * per master instance). 0 = nothing changes: the master keeps its 16-register
 * / 64-byte buffers and the exact code of the Remote I/O link. */
#ifndef SPLC_MBM_ENABLE
#define SPLC_MBM_ENABLE                  1
#endif

/* Number of physical RS-485 ports the device offers to the Modbus-master blocks
 * (MB_READ / MB_WRITE): 1..SPLC_CFG_PORTS (default 4). It is what register 0x0A0A reports and what the
 * App limits its port list to; the firmware allocates one master (about 600 bytes
 * RAM) per port. Which UART serves which port is the host's business: it registers
 * one RS485 port per index with splc_mbm_set_rs485_port() (plc_mbm.h). Baud rate,
 * parity, data/stop bits, inter-frame delay and retries of every port come from the
 * App over the wire (0x1400..0x143F, SPLC-SPEC-MBM-003). */
#ifndef SPLC_MBM_PORT_COUNT
#define SPLC_MBM_PORT_COUNT              1
#endif

/* Frame format of each RS-485 port, for BOTH roles it can take (Modbus Master: MB_READ /
 * MB_WRITE; Modbus Slave: plc_mbs). Fixed at build time, like the .kind a board gives the
 * App link: the wire (0x1400) has no field for it. SPLC_MODBUS_FRAMING_RTU (default) or
 * SPLC_MODBUS_FRAMING_ASCII (":" ... LRC CR LF, hex characters, no T3.5 gap). ASCII needs
 * SPLC_MODBUS_LIB_MB; with NANO any ASCII port is a build error. The device on the other
 * end must use the same format and line settings (ASCII is usually 7E1 / 7O1 / 7N2 / 8N1,
 * set by the App in the port table). Ports above SPLC_MBM_PORT_COUNT are ignored. */
#define SPLC_MODBUS_FRAMING_RTU          0
#define SPLC_MODBUS_FRAMING_ASCII        1

/* How a byte pipe lets the library find the end of an RTU frame (SPLC_MODBUS_LIB_MB only; ASCII
 * has its own delimiters and ignores this). A pipe declares it when it is registered:
 *   SPLC_MODBUS_SYNC_TIMING (0, default): a real UART line -- the 3.5-character silence ends a
 *       frame, exactly as before.
 *   SPLC_MODBUS_SYNC_LENGTH (1): a pipe that does not keep the byte timing (a radio module in
 *       transparent mode, a socket): the end of a request is found from its length (FC01..06 =
 *       8 bytes, FC15/16 = 9 + byte count), the T3.5 timer is only the fallback for anything
 *       else, and a second request that arrives in the same read waits for its turn. */
#define SPLC_MODBUS_SYNC_TIMING          0
#define SPLC_MODBUS_SYNC_LENGTH          1
#ifndef SPLC_MBM_PORT1_FRAMING
#define SPLC_MBM_PORT1_FRAMING           SPLC_MODBUS_FRAMING_RTU
#endif
#ifndef SPLC_MBM_PORT2_FRAMING
#define SPLC_MBM_PORT2_FRAMING           SPLC_MODBUS_FRAMING_RTU
#endif
#ifndef SPLC_MBM_PORT3_FRAMING
#define SPLC_MBM_PORT3_FRAMING           SPLC_MODBUS_FRAMING_RTU
#endif
#ifndef SPLC_MBM_PORT4_FRAMING
#define SPLC_MBM_PORT4_FRAMING           SPLC_MODBUS_FRAMING_RTU
#endif

/* 1 = build MB_WRITE (0x1100..0x11FF, plc_mbw.h): the device writes tags to Modbus
 * slaves (FC05/06/15/16, Direct or Channel-Indexed) through the RS-485 ports of the
 * Modbus master (needs SPLC_MBM_ENABLE = 1, shares its ports and port table). 0 =
 * nothing changes: no code, no Flash flag, the exact baseline binary. */
#ifndef SPLC_MBW_ENABLE
#define SPLC_MBW_ENABLE                  0
#endif

/* 1 = build the Modbus SLAVE serving module (plc_mbs.h, SPLC-SPEC-SLAVE-001): an RS-485 port
 * the App set to the Slave role (0x1400 +14) answers a SCADA master with FC01/02/03/05/06/15/16
 * over the fixed tag map, and the build declares capability MODBUS_SLAVE (0x4000) at 0x0A08.
 * Needs SPLC_MBM_ENABLE = 1 (it shares the port table and the host's UART binding). 0 = nothing
 * changes: no code, the exact baseline binary. */
#ifndef SPLC_MODBUS_SLAVE_ENABLE
#define SPLC_MODBUS_SLAVE_ENABLE         0
#endif

/* 1 = build the Wi-Fi block 0x1300..0x13FF (plc_wifi.h, ICD WIFI-004): the App scans,
 * connects and configures the host's Wi-Fi through a small set of host callbacks
 * (splc_wifi_register()). SimplePLC owns no radio and no Flash for it. 0 = nothing
 * changes: no code, no RAM, the exact baseline binary. */
#ifndef SPLC_WIFI_ENABLE
#define SPLC_WIFI_ENABLE                 0
#endif

/* 1 = build the MQTT TLS certificate block 0x0F00..0x0F46 (plc_mqtt_tls.h, ICD MQTT-003):
 * the App sends the Root CA / client certificate / client key in chunks, SimplePLC checks
 * every chunk and hands it straight to the host (splc_mqtt_tls_register()); the host stores
 * it and loads it into its TLS stack. SimplePLC buffers no certificate and owns no TLS.
 * Needs SPLC_MQTT_ENABLE = 1. 0 = nothing changes: no code, no RAM. */
#ifndef SPLC_MQTT_TLS_CERT_ENABLE
#define SPLC_MQTT_TLS_CERT_ENABLE        0
#endif

/* Number of App-link transports the Modbus config server can serve at once (1..3).
 * 1 = exactly the single transport board_get_modbus_transport() returns: no extra
 * code, no extra RAM, the exact baseline binary. >1 = plc_modbus_cfg_add_transport()
 * accepts that many additional transports (e.g. Modbus TCP next to USB/RS-485), each
 * with its own nanoMODBUS server instance (RAM cost: sizeof(nmbs_t) + a transport
 * struct per extra slot). They share the draft/COMMIT/Flash state: one App at a time. */
#ifndef SPLC_MODBUS_MAX_TRANSPORTS
#define SPLC_MODBUS_MAX_TRANSPORTS       1
#endif

/* Size of the payload buffer in bytes (including the NUL). */
#ifndef SPLC_MQTT_PAYLOAD_MAX
#define SPLC_MQTT_PAYLOAD_MAX            512
#endif

/* Wait before retrying after the host publish function returned < 0 (ms). */
#ifndef SPLC_MQTT_RETRY_MS
#define SPLC_MQTT_RETRY_MS               200U
#endif

/* Lower bound of interval_ms for PERIODIC blocks (ms). */
#ifndef SPLC_MQTT_MIN_INTERVAL_MS
#define SPLC_MQTT_MIN_INTERVAL_MS        100U
#endif

/* 1 = the host client really does TLS; 0 = COMMIT rejects use_tls=1. */
#ifndef SPLC_MQTT_TLS_SUPPORTED
#define SPLC_MQTT_TLS_SUPPORTED          0
#endif

/* ======================================================================
 * Logging
 * ==================================================================== */
/* 1 = SimplePLC builds and uses its own logger (utils/logger/logger.c) and the
 *     board file calls logger_init(). The default.
 * 0 = the host firmware provides "logger.h" + the logger itself and calls
 *     logger_init() on its own (SimplePLC compiles no logger.c and does not
 *     put utils/logger on the include path). CMake reads this option from
 *     splcopts.h. See config/splc_log.h. */
#ifndef SPLC_LOGGER_BUILTIN
#define SPLC_LOGGER_BUILTIN              1
#endif

/* ======================================================================
 * Platform drivers that need a CubeMX peripheral the host may not have
 * ==================================================================== */
/* 1 (default) = SimplePLC builds its STM32H5 driver for that peripheral
 *               (platforms/stm32/stm32h5/rtc, .../adc). It needs the CubeMX
 *               rtc.h / hrtc, resp. adc.h / hadc1, in the project.
 * 0           = the host firmware provides the Layer 1 contract itself
 *               (components/rtc/sx_rtc.h: sx_rtc_set_epoch / sx_rtc_get_epoch /
 *               sx_rtc_is_synced; components/adc/sx_adc.h: sx_adc_init /
 *               sx_adc_read) and SimplePLC compiles no driver for it.
 * CMake reads both options from splcopts.h. With SPLC_RTC_BUILTIN = 0 the
 * linker options --wrap=HAL_RTC_SetTime/SetDate are not added either. */
#ifndef SPLC_RTC_BUILTIN
#define SPLC_RTC_BUILTIN                 1
#endif
#ifndef SPLC_ADC_BUILTIN
#define SPLC_ADC_BUILTIN                 1
#endif
/* SPLC_UART_BUILTIN 1 (default): build the STM32H5 sx_uart driver (platforms/stm32/stm32h5/uart),
 *   which owns HAL_UART_RxCpltCallback() and the UART RX interrupt flow. Boards that bring up
 *   their own UARTs (board_zigbee_io, board_wifi_io) need it.
 * 0: the HOST firmware owns every UART (and its own HAL_UART_RxCpltCallback()); SimplePLC builds
 *   no UART driver and reaches the lines only through byte ports the product registers. Without
 *   this the host and the library both define HAL_UART_RxCpltCallback() -> duplicate symbol.
 *   CMake reads this option from splcopts.h. */
#ifndef SPLC_UART_BUILTIN
#define SPLC_UART_BUILTIN                1
#endif

/* --- External RTC (registered hooks) ----------------------------------
 * 0 (default) = the clock is the Layer 1 contract sx_rtc_*() (built-in STM32H5
 *               RTC, or the host's own sx_rtc_*() when SPLC_RTC_BUILTIN = 0).
 * 1           = the clock is an EXTERNAL chip (I2C/SPI RTC) that the product
 *               owns. SimplePLC has no driver for it: the product registers
 *               two functions (get / set the UTC epoch, optionally "is the
 *               time valid") with plc_rtc_register() (services/plc_rtc/
 *               plc_rtc.h) before plc_engine_init(). Implies SPLC_RTC_BUILTIN 0
 *               (no STM32 RTC driver, no HAL_RTC_Set* wrap) -- you do not have
 *               to set it yourself. Same style as splc_link_register().
 * SPLC_RTC_EXT_READ_PERIOD_MS: the registered get/is_synced hooks are called
 *               at most this often (the time in between is counted from the
 *               system tick), so a slow bus never stalls the 10 ms scan.
 */
#ifndef SPLC_RTC_EXTERNAL
#define SPLC_RTC_EXTERNAL                0
#endif
#ifndef SPLC_RTC_EXT_READ_PERIOD_MS
#define SPLC_RTC_EXT_READ_PERIOD_MS      1000U
#endif
#if SPLC_RTC_EXTERNAL
#undef  SPLC_RTC_BUILTIN
#define SPLC_RTC_BUILTIN                 0
#endif

/* Initial log level: 0 OFF, 1 ERROR, 2 WARNING, 3 INFO, 4 DEBUG. */
#ifndef SPLC_LOG_LEVEL
#define SPLC_LOG_LEVEL                   4
#endif

/* Size of the shared line buffer in logger.c. Longer lines are truncated. */
#ifndef SPLC_LOG_BUFFER_SIZE
#define SPLC_LOG_BUFFER_SIZE             4096
#endif

/* ======================================================================
 * Sanity checks - a bad option should stop the build, not the device
 * ==================================================================== */
#if (SX_OS_USE_FREERTOS != 0) && (SX_OS_USE_FREERTOS != 1)
#error "SX_OS_USE_FREERTOS must be 0 or 1"
#endif
#if (SPLC_PORT_USB_CDC != 0) && (SPLC_PORT_USB_CDC != 1)
#error "SPLC_PORT_USB_CDC must be 0 or 1"
#endif
#if (PLC_PVD_EMERGENCY_SAVE_ENABLE != 0) && (PLC_PVD_EMERGENCY_SAVE_ENABLE != 1)
#error "PLC_PVD_EMERGENCY_SAVE_ENABLE must be 0 or 1"
#endif
#if (SPLC_PLATFORM < SPLC_PLATFORM_STM32H5) || (SPLC_PLATFORM > SPLC_PLATFORM_ESP32)
#error "SPLC_PLATFORM must be one of the SPLC_PLATFORM_* selectors"
#endif
#if (SPLC_BOARD < SPLC_BOARD_ZIGBEE_IO_4DI_4DO) || (SPLC_BOARD > SPLC_BOARD_DTU_WIFI)
#error "SPLC_BOARD must be one of the SPLC_BOARD_* selectors"
#endif
#if (SPLC_FLASH_SIZE_KB < 16)
#error "SPLC_FLASH_SIZE_KB must be the chip's Flash size in KB (at least 16)"
#endif
#if (MAX_RULES < 1) || (MAX_RULES > 100)
#error "MAX_RULES must be 1..100 (Wire Profile V2.0 register windows hold 100 rules)"
#endif
#if (PLC_REBOOT_DELAY_MS < 50)
#error "PLC_REBOOT_DELAY_MS below 50 ms can reset before the Modbus reply is sent"
#endif
#if (SPLC_MODBUS_UNIT_ID < 1) || (SPLC_MODBUS_UNIT_ID > 247)
#error "SPLC_MODBUS_UNIT_ID must be 1..247"
#endif
#if (SPLC_LINK_RX_BUF_SIZE < 256) || ((SPLC_LINK_RX_BUF_SIZE & (SPLC_LINK_RX_BUF_SIZE - 1)) != 0)
#error "SPLC_LINK_RX_BUF_SIZE must be a power of two and at least 256 (one maximum Modbus RTU frame)"
#endif
#if (SPLC_REMOTE_MAX_NODES < 1) || (SPLC_REMOTE_MAX_NODES > 32)
#error "SPLC_REMOTE_MAX_NODES must be 1..32"
#endif
#if (SPLC_REMOTE_TIMEOUT_MS < 20) || (SPLC_REMOTE_TIMEOUT_MS > 2000)
#error "SPLC_REMOTE_TIMEOUT_MS must be 20..2000"
#endif
#if (SPLC_REMOTE_POLL_MS < 10) || (SPLC_REMOTE_POLL_MS > 1000)
#error "SPLC_REMOTE_POLL_MS must be 10..1000"
#endif
#if (SPLC_REMOTE_OFFLINE_AFTER < 1) || (SPLC_REMOTE_OFFLINE_AFTER > 100)
#error "SPLC_REMOTE_OFFLINE_AFTER must be 1..100"
#endif
#if (SPLC_REMOTE_RETRY_MS < 100)
#error "SPLC_REMOTE_RETRY_MS below 100 ms would flood a dead RS485 link"
#endif
#if (SPLC_MQTT_ENABLE != 0) && (SPLC_MQTT_ENABLE != 1)
#error "SPLC_MQTT_ENABLE must be 0 or 1"
#endif
#if (SPLC_MBM_ENABLE != 0) && (SPLC_MBM_ENABLE != 1)
#error "SPLC_MBM_ENABLE must be 0 or 1"
#endif
#if SPLC_MBM_ENABLE && ((SPLC_MBM_PORT_COUNT < 1) || (SPLC_MBM_PORT_COUNT > 15))
#error "SPLC_MBM_PORT_COUNT must be 1..15 (and <= SPLC_CFG_PORTS, checked in plc_mbm.c)"
#endif
#if ((SPLC_MBM_PORT1_FRAMING != 0) && (SPLC_MBM_PORT1_FRAMING != 1)) || \
    ((SPLC_MBM_PORT2_FRAMING != 0) && (SPLC_MBM_PORT2_FRAMING != 1)) || \
    ((SPLC_MBM_PORT3_FRAMING != 0) && (SPLC_MBM_PORT3_FRAMING != 1)) || \
    ((SPLC_MBM_PORT4_FRAMING != 0) && (SPLC_MBM_PORT4_FRAMING != 1))
#error "SPLC_MBM_PORTn_FRAMING must be SPLC_MODBUS_FRAMING_RTU or SPLC_MODBUS_FRAMING_ASCII"
#endif
/* Number of RS-485 ports (1..SPLC_MBM_PORT_COUNT) built for ASCII; sizes the library's ASCII
 * instance tables. 0 = no ASCII master/slave code is built. */
#if SPLC_MBM_ENABLE
#define SPLC_MBM_ASCII_PORTS \
    ( ((SPLC_MBM_PORT_COUNT >= 1) && (SPLC_MBM_PORT1_FRAMING == SPLC_MODBUS_FRAMING_ASCII)) + \
      ((SPLC_MBM_PORT_COUNT >= 2) && (SPLC_MBM_PORT2_FRAMING == SPLC_MODBUS_FRAMING_ASCII)) + \
      ((SPLC_MBM_PORT_COUNT >= 3) && (SPLC_MBM_PORT3_FRAMING == SPLC_MODBUS_FRAMING_ASCII)) + \
      ((SPLC_MBM_PORT_COUNT >= 4) && (SPLC_MBM_PORT4_FRAMING == SPLC_MODBUS_FRAMING_ASCII)) )
#else
#define SPLC_MBM_ASCII_PORTS             0
#endif
#if (SPLC_MODBUS_LIB != SPLC_MODBUS_LIB_NANO) && (SPLC_MODBUS_LIB != SPLC_MODBUS_LIB_MB)
#error "SPLC_MODBUS_LIB must be SPLC_MODBUS_LIB_NANO or SPLC_MODBUS_LIB_MB"
#endif
#if (SPLC_MBM_ASCII_PORTS > 0) && (SPLC_MODBUS_LIB != SPLC_MODBUS_LIB_MB)
#error "an RS-485 port built for ASCII (SPLC_MBM_PORTn_FRAMING) needs SPLC_MODBUS_LIB_MB"
#endif
#if (SPLC_MODBUS_RTU_GAP_MS < 0) || (SPLC_MODBUS_RTU_GAP_MS > 1000)
#error "SPLC_MODBUS_RTU_GAP_MS must be 0..1000"
#endif
#if (SPLC_MODBUS_TCP_PARTIAL_MS < 50) || (SPLC_MODBUS_TCP_PARTIAL_MS > 60000)
#error "SPLC_MODBUS_TCP_PARTIAL_MS must be 50..60000"
#endif
#if (SPLC_MODBUS_TCP_MASTER_ENABLE != 0) && (SPLC_MODBUS_TCP_MASTER_ENABLE != 1)
#error "SPLC_MODBUS_TCP_MASTER_ENABLE must be 0 or 1"
#endif
#if SPLC_MODBUS_TCP_MASTER_ENABLE && (SPLC_MODBUS_LIB != SPLC_MODBUS_LIB_MB)
#error "SPLC_MODBUS_TCP_MASTER_ENABLE needs SPLC_MODBUS_LIB = SPLC_MODBUS_LIB_MB (nanoMODBUS has no non-blocking TCP client)"
#endif
#if (SPLC_MODBUS_TCP_MASTER_COUNT < 1) || (SPLC_MODBUS_TCP_MASTER_COUNT > 4)
#error "SPLC_MODBUS_TCP_MASTER_COUNT must be 1..4"
#endif
#if (SPLC_MODBUS_TCP_MASTER_CONNECT_MS < 100) || (SPLC_MODBUS_TCP_MASTER_CONNECT_MS > 60000)
#error "SPLC_MODBUS_TCP_MASTER_CONNECT_MS must be 100..60000"
#endif
#if (SPLC_MODBUS_TCP_MASTER_RETRY_MS < 0) || (SPLC_MODBUS_TCP_MASTER_RETRY_MS > 60000)
#error "SPLC_MODBUS_TCP_MASTER_RETRY_MS must be 0..60000"
#endif
#if (SPLC_MODBUS_TCP_MASTER_HOST_MAX < 16) || (SPLC_MODBUS_TCP_MASTER_HOST_MAX > 128)
#error "SPLC_MODBUS_TCP_MASTER_HOST_MAX must be 16..128"
#endif
#if (SPLC_MODBUS_MAX_TRANSPORTS < 1) || (SPLC_MODBUS_MAX_TRANSPORTS > 3)
#error "SPLC_MODBUS_MAX_TRANSPORTS must be 1..3"
#endif
#if (SPLC_SYSTAG_ENABLE != 0) && (SPLC_SYSTAG_ENABLE != 1)
#error "SPLC_SYSTAG_ENABLE must be 0 or 1"
#endif
#if (SPLC_WDG_ENABLE != 0) && (SPLC_WDG_ENABLE != 1)
#error "SPLC_WDG_ENABLE must be 0 or 1"
#endif
#if SPLC_WDG_ENABLE
#if (SPLC_WDG_SERVICE_MS < 50) || (SPLC_WDG_SERVICE_MS > 5000)
#error "SPLC_WDG_SERVICE_MS must be 50..5000"
#endif
#if SPLC_WDG_HW_TIMEOUT_MS < (4U * SPLC_WDG_SERVICE_MS)
#error "SPLC_WDG_HW_TIMEOUT_MS must be at least 4 x SPLC_WDG_SERVICE_MS (one late service call must not reset the board)"
#endif
#if SPLC_WDG_HW_TIMEOUT_MS > 60000U
#error "SPLC_WDG_HW_TIMEOUT_MS above 60 s: recovery from a hang would take too long (policy limit, not a hardware limit)"
#endif
#if SPLC_WDG_PLC_TIMEOUT_MS < 100U
#error "SPLC_WDG_PLC_TIMEOUT_MS must be at least 100"
#endif
#endif
#if (SPLC_WIFI_ENABLE != 0) && (SPLC_WIFI_ENABLE != 1)
#error "SPLC_WIFI_ENABLE must be 0 or 1"
#endif
#if (SPLC_MQTT_TLS_CERT_ENABLE != 0) && (SPLC_MQTT_TLS_CERT_ENABLE != 1)
#error "SPLC_MQTT_TLS_CERT_ENABLE must be 0 or 1"
#endif
#if SPLC_MQTT_TLS_CERT_ENABLE && !SPLC_MQTT_ENABLE
#error "SPLC_MQTT_TLS_CERT_ENABLE needs SPLC_MQTT_ENABLE = 1 (the certificates are for the MQTT broker connection)"
#endif
#if (SPLC_MBW_ENABLE != 0) && (SPLC_MBW_ENABLE != 1)
#error "SPLC_MBW_ENABLE must be 0 or 1"
#endif
#if SPLC_MBW_ENABLE && !SPLC_MBM_ENABLE
#error "SPLC_MBW_ENABLE = 1 needs SPLC_MBM_ENABLE = 1 (MB_WRITE shares the RS-485 ports of the Modbus master)"
#endif
#if (SPLC_MODBUS_SLAVE_ENABLE != 0) && (SPLC_MODBUS_SLAVE_ENABLE != 1)
#error "SPLC_MODBUS_SLAVE_ENABLE must be 0 or 1"
#endif
#if SPLC_MODBUS_SLAVE_ENABLE && !SPLC_MBM_ENABLE
#error "SPLC_MODBUS_SLAVE_ENABLE = 1 needs SPLC_MBM_ENABLE = 1 (the Slave module uses the RS-485 ports and port table of the Modbus master)"
#endif
#if (SPLC_REAL_ENABLE != 0) && (SPLC_REAL_ENABLE != 1)
#error "SPLC_REAL_ENABLE must be 0 or 1"
#endif
#if (SPLC_MATH_ENABLE != 0) && (SPLC_MATH_ENABLE != 1)
#error "SPLC_MATH_ENABLE must be 0 or 1"
#endif
#if SPLC_MATH_ENABLE && !SPLC_REAL_ENABLE
#error "SPLC_MATH_ENABLE = 1 needs SPLC_REAL_ENABLE = 1 (a product that sets SPLC_REAL_ENABLE 0 must also set SPLC_MATH_ENABLE 0)"
#endif
#if (SPLC_MATH_FAULT_HOLD_MS < 100U) || (SPLC_MATH_FAULT_HOLD_MS > 60000U)
#error "SPLC_MATH_FAULT_HOLD_MS must be 100..60000"
#endif
#if (SPLC_MQTT_SUB_ENABLE != 0) && (SPLC_MQTT_SUB_ENABLE != 1)
#error "SPLC_MQTT_SUB_ENABLE must be 0 or 1"
#endif
#if SPLC_MQTT_SUB_ENABLE && !SPLC_MQTT_ENABLE
#error "SPLC_MQTT_SUB_ENABLE = 1 needs SPLC_MQTT_ENABLE = 1"
#endif
#if (SPLC_TCP_ENABLE != 0) && (SPLC_TCP_ENABLE != 1)
#error "SPLC_TCP_ENABLE must be 0 or 1"
#endif
#if SPLC_TCP_ENABLE && !SPLC_MQTT_ENABLE
#error "SPLC_TCP_ENABLE = 1 needs SPLC_MQTT_ENABLE = 1"
#endif
#if SPLC_MQTT_SUB_ENABLE && ((SPLC_MQTT_SUB_FIFO_DEPTH < 1) || (SPLC_MQTT_SUB_FIFO_DEPTH > 8))
#error "SPLC_MQTT_SUB_FIFO_DEPTH must be 1..8"
#endif
#if (SPLC_ZIGBEE_ENABLE != 0) && (SPLC_ZIGBEE_ENABLE != 1)
#error "SPLC_ZIGBEE_ENABLE must be 0 or 1"
#endif
#if (SPLC_INDICATOR_ENABLE != 0) && (SPLC_INDICATOR_ENABLE != 1)
#error "SPLC_INDICATOR_ENABLE must be 0 or 1"
#endif
#if SPLC_INDICATOR_ENABLE
#if (SPLC_INDICATOR_MAX_PROTOCOLS < 1) || (SPLC_INDICATOR_MAX_PROTOCOLS > 8)
#error "SPLC_INDICATOR_MAX_PROTOCOLS must be 1..8"
#endif
#if (SPLC_IND_SLOT_MS < 1000) || (SPLC_IND_SLOT_MS > 60000)
#error "SPLC_IND_SLOT_MS must be 1000..60000"
#endif
#if (SPLC_IND_GAP_MS > 10000)
#error "SPLC_IND_GAP_MS must be 0..10000"
#endif
#if (SPLC_IND_HEARTBEAT_PERIOD_MS != 0) && ((SPLC_IND_HEARTBEAT_PERIOD_MS < 200) || (SPLC_IND_HEARTBEAT_PERIOD_MS > 10000))
#error "SPLC_IND_HEARTBEAT_PERIOD_MS must be 0 (off) or 200..10000"
#endif
#if (SPLC_IND_HEARTBEAT_PERIOD_MS != 0) && ((SPLC_IND_HEARTBEAT_ON_MS < 20) || (SPLC_IND_HEARTBEAT_ON_MS * 2 > SPLC_IND_HEARTBEAT_PERIOD_MS))
#error "SPLC_IND_HEARTBEAT_ON_MS must be 20..PERIOD/2"
#endif
#if (SPLC_LED_FLASH_ON_MS < 10) || (SPLC_LED_FLASH_ON_MS > 1000)
#error "SPLC_LED_FLASH_ON_MS must be 10..1000"
#endif
#if (SPLC_IND_STATUS_CONNECTING_MS <= SPLC_LED_FLASH_ON_MS) || (SPLC_IND_STATUS_CONNECTING_MS > 10000)
#error "SPLC_IND_STATUS_CONNECTING_MS must be above SPLC_LED_FLASH_ON_MS and at most 10000"
#endif
#if (SPLC_IND_STATUS_FAILED_MS <= SPLC_LED_FLASH_ON_MS) || (SPLC_IND_STATUS_FAILED_MS > 10000)
#error "SPLC_IND_STATUS_FAILED_MS must be above SPLC_LED_FLASH_ON_MS and at most 10000"
#endif
#if (SPLC_IND_STATUS_STALLED_ON_MS < 10) || (SPLC_IND_STATUS_STALLED_MS <= SPLC_IND_STATUS_STALLED_ON_MS) || (SPLC_IND_STATUS_STALLED_MS > 10000)
#error "SPLC_IND_STATUS_STALLED_ON_MS must be at least 10 and below SPLC_IND_STATUS_STALLED_MS (at most 10000)"
#endif
#endif
#if (SPLC_MQTT_PAYLOAD_MAX < 128) || (SPLC_MQTT_PAYLOAD_MAX > 512)
#error "SPLC_MQTT_PAYLOAD_MAX must be 128..512 (compact JSON worst case is 127 characters + NUL)"
#endif
#if (SPLC_MQTT_RETRY_MS < 10)
#error "SPLC_MQTT_RETRY_MS must be at least 10"
#endif
#if (SPLC_MQTT_MIN_INTERVAL_MS < 10)
#error "SPLC_MQTT_MIN_INTERVAL_MS must be at least 10"
#endif
#if (SPLC_MQTT_TLS_SUPPORTED != 0) && (SPLC_MQTT_TLS_SUPPORTED != 1)
#error "SPLC_MQTT_TLS_SUPPORTED must be 0 or 1"
#endif
#if (SPLC_LOGGER_BUILTIN != 0) && (SPLC_LOGGER_BUILTIN != 1)
#error "SPLC_LOGGER_BUILTIN must be 0 or 1"
#endif
#if (SPLC_RTC_BUILTIN != 0) && (SPLC_RTC_BUILTIN != 1)
#error "SPLC_RTC_BUILTIN must be 0 or 1"
#endif
#if (SPLC_RTC_EXTERNAL != 0) && (SPLC_RTC_EXTERNAL != 1)
#error "SPLC_RTC_EXTERNAL must be 0 or 1"
#endif
#if (SPLC_RTC_EXT_READ_PERIOD_MS < 100U) || (SPLC_RTC_EXT_READ_PERIOD_MS > 60000U)
#error "SPLC_RTC_EXT_READ_PERIOD_MS must be 100..60000"
#endif
#if (SPLC_ADC_BUILTIN != 0) && (SPLC_ADC_BUILTIN != 1)
#error "SPLC_ADC_BUILTIN must be 0 or 1"
#endif
#if (SPLC_UART_BUILTIN != 0) && (SPLC_UART_BUILTIN != 1)
#error "SPLC_UART_BUILTIN must be 0 or 1"
#endif
#if (SPLC_LOG_LEVEL < 0) || (SPLC_LOG_LEVEL > 4)
#error "SPLC_LOG_LEVEL must be 0..4"
#endif
#if (SPLC_LOG_BUFFER_SIZE < 128)
#error "SPLC_LOG_BUFFER_SIZE must be at least 128"
#endif

#endif /* SPLC_OPT_H */