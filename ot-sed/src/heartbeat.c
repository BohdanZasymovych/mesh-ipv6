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

#include "led.h"

LOG_MODULE_REGISTER(heartbeat, CONFIG_OT_SED_LOG_LEVEL);

#define HB_URI_PATH    "hb"
#define HB_PAYLOAD_MAX 80
#define BLINK_OK       1
#define BLINK_ERROR    3

static void periodic_handler(struct k_work* work);
static void send_now_handler(struct k_work* work);

static K_WORK_DELAYABLE_DEFINE(periodic_work, periodic_handler);
static K_WORK_DEFINE(send_now_work, send_now_handler);

static atomic_t running;
static atomic_t period_s = ATOMIC_INIT(CONFIG_SED_HEARTBEAT_PERIOD_SEC);
static atomic_t confirmable = ATOMIC_INIT(IS_ENABLED(CONFIG_SED_HEARTBEAT_CON));
static atomic_t boot;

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

    int ret = snprintf(buf, len, "{\"id\":\"%02x%02x\",\"boot\":%u,\"seq\":%u,\"up\":%u}", eui64.m8[6], eui64.m8[7],
                       (unsigned int) atomic_get(&boot), (unsigned int) n,
                       (unsigned int) (k_uptime_get() / MSEC_PER_SEC));

    return (ret < 0 || (size_t) ret >= len) ? -ENOMEM : ret;
}

static void response_handler(void* context, otMessage* message, const otMessageInfo* info, otError result) {
    unsigned int n = (unsigned int) (uintptr_t) context;

    ARG_UNUSED(info);

    if (result == OT_ERROR_NONE) {
        unsigned int code = otCoapMessageGetCode(message);

        snprintf(last_result, sizeof(last_result), "seq %u: response %u.%02u", n, code >> 5, code & 0x1f);
        LOG_INF("Heartbeat %u: response %u.%02u", n, code >> 5, code & 0x1f);
        led_blink((code >> 5) == 2 ? BLINK_OK : BLINK_ERROR);
    } else {
        snprintf(last_result, sizeof(last_result), "seq %u: %s", n, otThreadErrorToString(result));
        LOG_WRN("Heartbeat %u: no response (%s)", n, otThreadErrorToString(result));
        led_blink(BLINK_ERROR);
    }
}

static otError coap_post(otInstance* instance, const char* payload, size_t len, uint32_t n, bool con) {
    otMessageInfo info;
    otMessage* message;
    otError err;

    message = otCoapNewMessage(instance, NULL);
    if (message == NULL) return OT_ERROR_NO_BUFS;

    otCoapMessageInit(message, con ? OT_COAP_TYPE_CONFIRMABLE : OT_COAP_TYPE_NON_CONFIRMABLE, OT_COAP_CODE_POST);
    otCoapMessageGenerateToken(message, OT_COAP_DEFAULT_TOKEN_LENGTH);

    err = otCoapMessageAppendUriPathOptions(message, HB_URI_PATH);
    if (err == OT_ERROR_NONE) err = otCoapMessageAppendContentFormatOption(message, OT_COAP_OPTION_CONTENT_FORMAT_JSON);
    if (err == OT_ERROR_NONE) err = otCoapMessageSetPayloadMarker(message);
    if (err == OT_ERROR_NONE) err = otMessageAppend(message, payload, len);
    if (err == OT_ERROR_NONE) {
        memset(&info, 0, sizeof(info));
        info.mPeerAddr = target_addr;
        info.mPeerPort = OT_DEFAULT_COAP_PORT;
        // NON gets no reply from the CLI resource: a handler would only report a false timeout
        err = otCoapSendRequest(instance, message, &info, con ? response_handler : NULL, (void*) (uintptr_t) n);
    }

    // On success the stack owns the message
    if (err != OT_ERROR_NONE) otMessageFree(message);

    return err;
}

static void send_heartbeat(void) {
    otInstance* instance = openthread_get_default_instance();
    char payload[HB_PAYLOAD_MAX];
    uint32_t n = ++seq;
    bool con = atomic_get(&confirmable);
    otError err;
    int len;

    if (!target_valid) {
        snprintf(last_result, sizeof(last_result), "seq %u: no target", (unsigned int) n);
        LOG_WRN("Heartbeat %u skipped: no target. Set one with: sed target <router ML-EID>", (unsigned int) n);
        led_blink(BLINK_ERROR);
        return;
    }

    if (otThreadGetDeviceRole(instance) < OT_DEVICE_ROLE_CHILD) {
        snprintf(last_result, sizeof(last_result), "seq %u: not attached", (unsigned int) n);
        LOG_WRN("Heartbeat %u skipped: not attached to a Thread network", (unsigned int) n);
        led_blink(BLINK_ERROR);
        return;
    }

    len = build_payload(instance, n, payload, sizeof(payload));
    if (len < 0) {
        snprintf(last_result, sizeof(last_result), "seq %u: payload too long", (unsigned int) n);
        LOG_ERR("Heartbeat %u: payload does not fit in %d bytes", (unsigned int) n, HB_PAYLOAD_MAX);
        led_blink(BLINK_ERROR);
        return;
    }

    err = coap_post(instance, payload, len, n, con);
    if (err != OT_ERROR_NONE) {
        snprintf(last_result, sizeof(last_result), "seq %u: send failed (%s)", (unsigned int) n,
                 otThreadErrorToString(err));
        LOG_WRN("Heartbeat %u: send failed (%s)", (unsigned int) n, otThreadErrorToString(err));
        led_blink(BLINK_ERROR);
        return;
    }

    if (con) {
        snprintf(last_result, sizeof(last_result), "seq %u: waiting for response", (unsigned int) n);
    } else {
        snprintf(last_result, sizeof(last_result), "seq %u: sent (NON)", (unsigned int) n);
        led_blink(BLINK_OK);
    }
    LOG_INF("Heartbeat %u sent (%s) to [%s]: %s", (unsigned int) n, con ? "CON" : "NON", target_str, payload);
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

void heartbeat_set_confirmable(bool con) {
    atomic_set(&confirmable, con);
}

void heartbeat_set_boot(uint32_t n) {
    atomic_set(&boot, n);
}

void heartbeat_get_status(struct heartbeat_status* status) {
    status->running = atomic_get(&running);
    status->confirmable = atomic_get(&confirmable);
    status->period_s = atomic_get(&period_s);
    status->boot = atomic_get(&boot);

    openthread_mutex_lock();
    status->seq = seq;
    strcpy(status->target, target_valid ? target_str : "");
    strcpy(status->last_result, last_result);
    openthread_mutex_unlock();
}
