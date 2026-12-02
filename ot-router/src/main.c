/*
 * Copyright (c) 2020 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include <openthread.h>
#include <openthread/dataset.h>
#include <openthread/error.h>
#include <openthread/ip6.h>
#include <openthread/thread.h>
#include <openthread/thread_ftd.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "led.h"
#include "storage_coap.h"

LOG_MODULE_REGISTER(ot_router, CONFIG_OT_ROUTER_LOG_LEVEL);

static void become_router_handler(struct k_work* work) {
    otInstance* instance = openthread_get_default_instance();
    otError err = OT_ERROR_NONE;
    bool child;

    ARG_UNUSED(work);

    openthread_mutex_lock();
    child = otThreadGetDeviceRole(instance) == OT_DEVICE_ROLE_CHILD;
    if (child) err = otThreadBecomeRouter(instance);
    openthread_mutex_unlock();

    if (child && err != OT_ERROR_NONE) LOG_WRN("Requesting the router role failed: %s", otThreadErrorToString(err));
}

static K_WORK_DEFINE(become_router_work, become_router_handler);

static void on_state_changed(otChangedFlags flags, void* user_data) {
    otInstance* instance = openthread_get_default_instance();
    otDeviceRole role;

    ARG_UNUSED(user_data);

    if (!(flags & OT_CHANGED_THREAD_ROLE)) return;

    role = otThreadGetDeviceRole(instance);
    LOG_INF("ROLE role=%s rloc16=0x%04x rx_ms=%lld", otThreadDeviceRoleToString(role), otThreadGetRloc16(instance),
            k_uptime_get());

    // A router-eligible device attaches as a child first and would wait up to 2 min before upgrading
    if (IS_ENABLED(CONFIG_ROUTER_STAY_ROUTER) && role == OT_DEVICE_ROLE_CHILD) k_work_submit(&become_router_work);
}

static struct openthread_state_changed_callback state_cb = {.otCallback = on_state_changed};

static void thread_autostart(void) {
    otInstance* instance = openthread_get_default_instance();
    otError err;

    openthread_mutex_lock();

    if (IS_ENABLED(CONFIG_ROUTER_STAY_ROUTER)) otThreadSetRouterEligible(instance, true);

    if (!otDatasetIsCommissioned(instance)) {
        openthread_mutex_unlock();
        LOG_WRN("No Thread network stored. Create one: ot dataset init new, ot dataset commit active, "
                "ot ifconfig up, ot thread start. Or join one: ot dataset set active <hex>, ot ifconfig up, "
                "ot thread start");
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
    openthread_state_changed_callback_register(&state_cb);
    storage_coap_start();
    thread_autostart();
    return 0;
}
