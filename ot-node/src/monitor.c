#include "monitor.h"
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <zephyr/logging/log.h>
#include <openthread/thread.h>
#include <openthread/instance.h>
#include <openthread.h>
#include <openthread/thread_ftd.h>

// 2 hex characters per byte + terminating '\0'
#define EXT_ADDR_STR_LEN (OT_EXT_ADDRESS_SIZE * 2 + 1)

LOG_MODULE_REGISTER(monitor, CONFIG_OT_NODE_MONITOR_LOG_LEVEL);


static void poll_handler(struct k_work* work);
static void on_state_changed(otChangedFlags flags, void* user_data);

/* Caller must hold the OpenThread lock (openthread_mutex_lock). */
static void log_router_table(otInstance* ot);

/* Caller must hold the OpenThread lock (openthread_mutex_lock). */
static void log_child_table(otInstance* ot);

/* Caller must hold the OpenThread lock (openthread_mutex_lock). */
static void log_neighbor_table(otInstance* ot);


static K_WORK_DELAYABLE_DEFINE(poll_work, poll_handler);

static struct openthread_state_changed_callback state_changed_cb = {
        .otCallback = on_state_changed,
};


/*
 * Write an extended address as 16 lowercase hex characters, e.g. "4a243f80373480c0".
 * buf must be at least EXT_ADDR_STR_LEN bytes. Returns buf, so it can be used directly in LOG_INF.
 */
static const char* ext_addr_to_str(const otExtAddress* ext, char* buf, size_t len) {
    if (bin2hex(ext->m8, sizeof(ext->m8), buf, len) == 0) {
        if (len > 0) { buf[0] = '\0'; }
    }

    return buf;
}

static void log_router_table(otInstance* ot) {
    otRouterInfo routerInfo;

    for (uint8_t i = 0; i <= otThreadGetMaxRouterId(ot); ++i) {
        if (otThreadGetRouterInfo(ot, i, &routerInfo) == OT_ERROR_NONE) {
            char ext[EXT_ADDR_STR_LEN];

            LOG_INF("router id=%u rloc16=0x%04x next_hop=%u cost=%u lq_in=%u lq_out=%u age=%u link=%u ext=%s",
                    routerInfo.mRouterId, routerInfo.mRloc16, routerInfo.mNextHop, routerInfo.mPathCost,
                    routerInfo.mLinkQualityIn, routerInfo.mLinkQualityOut, routerInfo.mAge, routerInfo.mLinkEstablished,
                    ext_addr_to_str(&routerInfo.mExtAddress, ext, sizeof(ext)));
        }
    }
}

static void log_child_table(otInstance* ot) {
    otChildInfo childInfo;

    for (uint16_t i = 0; i < otThreadGetMaxAllowedChildren(ot); ++i) {

        if (otThreadGetChildInfoByIndex(ot, i, &childInfo) == OT_ERROR_NONE) {
            if (childInfo.mIsStateRestoring) continue;

            char ext[EXT_ADDR_STR_LEN];

            LOG_INF("child rloc16=0x%04x timeout=%u age=%u lq_in=%u avg_rssi=%d mode=%c%c%c ext=%s", childInfo.mRloc16,
                    childInfo.mTimeout, childInfo.mAge, childInfo.mLinkQualityIn, childInfo.mAverageRssi,
                    childInfo.mRxOnWhenIdle ? 'r' : '-', childInfo.mFullThreadDevice ? 'd' : '-',
                    childInfo.mFullNetworkData ? 'n' : '-', ext_addr_to_str(&childInfo.mExtAddress, ext, sizeof(ext)));
        }
    }
}

static void log_neighbor_table(otInstance* ot) {
    otNeighborInfo neighborInfo;

    otNeighborInfoIterator neighborInfoIter = OT_NEIGHBOR_INFO_ITERATOR_INIT;
    while (otThreadGetNextNeighborInfo(ot, &neighborInfoIter, &neighborInfo) == OT_ERROR_NONE) {
        char ext[EXT_ADDR_STR_LEN];

        LOG_INF("neighbor %s rloc16=0x%04x age=%u avg_rssi=%d last_rssi=%d lq_in=%u ext=%s",
                neighborInfo.mIsChild ? "child" : "router", neighborInfo.mRloc16, neighborInfo.mAge,
                neighborInfo.mAverageRssi, neighborInfo.mLastRssi, neighborInfo.mLinkQualityIn,
                ext_addr_to_str(&neighborInfo.mExtAddress, ext, sizeof(ext)));
    }
}

static void poll_handler(struct k_work* work) {
    otInstance* ot = openthread_get_default_instance();

    openthread_mutex_lock();

    const otDeviceRole role = otThreadGetDeviceRole(ot);
    const uint16_t rloc16 = otThreadGetRloc16(ot);
    LOG_INF("role=%s, rloc=0x%04x", otThreadDeviceRoleToString(role), rloc16);

    if (role == OT_DEVICE_ROLE_CHILD || role == OT_DEVICE_ROLE_ROUTER || role == OT_DEVICE_ROLE_LEADER) {
        log_router_table(ot);
        log_child_table(ot);
        log_neighbor_table(ot);
    }

    openthread_mutex_unlock();


    k_work_schedule(&poll_work, K_SECONDS(CONFIG_OT_NODE_MONITOR_INTERVAL_SEC));
}

static void on_state_changed(otChangedFlags flags, void* user_data) {
    k_work_reschedule(&poll_work, K_NO_WAIT);
}

int monitor_init(void) {
    LOG_INF("Monitor started");

    const int err = openthread_state_changed_callback_register(&state_changed_cb);

    if (err) {
        LOG_ERR("Failed to register state changed callback: %d", err);
        return err;
    }

    k_work_schedule(&poll_work, K_NO_WAIT);

    return 0;
}
