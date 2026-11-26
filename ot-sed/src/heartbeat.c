#include "heartbeat.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <openthread.h>
#include <openthread/coap.h>
#include <openthread/error.h>
#include <openthread/link.h>
#include <openthread/message.h>
#include <openthread/thread.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(heartbeat, CONFIG_OT_SED_LOG_LEVEL);

#define HB_URI_PATH    "hb"
#define HB_PAYLOAD_MAX 64

static void periodic_handler(struct k_work* work);
static void send_now_handler(struct k_work* work);

static K_WORK_DELAYABLE_DEFINE(periodic_work, periodic_handler);
static K_WORK_DEFINE(send_now_work, send_now_handler);

static atomic_t running;
static atomic_t period_s = ATOMIC_INIT(CONFIG_SED_HEARTBEAT_PERIOD_SEC);

// Guarded by the OpenThread mutex
static uint32_t seq;
static bool target_valid;
static otIp6Address target_addr;
static char target_str[OT_IP6_ADDRESS_STRING_SIZE];
static char last_result[48] = "none yet";

// What to send: replace with sensor data later
static int build_payload(otInstance* instance, uint32_t n, char* buf, size_t len) {
    otExtAddress eui64;

    otLinkGetFactoryAssignedIeeeEui64(instance, &eui64);

    int ret = snprintf(buf, len, "{\"id\":\"%02x%02x\",\"seq\":%u,\"up\":%u}", eui64.m8[6], eui64.m8[7],
                       (unsigned int) n, (unsigned int) (k_uptime_get() / MSEC_PER_SEC));

    return (ret < 0 || (size_t) ret >= len) ? -ENOMEM : ret;
}

static void response_handler(void* context, otMessage* message, const otMessageInfo* info, otError result) {
    unsigned int n = (unsigned int) (uintptr_t) context;

    ARG_UNUSED(info);

    if (result == OT_ERROR_NONE) {
        unsigned int code = otCoapMessageGetCode(message);

        snprintf(last_result, sizeof(last_result), "seq %u: response %u.%02u", n, code >> 5, code & 0x1f);
        LOG_INF("Heartbeat %u: response %u.%02u", n, code >> 5, code & 0x1f);
    } else {
        snprintf(last_result, sizeof(last_result), "seq %u: %s", n, otThreadErrorToString(result));
        LOG_WRN("Heartbeat %u: no response (%s)", n, otThreadErrorToString(result));
    }
}

static otError coap_post(otInstance* instance, const char* payload, size_t len, uint32_t n) {
    otMessageInfo info;
    otMessage* message;
    otError err;

    message = otCoapNewMessage(instance, NULL);
    if (message == NULL) return OT_ERROR_NO_BUFS;

    otCoapMessageInit(message, OT_COAP_TYPE_CONFIRMABLE, OT_COAP_CODE_POST);
    otCoapMessageGenerateToken(message, OT_COAP_DEFAULT_TOKEN_LENGTH);

    err = otCoapMessageAppendUriPathOptions(message, HB_URI_PATH);
    if (err == OT_ERROR_NONE) err = otCoapMessageAppendContentFormatOption(message, OT_COAP_OPTION_CONTENT_FORMAT_JSON);
    if (err == OT_ERROR_NONE) err = otCoapMessageSetPayloadMarker(message);
    if (err == OT_ERROR_NONE) err = otMessageAppend(message, payload, len);
    if (err == OT_ERROR_NONE) {
        memset(&info, 0, sizeof(info));
        info.mPeerAddr = target_addr;
        info.mPeerPort = OT_DEFAULT_COAP_PORT;
        err = otCoapSendRequest(instance, message, &info, response_handler, (void*) (uintptr_t) n);
    }

    // On success the stack owns the message
    if (err != OT_ERROR_NONE) otMessageFree(message);

    return err;
}

static void send_heartbeat(void) {
    otInstance* instance = openthread_get_default_instance();
    char payload[HB_PAYLOAD_MAX];
    uint32_t n = ++seq;
    otError err;
    int len;

    if (!target_valid) {
        snprintf(last_result, sizeof(last_result), "seq %u: no target", (unsigned int) n);
        LOG_WRN("Heartbeat %u skipped: no target. Set one with: sed target <router ML-EID>", (unsigned int) n);
        return;
    }

    if (otThreadGetDeviceRole(instance) < OT_DEVICE_ROLE_CHILD) {
        snprintf(last_result, sizeof(last_result), "seq %u: not attached", (unsigned int) n);
        LOG_WRN("Heartbeat %u skipped: not attached to a Thread network", (unsigned int) n);
        return;
    }

    len = build_payload(instance, n, payload, sizeof(payload));
    if (len < 0) {
        snprintf(last_result, sizeof(last_result), "seq %u: payload too long", (unsigned int) n);
        LOG_ERR("Heartbeat %u: payload does not fit in %d bytes", (unsigned int) n, HB_PAYLOAD_MAX);
        return;
    }

    err = coap_post(instance, payload, len, n);
    if (err != OT_ERROR_NONE) {
        snprintf(last_result, sizeof(last_result), "seq %u: send failed (%s)", (unsigned int) n,
                 otThreadErrorToString(err));
        LOG_WRN("Heartbeat %u: send failed (%s)", (unsigned int) n, otThreadErrorToString(err));
        return;
    }

    snprintf(last_result, sizeof(last_result), "seq %u: waiting for response", (unsigned int) n);
    LOG_INF("Heartbeat %u sent to [%s]: %s", (unsigned int) n, target_str, payload);
}

static void periodic_handler(struct k_work* work) {
    ARG_UNUSED(work);

    openthread_mutex_lock();
    send_heartbeat();
    openthread_mutex_unlock();

    if (atomic_get(&running)) k_work_schedule(&periodic_work, K_SECONDS(atomic_get(&period_s)));
}

static void send_now_handler(struct k_work* work) {
    ARG_UNUSED(work);

    openthread_mutex_lock();
    send_heartbeat();
    openthread_mutex_unlock();
}

void heartbeat_init(void) {
    if (strlen(CONFIG_SED_HEARTBEAT_TARGET) == 0) return;

    if (heartbeat_set_target(CONFIG_SED_HEARTBEAT_TARGET) != 0) {
        LOG_ERR("CONFIG_SED_HEARTBEAT_TARGET is not an IPv6 address: %s", CONFIG_SED_HEARTBEAT_TARGET);
    }
}

void heartbeat_start(void) {
    otError err;

    openthread_mutex_lock();
    err = otCoapStart(openthread_get_default_instance(), OT_DEFAULT_COAP_PORT);
    openthread_mutex_unlock();

    if (err != OT_ERROR_NONE) {
        LOG_ERR("CoAP start failed: %s", otThreadErrorToString(err));
        return;
    }

    atomic_set(&running, 1);
    k_work_reschedule(&periodic_work, K_NO_WAIT);
    LOG_INF("Heartbeat started, every %u s", (unsigned int) atomic_get(&period_s));
}

void heartbeat_stop(void) {
    if (!atomic_cas(&running, 1, 0)) return;

    k_work_cancel_delayable(&periodic_work);
    LOG_INF("Heartbeat stopped");
}

void heartbeat_send_now(void) {
    k_work_submit(&send_now_work);
}

int heartbeat_set_target(const char* addr) {
    otIp6Address parsed;

    if (otIp6AddressFromString(addr, &parsed) != OT_ERROR_NONE) return -EINVAL;

    openthread_mutex_lock();
    target_addr = parsed;
    otIp6AddressToString(&target_addr, target_str, sizeof(target_str));
    target_valid = true;
    openthread_mutex_unlock();

    return 0;
}

void heartbeat_set_period(uint32_t seconds) {
    atomic_set(&period_s, seconds);

    if (atomic_get(&running)) k_work_reschedule(&periodic_work, K_SECONDS(seconds));
}

void heartbeat_get_status(struct heartbeat_status* status) {
    status->running = atomic_get(&running);
    status->period_s = atomic_get(&period_s);

    openthread_mutex_lock();
    status->seq = seq;
    strcpy(status->target, target_valid ? target_str : "");
    strcpy(status->last_result, last_result);
    openthread_mutex_unlock();
}
