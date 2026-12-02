#include "coap_display.h"

#include <errno.h>
#include <string.h>

#include <openthread.h>
#include <openthread/coap.h>
#include <openthread/error.h>
#include <openthread/message.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include "display.h"
#include "led.h"

LOG_MODULE_REGISTER(coap_display, CONFIG_OT_SSED_LOG_LEVEL);

#define URI_DISPLAY     "display"
#define URI_SUB         "sub"
#define SUB_PAYLOAD     "{\"uri\":\"" URI_DISPLAY "\"}"
#define SUB_RETRY_MIN_S 5
#define PAYLOAD_MAX     128
#define BLINK_UPDATE    1
#define BLINK_ERROR     3

enum sub_state { SUB_IDLE, SUB_NO_TARGET, SUB_PENDING, SUB_OK, SUB_FAILED };

static const char* const sub_state_str[] = {
        [SUB_IDLE] = "not attached", [SUB_NO_TARGET] = "no target",     [SUB_PENDING] = "pending",
        [SUB_OK] = "subscribed",     [SUB_FAILED] = "failed, retrying",
};

static void show_handler(struct k_work* work);
static void stale_handler(struct k_work* work);
static void sub_handler(struct k_work* work);

static K_WORK_DEFINE(show_work, show_handler);
static K_WORK_DELAYABLE_DEFINE(stale_work, stale_handler);
static K_WORK_DELAYABLE_DEFINE(sub_work, sub_handler);

static atomic_t running;
static atomic_t sub_state = ATOMIC_INIT(SUB_IDLE);

// Guarded by the OpenThread mutex
static bool resource_added;
static uint32_t sub_retry_s = SUB_RETRY_MIN_S;
static bool target_valid;
static otIp6Address target_addr;
static char target_str[OT_IP6_ADDRESS_STRING_SIZE];

// Guarded by track_lock
static K_MUTEX_DEFINE(track_lock);
static struct tracker tracker;
static struct update latest;
static bool has_latest;
static int64_t stale_since_ms;

static void display_request(void* context, otMessage* message, const otMessageInfo* info);

static otCoapResource display_resource = {
        .mUriPath = URI_DISPLAY,
        .mHandler = display_request,
};

// --- Display updates pushed by the router ---

static void show_handler(struct k_work* work) {
    struct update u;

    ARG_UNUSED(work);

    k_mutex_lock(&track_lock, K_FOREVER);
    u = latest;
    k_mutex_unlock(&track_lock);

    display_show(&u);
}

static void stale_handler(struct k_work* work) {
    struct update u;
    bool has;
    int64_t since;

    ARG_UNUSED(work);

    k_mutex_lock(&track_lock, K_FOREVER);
    has = has_latest;
    u = latest;
    since = has ? latest.rx_ms : stale_since_ms;
    k_mutex_unlock(&track_lock);

    display_show_stale((uint32_t) ((k_uptime_get() - since) / MSEC_PER_SEC), has ? &u : NULL);
}

static void send_response(otMessage* request, const otMessageInfo* info, otCoapCode code) {
    otInstance* instance = openthread_get_default_instance();
    otMessage* response = otCoapNewMessage(instance, NULL);

    if (response == NULL) return;

    if (otCoapMessageInitResponse(response, request, OT_COAP_TYPE_ACKNOWLEDGMENT, code) != OT_ERROR_NONE ||
        otCoapSendResponse(instance, response, info) != OT_ERROR_NONE) {
        otMessageFree(response);
    }
}

static void handle_payload(const char* from, const char* payload, size_t len) {
    enum update_event ev;
    struct update u;
    uint32_t missed;

    if (update_parse(payload, len, &u) != 0) {
        LOG_WRN("Unparsable update from [%s]: %s", from, payload);
        return;
    }
    u.rx_ms = k_uptime_get();

    k_mutex_lock(&track_lock, K_FOREVER);
    ev = update_track(&tracker, &u, &missed);
    if (ev != UPDATE_OLD) {
        latest = u;
        has_latest = true;
    }
    k_mutex_unlock(&track_lock);

    switch (ev) {
        case UPDATE_OLD:
            LOG_INF("Old or duplicate update from %s (seq %u), ignored", u.id, (unsigned int) u.seq);
            return;
        case UPDATE_GAP:
            LOG_WRN("Update from %s: seq %u, missed %u update(s)", u.id, (unsigned int) u.seq, (unsigned int) missed);
            break;
        case UPDATE_NEW_BOOT:
            LOG_INF("Sender %s restarted (boot %u), tracking reset", u.id, (unsigned int) u.boot);
            break;
        case UPDATE_FIRST:
            LOG_INF("New sender %s (boot %u, seq %u)", u.id, (unsigned int) u.boot, (unsigned int) u.seq);
            break;
        case UPDATE_IN_ORDER: break;
    }

    led_blink(BLINK_UPDATE);
    k_work_submit(&show_work);
    k_work_reschedule(&stale_work, K_SECONDS(CONFIG_SSED_STALE_SEC));
}

// Runs in the OpenThread thread, which holds the mutex
static void display_request(void* context, otMessage* message, const otMessageInfo* info) {
    char from[OT_IP6_ADDRESS_STRING_SIZE];
    char payload[PAYLOAD_MAX];
    otCoapCode code = otCoapMessageGetCode(message);
    bool con = otCoapMessageGetType(message) == OT_COAP_TYPE_CONFIRMABLE;
    uint16_t offset = otMessageGetOffset(message);
    uint16_t len = otMessageGetLength(message) - offset;

    ARG_UNUSED(context);

    otIp6AddressToString(&info->mPeerAddr, from, sizeof(from));

    if (code != OT_COAP_CODE_PUT && code != OT_COAP_CODE_POST) {
        if (con) send_response(message, info, OT_COAP_CODE_METHOD_NOT_ALLOWED);
        LOG_WRN("/%s from [%s]: only PUT and POST are accepted", URI_DISPLAY, from);
        return;
    }

    if (len >= sizeof(payload)) {
        if (con) send_response(message, info, OT_COAP_CODE_REQUEST_TOO_LARGE);
        LOG_WRN("Update from [%s] too long (%u bytes), ignored", from, (unsigned int) len);
        return;
    }

    if (con) send_response(message, info, OT_COAP_CODE_CHANGED);

    len = otMessageRead(message, offset, payload, len);
    payload[len] = '\0';
    handle_payload(from, payload, len);
}

// --- Subscription: POST /sub to the router (provisional contract) ---

// Called with the OpenThread mutex held
static void sub_failed(void) {
    atomic_set(&sub_state, SUB_FAILED);
    led_blink(BLINK_ERROR);
    LOG_INF("Retrying subscription in %u s", (unsigned int) sub_retry_s);
    k_work_reschedule(&sub_work, K_SECONDS(sub_retry_s));
    sub_retry_s = MIN(sub_retry_s * 2, CONFIG_SSED_SUB_PERIOD_SEC);
}

// Runs in the OpenThread thread, which holds the mutex
static void sub_response(void* context, otMessage* message, const otMessageInfo* info, otError result) {
    ARG_UNUSED(context);
    ARG_UNUSED(info);

    if (!atomic_get(&running)) return;

    if (result == OT_ERROR_NONE && (otCoapMessageGetCode(message) >> 5) == 2) {
        atomic_set(&sub_state, SUB_OK);
        sub_retry_s = SUB_RETRY_MIN_S;
        LOG_INF("Subscribed at [%s], renewing in %d s", target_str, CONFIG_SSED_SUB_PERIOD_SEC);
        k_work_reschedule(&sub_work, K_SECONDS(CONFIG_SSED_SUB_PERIOD_SEC));
        return;
    }

    if (result == OT_ERROR_NONE) {
        unsigned int code = otCoapMessageGetCode(message);

        LOG_WRN("Subscription refused: %u.%02u", code >> 5, code & 0x1f);
    } else {
        LOG_WRN("Subscription failed: %s", otThreadErrorToString(result));
    }
    sub_failed();
}

static otError send_sub(otInstance* instance) {
    otMessageInfo info;
    otMessage* message;
    otError err;

    message = otCoapNewMessage(instance, NULL);
    if (message == NULL) return OT_ERROR_NO_BUFS;

    otCoapMessageInit(message, OT_COAP_TYPE_CONFIRMABLE, OT_COAP_CODE_POST);
    otCoapMessageGenerateToken(message, OT_COAP_DEFAULT_TOKEN_LENGTH);

    err = otCoapMessageAppendUriPathOptions(message, URI_SUB);
    if (err == OT_ERROR_NONE) err = otCoapMessageAppendContentFormatOption(message, OT_COAP_OPTION_CONTENT_FORMAT_JSON);
    if (err == OT_ERROR_NONE) err = otCoapMessageSetPayloadMarker(message);
    if (err == OT_ERROR_NONE) err = otMessageAppend(message, SUB_PAYLOAD, sizeof(SUB_PAYLOAD) - 1);
    if (err == OT_ERROR_NONE) {
        memset(&info, 0, sizeof(info));
        info.mPeerAddr = target_addr;
        info.mPeerPort = OT_DEFAULT_COAP_PORT;
        err = otCoapSendRequest(instance, message, &info, sub_response, NULL);
    }

    // On success the stack owns the message
    if (err != OT_ERROR_NONE) otMessageFree(message);
    return err;
}

static void sub_handler(struct k_work* work) {
    otError err;

    ARG_UNUSED(work);

    if (!atomic_get(&running)) return;

    openthread_mutex_lock();
    if (!target_valid) {
        atomic_set(&sub_state, SUB_NO_TARGET);
        LOG_WRN("Cannot subscribe: no router address. Set one with: ssed target <router ML-EID>");
    } else {
        err = send_sub(openthread_get_default_instance());
        if (err != OT_ERROR_NONE) {
            LOG_WRN("Sending /%s failed: %s", URI_SUB, otThreadErrorToString(err));
            sub_failed();
        } else {
            atomic_set(&sub_state, SUB_PENDING);
            LOG_INF("POST /%s %s to [%s] (provisional contract)", URI_SUB, SUB_PAYLOAD, target_str);
        }
    }
    openthread_mutex_unlock();
}

// --- Public API ---

void coap_display_init(void) {
    k_mutex_lock(&track_lock, K_FOREVER);
    stale_since_ms = k_uptime_get();
    k_mutex_unlock(&track_lock);
    k_work_reschedule(&stale_work, K_SECONDS(CONFIG_SSED_STALE_SEC));

    if (strlen(CONFIG_SSED_TARGET) > 0 && coap_display_set_target(CONFIG_SSED_TARGET) != 0) {
        LOG_ERR("CONFIG_SSED_TARGET is not an IPv6 address: %s", CONFIG_SSED_TARGET);
    }
}

void coap_display_start(void) {
    otInstance* instance = openthread_get_default_instance();
    otError err;

    openthread_mutex_lock();
    err = otCoapStart(instance, OT_DEFAULT_COAP_PORT);
    if (err == OT_ERROR_NONE && !resource_added) {
        otCoapAddResource(instance, &display_resource);
        resource_added = true;
    }
    sub_retry_s = SUB_RETRY_MIN_S;
    openthread_mutex_unlock();

    if (err != OT_ERROR_NONE) {
        LOG_ERR("CoAP start failed: %s", otThreadErrorToString(err));
        return;
    }

    atomic_set(&running, 1);
    LOG_INF("CoAP server ready: PUT/POST /%s", URI_DISPLAY);
    k_work_reschedule(&sub_work, K_NO_WAIT);
}

void coap_display_stop(void) {
    if (!atomic_cas(&running, 1, 0)) return;

    k_work_cancel_delayable(&sub_work);
    atomic_set(&sub_state, SUB_IDLE);
}

void coap_display_subscribe_now(void) {
    if (atomic_get(&running)) k_work_reschedule(&sub_work, K_NO_WAIT);
}

int coap_display_set_target(const char* addr) {
    otIp6Address parsed;

    if (otIp6AddressFromString(addr, &parsed) != OT_ERROR_NONE) return -EINVAL;

    openthread_mutex_lock();
    target_addr = parsed;
    otIp6AddressToString(&target_addr, target_str, sizeof(target_str));
    target_valid = true;
    openthread_mutex_unlock();

    coap_display_subscribe_now();
    return 0;
}

void coap_display_get_status(struct coap_display_status* status) {
    openthread_mutex_lock();
    strcpy(status->target, target_valid ? target_str : "");
    openthread_mutex_unlock();

    status->subscription = sub_state_str[atomic_get(&sub_state)];

    k_mutex_lock(&track_lock, K_FOREVER);
    status->received = tracker.received;
    status->missed = tracker.missed;
    status->senders = 0;
    for (size_t i = 0; i < CONFIG_MESH_UPDATE_MAX_SENDERS; i++) status->senders += tracker.senders[i].used;
    status->has_last = has_latest;
    status->last = latest;
    k_mutex_unlock(&track_lock);
}
