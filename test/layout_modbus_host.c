/* Chạy đúng các callback Modbus thật của plc_modbus_cfg.c trên host (include thẳng file .c).
 * Lệnh từ stdin: "r addr qty" | "w6 addr val" | "w16 addr qty val" | "blk 0 0" | "who 0 0" | "clr 0 0" ; in mã lỗi rồi dữ liệu. */
#include <stdio.h>
#include <string.h>
#include "plc_modbus_cfg.c"

/* Stub cho đường đọc 0x0A08 (các module này không được dịch vào bài test). */
SPLC_DeviceResourceInfo g_device_resource_info;
SPLC_RuleRecord g_rule_table[MAX_RULES];   /* Active Rule Table read path (all zero) */
uint32_t plc_http_capabilities(void)       { return 0; }
#if SPLC_WIFI_ENABLE
uint32_t plc_wifi_capabilities(void)       { return 0; }
#endif
#if SPLC_MQTT_TLS_CERT_ENABLE
uint32_t plc_mqtt_tls_capabilities(void)   { return 0; }
#endif
#if SPLC_TCP_ENABLE
uint32_t plc_tcp_client_capabilities(void) { return 0; }
#endif
#if SPLC_ZIGBEE_ENABLE
uint32_t plc_zigbee_capability(void)       { return 0; }
#endif

/* Write-dispatch probes (comments in English). The write functions of the modules below are not linked in
 * this test. Each stub records which module the dispatch chose and the offset it was given:
 *   "who 0 0" prints "id offset" of the last call, "clr 0 0" resets (id 0 = no module called).
 * ids: 1 FB, 2 PULSE, 3 WIFI, 4 ZIGBEE, 5 PUB, 6 BROKER, 7 WILL, 8 HEADERS, 9 COMMIT, 10 TLS, 11 TCP,
 * 12 SUB, 13 MB_READ, 14 MB_WRITE, 15 PORT_TABLE. */
static unsigned g_who_id, g_who_off;
#define WHO(id, off) do { g_who_id = (id); g_who_off = (off); } while (0)
plc_fb_write_result_t plc_fb_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(1, o); return (plc_fb_write_result_t)0; }
#if SPLC_PULSE_ENABLE
plc_pulse_write_result_t plc_pulse_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(2, o); return (plc_pulse_write_result_t)0; }
#endif
#if SPLC_WIFI_ENABLE
plc_wifi_write_result_t plc_wifi_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(3, o); return (plc_wifi_write_result_t)0; }
#endif
#if SPLC_ZIGBEE_ENABLE
plc_zigbee_write_result_t plc_zigbee_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(4, o); return (plc_zigbee_write_result_t)0; }
#endif
#if SPLC_MQTT_ENABLE
plc_mqtt_write_result_t plc_mqtt_telemetry_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(5, o); return (plc_mqtt_write_result_t)0; }
plc_mqtt_write_result_t plc_mqtt_broker_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(6, o); return (plc_mqtt_write_result_t)0; }
plc_mqtt_write_result_t plc_mqtt_will_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(7, o); return (plc_mqtt_write_result_t)0; }
plc_mqtt_write_result_t plc_mqtt_headers_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(8, o); return (plc_mqtt_write_result_t)0; }
plc_mqtt_write_result_t plc_mqtt_commit_write(uint16_t o, uint16_t q, const uint16_t *r, bool (*save)(void)) { (void)q; (void)r; (void)save; WHO(9, o); return (plc_mqtt_write_result_t)0; }
#endif
#if SPLC_MQTT_TLS_CERT_ENABLE
plc_mqtt_tls_write_result_t plc_mqtt_tls_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(10, o); return (plc_mqtt_tls_write_result_t)0; }
#endif
#if SPLC_TCP_ENABLE
plc_tcp_write_result_t plc_tcp_client_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(11, o); return (plc_tcp_write_result_t)0; }
#endif
#if SPLC_MQTT_SUB_ENABLE
plc_mqtt_sub_write_result_t plc_mqtt_sub_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(12, o); return (plc_mqtt_sub_write_result_t)0; }
#endif
/* The MB modules are linked for real in some tests; define WHO_STUBS_MB (in splcopts.h) to probe them too. */
#ifdef WHO_STUBS_MB
#if SPLC_MBM_ENABLE
plc_mbm_write_result_t plc_mbm_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(13, o); return (plc_mbm_write_result_t)0; }
plc_mbm_write_result_t plc_mbm_ports_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(15, o); return (plc_mbm_write_result_t)0; }
#endif
#if SPLC_MBW_ENABLE
plc_mbw_write_result_t plc_mbw_write(uint16_t o, uint16_t q, const uint16_t *r) { (void)q; (void)r; WHO(14, o); return (plc_mbw_write_result_t)0; }
#endif
#endif

int main(void)
{
    char op[8];
    unsigned a, b, c;
    while (scanf("%7s %u %u", op, &a, &b) == 3) {
        uint16_t regs[125] = {0};
        if (strcmp(op, "who") == 0) {           /* last write-dispatch probe: id offset */
            printf("%u %u", g_who_id, g_who_off);
        } else if (strcmp(op, "clr") == 0) {
            g_who_id = g_who_off = 0;
            printf("0");
        } else if (strcmp(op, "blk") == 0) {          /* dump the read-dispatch table: start end has_cb */
            for (size_t i = 0; i < NUM_BLOCKS; i++) printf("%s%u %u %d", i ? "\n" : "", s_blocks[i].start_addr, s_blocks[i].end_addr, s_blocks[i].read_cb != NULL);
        } else if (strcmp(op, "r") == 0) {
            printf("%d", (int)cb_read_holding_registers((uint16_t)a, (uint16_t)b, regs, 1, NULL));
            for (unsigned i = 0; i < b; i++) printf(" %u", regs[i]);
        } else if (strcmp(op, "w6") == 0) {
            printf("%d", (int)cb_write_single_register((uint16_t)a, (uint16_t)b, 1, NULL));
        } else {
            if (scanf("%u", &c) != 1) return 1;
            for (unsigned i = 0; i < b; i++) regs[i] = (uint16_t)c;
            printf("%d", (int)cb_write_multiple_registers((uint16_t)a, (uint16_t)b, regs, 1, NULL));
        }
        printf("\n");
        fflush(stdout);
    }
    return 0;
}