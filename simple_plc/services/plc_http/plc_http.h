#ifndef PLC_HTTP_H
#define PLC_HTTP_H

/* HTTP_CLIENT Outbound slots. The slot storage, draft and Flash image belong to plc_mqtt.c; this
 * module holds what is specific to HTTP. So far: the COMMIT-time check. Built with SPLC_MQTT_ENABLE. */

#include <stdint.h>

/* Check an ENABLED slot with BlockKind = 1 (320 registers). 0 = accepted, otherwise the
 * SPLC_MQTT_COMMIT_ERR_* code to report. */
uint8_t plc_http_slot_check(const uint16_t *slot);

#endif /* PLC_HTTP_H */