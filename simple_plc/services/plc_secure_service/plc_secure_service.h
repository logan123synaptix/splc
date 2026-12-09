/* plc_secure_service - glue between the hardware-free plc_secure_link and the firmware (Layer 3).
 *
 *   boot (engine task)  : plc_secure_service_init()   reads the 256 B security block + UID, picks the policy,
 *                         starts the handshake task (FreeRTOS build only)
 *   per transport       : plc_secure_service_wrap()   returns a modbus_transport_t that goes through the link
 *   every engine poll   : plc_secure_service_poll()   bare-metal build: runs one queued handshake (~11 ms);
 *                         FreeRTOS build: does nothing (the task does it)
 *
 * SPLC_SECURE_ENABLE = 0 (default): wrap() copies the transport unchanged, init()/poll() do nothing.
 * Set SPLC_SECURE_ENABLE 1 in splcopts.h to switch the secure link on.
 * Needs splc_dev_keys.h (NOT in git, see splc_dev_keys.example.h). */
#ifndef PLC_SECURE_SERVICE_H
#define PLC_SECURE_SERVICE_H

#include <stdbool.h>
#include "modbus_transport.h"

#ifndef SPLC_SECURE_ENABLE
#define SPLC_SECURE_ENABLE 0
#endif

#ifndef PLC_SECURE_SERVICE_MAX_LINKS
#define PLC_SECURE_SERVICE_MAX_LINKS 2U     /* board transport + TCP */
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Once, from the engine task (or main() bare-metal), before any wrap(). */
void plc_secure_service_init(void);

/* *out = *in, routed through the secure link when SPLC_SECURE_ENABLE. false: no free link slot
 * (*out is then still a plain copy of *in, so the caller may decide to refuse it). */
bool plc_secure_service_wrap(const modbus_transport_t *in, modbus_transport_t *out);

/* Call it every plc_engine_poll(). */
void plc_secure_service_poll(void);

#ifdef __cplusplus
}
#endif

#endif