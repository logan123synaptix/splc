/* Chạy đúng các callback Modbus thật của plc_modbus_cfg.c trên host (include thẳng file .c).
 * Lệnh từ stdin: "r addr qty" | "w6 addr val" | "w16 addr qty val" ; in mã lỗi rồi dữ liệu. */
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

int main(void)
{
    char op[8];
    unsigned a, b, c;
    while (scanf("%7s %u %u", op, &a, &b) == 3) {
        uint16_t regs[125] = {0};
        if (strcmp(op, "blk") == 0) {          /* dump the read-dispatch table: start end has_cb */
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