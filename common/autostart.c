#include "autostart.h"

#include <openthread.h>
#include <openthread/dataset.h>
#include <openthread/ip6.h>
#include <openthread/thread.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(autostart, CONFIG_MESH_COMMON_LOG_LEVEL);

void thread_autostart(thread_setup_t setup) {
    otInstance* instance = openthread_get_default_instance();
    otError err = OT_ERROR_NONE;

    openthread_mutex_lock();

    if (setup != NULL) err = setup(instance);
    if (err != OT_ERROR_NONE) {
        openthread_mutex_unlock();
        LOG_ERR("Thread setup failed: %s", otThreadErrorToString(err));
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
