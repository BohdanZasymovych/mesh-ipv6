#include "autostart.h"

#include <openthread.h>
#include <openthread/dataset.h>
#include <openthread/ip6.h>
#include <openthread/thread.h>
#include <string.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(autostart, CONFIG_MESH_COMMON_LOG_LEVEL);

// Stores CONFIG_MESH_DATASET_HEX as the active dataset unless the board is already on that network.
// Networks are told apart by the extended PAN ID, which is random per dataset. A node that is
// already on the network keeps its stored copy, because the leader may have updated it since.
static otError apply_built_in_dataset(otInstance* instance) {
    const char* hex = CONFIG_MESH_DATASET_HEX;
    size_t hex_len = strlen(hex);
    if (hex_len == 0) return OT_ERROR_NONE;

    // static: these are large, and the main thread's stack is small. Only called once, from main.
    static otOperationalDatasetTlvs tlvs;
    static otOperationalDataset wanted, stored;
    if (hex_len % 2 != 0 || hex_len / 2 > sizeof(tlvs.mTlvs)) return OT_ERROR_INVALID_ARGS;
    tlvs.mLength = hex2bin(hex, hex_len, tlvs.mTlvs, sizeof(tlvs.mTlvs));

    otError err = otDatasetParseTlvs(&tlvs, &wanted);
    if (err != OT_ERROR_NONE) return err;

    if (otDatasetGetActive(instance, &stored) == OT_ERROR_NONE &&
        memcmp(&stored.mExtendedPanId, &wanted.mExtendedPanId, sizeof(wanted.mExtendedPanId)) == 0) {
        return OT_ERROR_NONE;
    }

    LOG_INF("Storing the built-in dataset (network \"%s\")", wanted.mNetworkName.m8);
    return otDatasetSetActiveTlvs(instance, &tlvs);
}

void thread_autostart(thread_setup_t setup) {
    otInstance* instance = openthread_get_default_instance();
    otError err = OT_ERROR_NONE;

    openthread_mutex_lock();

    err = apply_built_in_dataset(instance);
    if (err != OT_ERROR_NONE) {
        openthread_mutex_unlock();
        LOG_ERR("Built-in dataset rejected: %s (regenerate thread.dataset and rebuild)", otThreadErrorToString(err));
        return;
    }

    if (setup != NULL) err = setup(instance);
    if (err != OT_ERROR_NONE) {
        openthread_mutex_unlock();
        LOG_ERR("Thread setup failed: %s", otThreadErrorToString(err));
        return;
    }

    if (!otDatasetIsCommissioned(instance)) {
        openthread_mutex_unlock();
        LOG_WRN("No Thread network stored. Build with a thread.dataset (scripts/dataset.sh), or run: "
                "ot dataset set active <hex>, then reboot");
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
