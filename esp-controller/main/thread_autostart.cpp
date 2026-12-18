#include "thread_autostart.h"

#include <esp_log.h>
#include <esp_openthread.h>
#include <esp_openthread_lock.h>
#include <openthread/dataset.h>
#include <openthread/ip6.h>
#include <openthread/srp_server.h>
#include <openthread/thread.h>
#include <openthread/thread_ftd.h>

#include <cstdlib>
#include <cstring>

static const char* TAG = "thread_autostart";

// Stores MESH_DATASET_HEX as the active dataset unless the board is already on that network.
// Networks are told apart by the extended PAN ID, which is random per dataset. A node that is
// already on the network keeps its stored copy, because the leader may have updated it since.
static otError apply_built_in_dataset(otInstance* instance) {
    const char* hex = MESH_DATASET_HEX;
    size_t hex_len = strlen(hex);
    if (hex_len == 0) return OT_ERROR_NONE;

    // static: these are large, and the main task's stack is small. Only called once, from app_main.
    static otOperationalDatasetTlvs tlvs;
    static otOperationalDataset wanted, stored;
    if (hex_len % 2 != 0 || hex_len / 2 > sizeof(tlvs.mTlvs)) return OT_ERROR_INVALID_ARGS;
    for (size_t i = 0; i < hex_len / 2; i++) {
        char byte[3] = {hex[2 * i], hex[2 * i + 1], '\0'};
        char* end;
        tlvs.mTlvs[i] = static_cast<uint8_t>(strtoul(byte, &end, 16));
        if (*end != '\0') return OT_ERROR_INVALID_ARGS;
    }
    tlvs.mLength = hex_len / 2;

    otError err = otDatasetParseTlvs(&tlvs, &wanted);
    if (err != OT_ERROR_NONE) return err;

    if (otDatasetGetActive(instance, &stored) == OT_ERROR_NONE &&
        memcmp(&stored.mExtendedPanId, &wanted.mExtendedPanId, sizeof(wanted.mExtendedPanId)) == 0) {
        return OT_ERROR_NONE;
    }

    ESP_LOGI(TAG, "Storing the built-in dataset (network \"%s\")", wanted.mNetworkName.m8);
    return otDatasetSetActiveTlvs(instance, &tlvs);
}

void thread_autostart() {
    otInstance* instance = esp_openthread_get_instance();
    if (instance == nullptr) {
        ESP_LOGE(TAG, "OpenThread is not running");
        return;
    }

    esp_openthread_lock_acquire(portMAX_DELAY);

    // The Matter stack may already have started Thread from the stored dataset. The dataset and the
    // child limit can be changed only while Thread is stopped.
    otThreadSetEnabled(instance, false);

    otError err = apply_built_in_dataset(instance);
    if (err != OT_ERROR_NONE) {
        esp_openthread_lock_release();
        ESP_LOGE(TAG, "Built-in dataset rejected: %s (regenerate thread.dataset and rebuild)",
                 otThreadErrorToString(err));
        return;
    }

    if (!otDatasetIsCommissioned(instance)) {
        esp_openthread_lock_release();
        ESP_LOGW(TAG, "No Thread network stored. Build with a thread.dataset (scripts/dataset.sh), or run: "
                      "matter esp ot_cli dataset set active <hex>, then reboot");
        return;
    }

    // A plain router in the mesh: low parent priority, so the sleepy nodes pick the nRF routers as
    // parents (OpenThread cannot forbid children: the child limit is at least 1)
    err = otThreadSetParentPriority(instance, -1);
    if (err == OT_ERROR_NONE) err = otIp6SetEnabled(instance, true);
    if (err == OT_ERROR_NONE) err = otThreadSetEnabled(instance, true);
    // The plug registers its IPv6 address here; the mesh has no Border Router to do it
    if (err == OT_ERROR_NONE) otSrpServerSetEnabled(instance, true);

    esp_openthread_lock_release();

    if (err != OT_ERROR_NONE) {
        ESP_LOGE(TAG, "Starting Thread failed: %s", otThreadErrorToString(err));
    } else {
        ESP_LOGI(TAG, "Thread started from the stored dataset, SRP server enabled");
    }
}
