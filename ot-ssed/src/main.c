/*
 * Copyright (c) 2020 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include <openthread.h>
#include <openthread/dataset.h>
#include <openthread/error.h>
#include <openthread/ip6.h>
#include <openthread/link.h>
#include <openthread/thread.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "coap_display.h"
#include "display.h"
#include "led.h"
#include "ssed_shell.h"

#if defined(CONFIG_MESH_LOW_POWER)
#include "low_power.h"
#endif

LOG_MODULE_REGISTER(ot_ssed, CONFIG_OT_SSED_LOG_LEVEL);

static void on_state_changed(otChangedFlags flags, void* user_data) {
    otDeviceRole role;

    ARG_UNUSED(user_data);

    if (!(flags & OT_CHANGED_THREAD_ROLE)) return;

    role = otThreadGetDeviceRole(openthread_get_default_instance());
    LOG_INF("Thread role: %s", otThreadDeviceRoleToString(role));

    if (role == OT_DEVICE_ROLE_CHILD) {
        coap_display_start();
    } else {
        coap_display_stop();
    }
}

static struct openthread_state_changed_callback state_cb = {.otCallback = on_state_changed};

// Zephyr applies sleepy mode only in openthread_run(), which with no dataset would start a default network
static otError set_ssed_mode(otInstance* instance) {
    otLinkModeConfig mode = otThreadGetLinkMode(instance);
    otError err;

    mode.mRxOnWhenIdle = false;
    err = otThreadSetLinkMode(instance, mode);
    if (err == OT_ERROR_NONE) err = otLinkSetPollPeriod(instance, CONFIG_SSED_POLL_PERIOD_MS);
    if (err == OT_ERROR_NONE) err = otLinkSetCslPeriod(instance, ssed_csl_period_us());
    return err;
}

static void thread_autostart(void) {
    otInstance* instance = openthread_get_default_instance();
    otError err;

    openthread_mutex_lock();

    err = set_ssed_mode(instance);
    if (err != OT_ERROR_NONE) {
        openthread_mutex_unlock();
        LOG_ERR("Setting SSED mode failed: %s", otThreadErrorToString(err));
        return;
    }

    if (!otDatasetIsCommissioned(instance)) {
        openthread_mutex_unlock();
        LOG_WRN("No Thread network stored. Run once: ot dataset set active <hex>, then reboot "
                "(or: ot ifconfig up, ot thread start)");
        return;
    }

    err = otIp6SetEnabled(instance, true);
    if (err == OT_ERROR_NONE) err = otThreadSetEnabled(instance, true);

    openthread_mutex_unlock();

    if (err != OT_ERROR_NONE) {
        LOG_ERR("Starting Thread failed: %s", otThreadErrorToString(err));
    } else {
        LOG_INF("Thread started from the stored dataset");
    }
}

int main(void) {
    led_init();
    display_init();
    coap_display_init();
    ssed_settings_load();

    openthread_state_changed_callback_register(&state_cb);

#if defined(CONFIG_MESH_LOW_POWER)
    low_power_enable();
#endif

    thread_autostart();
    return 0;
}
