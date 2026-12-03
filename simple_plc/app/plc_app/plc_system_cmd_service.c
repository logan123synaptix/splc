#include "splc_opt.h"
#include "plc_system_cmd_service.h"

#include <stdbool.h>
#include <stdint.h>

#include "plc_modbus_cfg.h"
#include "plc_system_cmd.h"
#include "plc_system_clear.h"
#include "plc_error.h"
#include "plc_retain.h"
#include "splc_log.h"
#include "sx_system.h"
#include "sx_time.h"

/*
 * Grace period between accepting SPLC_SYSTEM_CMD_REBOOT and actually
 * calling sx_system_reset(). Needed because plc_modbus_cfg.c's
 * write_system_command() only QUEUES the FC06 response byte -- the USB
 * CDC transport (sx_usb_tiny_write(), tud_cdc_write_flush()) does not
 * synchronously guarantee the App has received it by the time this
 * function is first called with the pending command. Reboot
 * unconditionally right away and, on real hardware, the App's Modbus
 * client is left waiting on a response that a reset MCU can now never
 * send -- indistinguishable, from the App's side, from the exact
 * "operation has timed out" symptom already diagnosed once in this
 * project for a different reason (see docs/handoff.md). A few scan
 * cycles' delay costs nothing (REBOOT is not latency-sensitive) and is
 * comfortably longer than one USB Full-Speed frame's transmission time.
 *
 * PLC_REBOOT_DELAY_MS is a product option (splcopts.h; default 300 ms in
 * config/splc_opt.h).
 */

static const char *TAG = "PLC_SYS_CMD";

/* SPLC_SYSTEM_CMD_NONE (0) is never a valid "reboot pending" tick value
 * on its own, but 0 IS a legitimate sx_get_tick_ms() reading right after
 * boot -- so this uses a separate bool, not "tick == 0", to mean
 * "no reboot pending". */
static bool     s_reboot_pending    = false;
static uint32_t s_reboot_due_tick   = 0;

void plc_system_cmd_service(void)
{
    /* A reboot is already pending: don't look for a NEW command this
     * cycle (there is nothing more to accept while one is in flight),
     * just check whether the grace period has elapsed yet. */
    if (s_reboot_pending) {
        uint32_t now = sx_get_tick_ms();
        /* Unsigned-subtraction wraparound-safe "has now reached
         * s_reboot_due_tick yet" check (same pattern as plc_engine.c's
         * own scan-cycle pacing) -- correct across the ~49.7-day
         * sx_get_tick_ms() wraparound, unlike a plain `now >= due` would
         * be right at the wrap boundary. */
        if ((uint32_t)(now - s_reboot_due_tick) < 0x80000000U) {
            sx_system_reset(); /* Does not return. */
        }
        return;
    }

    SPLC_SystemCommand cmd = plc_modbus_cfg_get_pending_system_command();

    switch (cmd) {
        case SPLC_SYSTEM_CMD_NONE:
            /* Nothing to do -- the overwhelmingly common case. */
            break;

        case SPLC_SYSTEM_CMD_REBOOT:
            /*
             * Save the retain tags first. Rules (counters, accumulators) change VREG_RETAIN
             * values between the 5-minute safety-net snapshots and COMMIT_RETAIN only covers
             * what a Host wrote in diag, so a REBOOT right after a change used to lose it.
             * Runs here, in the main loop, like the rule COMMIT's Flash write; a record is
             * only written when a retain tag differs from the newest saved one. A failed
             * write does not block the reboot: the previous record stays valid in Flash.
             * Any diag draft was already dropped by write_system_command() (baseline reset).
             * The grace period starts AFTER the write, so the Flash time never eats into the
             * time the App needs to receive the FC06 answer.
             */
            if (retain_has_unsaved_changes() && !retain_snapshot_write()) {
                log_warn(TAG, "reboot: retain snapshot not written, the previous record stays");
            }
            s_reboot_pending  = true;
            s_reboot_due_tick = sx_get_tick_ms() + PLC_REBOOT_DELAY_MS;
            /* SYSTEM_COMMAND_RESULT.status already reads ACCEPTED (set by
             * write_system_command() the moment the command was decoded);
             * intentionally not flipped to DONE here, or anywhere -- see
             * plc_system_cmd_service.h's doc-comment on why a successful
             * reboot has no "after" to report DONE in. */
            break;

        case SPLC_SYSTEM_CMD_CLEAR_RULES:
        case SPLC_SYSTEM_CMD_CLEAR_RETAIN:
        case SPLC_SYSTEM_CMD_FACTORY_RESET:
        {
            /*
             * Scope (handoff 2.3 step 6, confirmed by the project owner):
             * CLEAR_RULES = empty Active Rule Table, CLEAR_RETAIN = all
             * retain tags to 0, FACTORY_RESET = both. Done by writing a new
             * EMPTY record through the verified save paths, not by erasing
             * sectors -- see plc_system_clear.h for why (power loss safe).
             *
             * Runs synchronously here (same as the rule COMMIT, which also
             * saves to Flash inside one scan cycle). CLEAR_RULES and
             * CLEAR_RETAIN do NOT reboot (RAM and Flash agree after the call).
             * FACTORY_RESET erases the Rule, Config, Payload, Retain and Retain
             * backup sectors and then DOES reset the MCU, with the same grace
             * period as REBOOT so the App still receives the answer. The retain
             * snapshot REBOOT takes is skipped on purpose (the store is frozen).
             * On failure there is no reset: the result is ERROR and the App can
             * repeat the command.
             *
             * write_system_command() already ran the Step 5 baseline reset
             * (tags the Host wrote in diag go back to 0) before queueing
             * this command.
             */
            bool ok;
            if (cmd == SPLC_SYSTEM_CMD_CLEAR_RULES) {
                ok = plc_clear_rules();
            } else if (cmd == SPLC_SYSTEM_CMD_CLEAR_RETAIN) {
                ok = plc_clear_retain();
            } else {
                ok = plc_factory_reset();
            }

            if (ok) {
                plc_modbus_cfg_set_system_command_result(SPLC_CMD_STATUS_DONE, SPLC_ERROR_NONE);
                if (cmd == SPLC_SYSTEM_CMD_FACTORY_RESET) {
                    s_reboot_pending  = true;
                    s_reboot_due_tick = sx_get_tick_ms() + PLC_REBOOT_DELAY_MS;
                }
            } else {
                plc_modbus_cfg_set_system_command_result(SPLC_CMD_STATUS_ERROR, SPLC_ERROR_FLASH);
            }
            break;
        }

        default:
            /* write_system_command() already rejects any value outside
             * SPLC_SystemCommand with SPLC_CMD_STATUS_ERROR before it
             * would ever become s_pending_system_command, so this is
             * unreachable in practice -- kept only so the switch has no
             * silently-unhandled case if the enum grows later. */
            break;
    }
}