#include "storage_coap.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <openthread.h>
#include <openthread/coap.h>
#include <openthread/error.h>
#include <openthread/message.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

#include "led.h"
#include "storage.h"
#include "update.h"

LOG_MODULE_REGISTER(storage_coap, CONFIG_OT_ROUTER_LOG_LEVEL);

#define URI_HB          "hb"
#define URI_SUB         "sub"
#define URI_DEFAULT     "display"
#define HB_PAYLOAD_MAX  128
#define GET_RESPONSE    512
#define SUB_PAYLOAD_MAX 64
#define QUERY_MAX       24
#define PUSH_MAX_FAILS  3
#define PENDING_MAX     (CONFIG_ROUTER_MAX_SUBS * 4)
#define BLINK_STORED    1
#define BLINK_ERROR     3

struct subscriber {
    bool used;
    uint8_t fails;
    uint16_t gen;  // changes when the slot is reused, so late CON replies do not hit a new subscriber
    otIp6Address addr;
    uint16_t port;
    char uri[SUB_URI_LEN + 1];
    int64_t refreshed_ms;
};

struct pending_push {
    bool used;
    uint8_t slot;
    uint16_t gen;
    char id[UPDATE_ID_LEN + 1];
    uint32_t seq;
};

static atomic_t push_con = ATOMIC_INIT(IS_ENABLED(CONFIG_ROUTER_PUSH_CON));

// Guarded by the OpenThread mutex
static struct subscriber subs[CONFIG_ROUTER_MAX_SUBS];
static struct pending_push pending[PENDING_MAX];
static struct push_stats stats;
static char get_buf[GET_RESPONSE];

static void hb_request(void* context, otMessage* message, const otMessageInfo* info);
static void sub_request(void* context, otMessage* message, const otMessageInfo* info);

static otCoapResource hb_resource = {.mUriPath = URI_HB, .mHandler = hb_request};
static otCoapResource sub_resource = {.mUriPath = URI_SUB, .mHandler = sub_request};

// --- Helpers (OpenThread thread or mutex held) ---

static bool is_con(const otMessage* message) {
    return otCoapMessageGetType(message) == OT_COAP_TYPE_CONFIRMABLE;
}

// Replies to CON with an ACK and to a NON request with a NON response; payload may be NULL
static void respond(otMessage* request, const otMessageInfo* info, otCoapCode code, const char* payload) {
    otInstance* instance = openthread_get_default_instance();
    otCoapType type = is_con(request) ? OT_COAP_TYPE_ACKNOWLEDGMENT : OT_COAP_TYPE_NON_CONFIRMABLE;
    otMessage* response = otCoapNewMessage(instance, NULL);
    otError err;

    if (response == NULL) return;

    err = otCoapMessageInitResponse(response, request, type, code);
    if (err == OT_ERROR_NONE && payload != NULL) {
        err = otCoapMessageAppendContentFormatOption(response, OT_COAP_OPTION_CONTENT_FORMAT_JSON);
        if (err == OT_ERROR_NONE) err = otCoapMessageSetPayloadMarker(response);
        if (err == OT_ERROR_NONE) err = otMessageAppend(response, payload, strlen(payload));
    }
    if (err == OT_ERROR_NONE) err = otCoapSendResponse(instance, response, info);
    if (err != OT_ERROR_NONE) otMessageFree(response);
}

// Reads the payload as a string. Returns its length, or -E2BIG if it does not fit.
static int read_payload(const otMessage* message, char* buf, size_t len) {
    uint16_t offset = otMessageGetOffset(message);
    uint16_t n = otMessageGetLength(message) - offset;

    if (n >= len) return -E2BIG;
    n = otMessageRead(message, offset, buf, n);
    buf[n] = '\0';
    return n;
}

// The value of the Uri-Query option "key=value", e.g. ?id=a1b2. Returns 0 or -ENOENT.
static int query_value(const otMessage* message, const char* key, char* out, size_t out_len) {
    otCoapOptionIterator it;
    const otCoapOption* opt;
    char q[QUERY_MAX];
    size_t key_len = strlen(key);

    if (otCoapOptionIteratorInit(&it, message) != OT_ERROR_NONE) return -ENOENT;

    for (opt = otCoapOptionIteratorGetFirstOptionMatching(&it, OT_COAP_OPTION_URI_QUERY); opt != NULL;
         opt = otCoapOptionIteratorGetNextOptionMatching(&it, OT_COAP_OPTION_URI_QUERY)) {
        if (opt->mLength >= sizeof(q) || otCoapOptionIteratorGetOptionValue(&it, q) != OT_ERROR_NONE) continue;
        q[opt->mLength] = '\0';
        if (strncmp(q, key, key_len) == 0 && q[key_len] == '=' && strlen(q + key_len + 1) < out_len) {
            strcpy(out, q + key_len + 1);
            return 0;
        }
    }
    return -ENOENT;
}

static void addr_str(const otIp6Address* addr, char* buf) {
    otIp6AddressToString(addr, buf, OT_IP6_ADDRESS_STRING_SIZE);
}

// --- Subscribers ---

static void remove_sub(struct subscriber* s) {
    s->used = false;
    s->gen++;
}

static void purge_expired(void) {
    int64_t now = k_uptime_get();
    char a[OT_IP6_ADDRESS_STRING_SIZE];

    for (size_t i = 0; i < CONFIG_ROUTER_MAX_SUBS; i++) {
        if (subs[i].used && now - subs[i].refreshed_ms > (int64_t) CONFIG_ROUTER_SUB_TTL_SEC * MSEC_PER_SEC) {
            addr_str(&subs[i].addr, a);
            LOG_INF("SUB expired addr=%s port=%u uri=%s", a, subs[i].port, subs[i].uri);
            remove_sub(&subs[i]);
        }
    }
}

static struct subscriber* find_sub(const otIp6Address* addr, uint16_t port) {
    for (size_t i = 0; i < CONFIG_ROUTER_MAX_SUBS; i++) {
        if (subs[i].used && subs[i].port == port && otIp6IsAddressEqual(&subs[i].addr, addr)) return &subs[i];
    }
    return NULL;
}

static bool valid_uri(const char* uri) {
    if (uri[0] == '\0') return false;
    for (; *uri != '\0'; uri++) {
        char c = *uri;

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
              c == '/')) {
            return false;
        }
    }
    return true;
}

static void sub_post(otMessage* message, const otMessageInfo* info, const char* from) {
    char payload[SUB_PAYLOAD_MAX];
    char uri[SUB_URI_LEN + 1] = URI_DEFAULT;
    struct subscriber* s;
    int len, ret;

    len = read_payload(message, payload, sizeof(payload));
    if (len < 0) {
        if (is_con(message)) respond(message, info, OT_COAP_CODE_REQUEST_TOO_LARGE, NULL);
        LOG_WRN("SUB bad addr=%s reason=too_long", from);
        return;
    }
    if (len > 0) {
        ret = json_get_string(payload, len, "uri", uri, sizeof(uri));
        if (ret == -ENOENT) strcpy(uri, URI_DEFAULT);
        if ((ret != 0 && ret != -ENOENT) || !valid_uri(uri)) {
            if (is_con(message)) respond(message, info, OT_COAP_CODE_BAD_REQUEST, NULL);
            LOG_WRN("SUB bad addr=%s payload=%s", from, payload);
            return;
        }
    }

    purge_expired();
    s = find_sub(&info->mPeerAddr, info->mPeerPort);
    if (s != NULL) {
        strcpy(s->uri, uri);
        s->refreshed_ms = k_uptime_get();
        s->fails = 0;
        respond(message, info, OT_COAP_CODE_CHANGED, NULL);
        LOG_INF("SUB refresh addr=%s port=%u uri=%s", from, info->mPeerPort, uri);
        return;
    }

    for (size_t i = 0; i < CONFIG_ROUTER_MAX_SUBS; i++) {
        if (subs[i].used) continue;
        s = &subs[i];
        s->used = true;
        s->fails = 0;
        s->addr = info->mPeerAddr;
        s->port = info->mPeerPort;
        strcpy(s->uri, uri);
        s->refreshed_ms = k_uptime_get();
        respond(message, info, OT_COAP_CODE_CREATED, NULL);
        LOG_INF("SUB add addr=%s port=%u uri=%s", from, info->mPeerPort, uri);
        return;
    }

    respond(message, info, OT_COAP_CODE_SERVICE_UNAVAILABLE, NULL);
    LOG_WRN("SUB full addr=%s port=%u uri=%s", from, info->mPeerPort, uri);
}

// Runs in the OpenThread thread, which holds the mutex
static void sub_request(void* context, otMessage* message, const otMessageInfo* info) {
    otCoapCode code = otCoapMessageGetCode(message);
    char from[OT_IP6_ADDRESS_STRING_SIZE];
    struct subscriber* s;

    ARG_UNUSED(context);
    addr_str(&info->mPeerAddr, from);

    if (code == OT_COAP_CODE_POST) {
        sub_post(message, info, from);
    } else if (code == OT_COAP_CODE_DELETE) {
        s = find_sub(&info->mPeerAddr, info->mPeerPort);
        if (s == NULL) {
            respond(message, info, OT_COAP_CODE_NOT_FOUND, NULL);
            return;
        }
        LOG_INF("SUB del addr=%s port=%u uri=%s", from, s->port, s->uri);
        remove_sub(s);
        respond(message, info, OT_COAP_CODE_DELETED, NULL);
    } else {
        respond(message, info, OT_COAP_CODE_METHOD_NOT_ALLOWED, NULL);
    }
}

// --- Push to subscribers ---

static const char* type_str(bool con) {
    return con ? "CON" : "NON";
}

// Runs in the OpenThread thread, which holds the mutex
static void push_response(void* context, otMessage* message, const otMessageInfo* info, otError result) {
    struct pending_push* p = context;
    struct subscriber* s = &subs[p->slot];
    char a[OT_IP6_ADDRESS_STRING_SIZE];
    bool live = s->used && s->gen == p->gen;

    ARG_UNUSED(info);

    p->used = false;
    if (live) {
        addr_str(&s->addr, a);
    } else {
        strcpy(a, "-");
    }

    if (result == OT_ERROR_NONE) {
        unsigned int code = otCoapMessageGetCode(message);

        stats.acked++;
        if (live) s->fails = 0;
        LOG_INF("PUSH to=%s id=%s seq=%u type=CON result=ack code=%u.%02u", a, p->id, (unsigned int) p->seq, code >> 5,
                code & 0x1f);
        return;
    }

    stats.failed++;
    led_blink(BLINK_ERROR);
    LOG_WRN("PUSH to=%s id=%s seq=%u type=CON result=%s", a, p->id, (unsigned int) p->seq,
            otThreadErrorToString(result));
    if (live && ++s->fails >= PUSH_MAX_FAILS) {
        LOG_WRN("SUB drop addr=%s port=%u uri=%s reason=%u_failures", a, s->port, s->uri, PUSH_MAX_FAILS);
        remove_sub(s);
    }
}

static struct pending_push* pending_alloc(void) {
    for (size_t i = 0; i < PENDING_MAX; i++) {
        if (!pending[i].used) return &pending[i];
    }
    return NULL;
}

static otError push_one(size_t slot, const struct update* u, const char* payload, size_t len, bool con) {
    otInstance* instance = openthread_get_default_instance();
    struct subscriber* s = &subs[slot];
    struct pending_push* p = NULL;
    otMessageInfo info;
    otMessage* message;
    otError err;

    if (con) {
        p = pending_alloc();
        if (p == NULL) return OT_ERROR_NO_BUFS;
    }

    message = otCoapNewMessage(instance, NULL);
    if (message == NULL) return OT_ERROR_NO_BUFS;

    otCoapMessageInit(message, con ? OT_COAP_TYPE_CONFIRMABLE : OT_COAP_TYPE_NON_CONFIRMABLE, OT_COAP_CODE_PUT);
    otCoapMessageGenerateToken(message, OT_COAP_DEFAULT_TOKEN_LENGTH);

    err = otCoapMessageAppendUriPathOptions(message, s->uri);
    if (err == OT_ERROR_NONE) err = otCoapMessageAppendContentFormatOption(message, OT_COAP_OPTION_CONTENT_FORMAT_JSON);
    if (err == OT_ERROR_NONE) err = otCoapMessageSetPayloadMarker(message);
    if (err == OT_ERROR_NONE) err = otMessageAppend(message, payload, len);
    if (err == OT_ERROR_NONE) {
        memset(&info, 0, sizeof(info));
        info.mPeerAddr = s->addr;
        info.mPeerPort = s->port;
        if (con) {
            p->used = true;
            p->slot = slot;
            p->gen = s->gen;
            strcpy(p->id, u->id);
            p->seq = u->seq;
        }
        err = otCoapSendRequest(instance, message, &info, con ? push_response : NULL, p);
        if (err != OT_ERROR_NONE && p != NULL) p->used = false;
    }

    // On success the stack owns the message
    if (err != OT_ERROR_NONE) otMessageFree(message);
    return err;
}

static void push_all(const struct update* u) {
    char payload[HB_PAYLOAD_MAX];
    char a[OT_IP6_ADDRESS_STRING_SIZE];
    bool con = atomic_get(&push_con);
    otError err;
    int len;

    len = update_to_json(u, payload, sizeof(payload));
    if (len < 0) {
        LOG_ERR("PUSH id=%s seq=%u result=payload_too_long", u->id, (unsigned int) u->seq);
        return;
    }

    LOG_DBG("push payload=%s", payload);

    purge_expired();
    for (size_t i = 0; i < CONFIG_ROUTER_MAX_SUBS; i++) {
        if (!subs[i].used) continue;

        addr_str(&subs[i].addr, a);
        err = push_one(i, u, payload, len, con);
        if (err != OT_ERROR_NONE) {
            stats.failed++;
            led_blink(BLINK_ERROR);
            LOG_WRN("PUSH to=%s id=%s seq=%u type=%s result=failed err=%s", a, u->id, (unsigned int) u->seq,
                    type_str(con), otThreadErrorToString(err));
            continue;
        }
        stats.sent++;
        LOG_INF("PUSH to=%s id=%s seq=%u type=%s result=sent", a, u->id, (unsigned int) u->seq, type_str(con));
    }
}

// --- /hb ---

static void hb_get(otMessage* message, const otMessageInfo* info) {
    char id[UPDATE_ID_LEN + 1];
    int len;

    if (query_value(message, "id", id, sizeof(id)) == 0) {
        len = storage_json_history(id, get_buf, sizeof(get_buf));
        if (len == -ENOENT) {
            respond(message, info, OT_COAP_CODE_NOT_FOUND, NULL);
            return;
        }
    } else {
        len = storage_json_all(get_buf, sizeof(get_buf));
    }

    if (len < 0) {
        respond(message, info, OT_COAP_CODE_INTERNAL_ERROR, NULL);
        return;
    }
    respond(message, info, OT_COAP_CODE_CONTENT, get_buf);
}

static void hb_store(otMessage* message, const otMessageInfo* info, const char* from) {
    char payload[HB_PAYLOAD_MAX];
    enum update_event ev;
    struct update u;
    uint32_t missed;
    int len;

    len = read_payload(message, payload, sizeof(payload));
    if (len < 0) {
        if (is_con(message)) respond(message, info, OT_COAP_CODE_REQUEST_TOO_LARGE, NULL);
        LOG_WRN("HB_BAD from=%s reason=too_long", from);
        return;
    }

    LOG_DBG("hb from=%s payload=%s", from, payload);

    if (update_parse(payload, len, &u) != 0) {
        if (is_con(message)) respond(message, info, OT_COAP_CODE_BAD_REQUEST, NULL);
        LOG_WRN("HB_BAD from=%s payload=%s", from, payload);
        return;
    }

    // ACK first: the reply does not depend on what happens to the data
    if (is_con(message)) respond(message, info, OT_COAP_CODE_CHANGED, NULL);

    u.rx_ms = k_uptime_get();
    ev = storage_add(&u, &missed);

    if (u.has_up) {
        LOG_INF("HB id=%s boot=%u seq=%u up=%u missed=%u ev=%s type=%s rx_ms=%lld from=%s", u.id, (unsigned int) u.boot,
                (unsigned int) u.seq, (unsigned int) u.up, (unsigned int) missed, update_event_str(ev),
                type_str(is_con(message)), u.rx_ms, from);
    } else {
        LOG_INF("HB id=%s boot=%u seq=%u up=- missed=%u ev=%s type=%s rx_ms=%lld from=%s", u.id, (unsigned int) u.boot,
                (unsigned int) u.seq, (unsigned int) missed, update_event_str(ev), type_str(is_con(message)), u.rx_ms,
                from);
    }

    if (ev == UPDATE_OLD) return;

    led_blink(BLINK_STORED);
    push_all(&u);
}

// Runs in the OpenThread thread, which holds the mutex
static void hb_request(void* context, otMessage* message, const otMessageInfo* info) {
    otCoapCode code = otCoapMessageGetCode(message);
    char from[OT_IP6_ADDRESS_STRING_SIZE];

    ARG_UNUSED(context);
    addr_str(&info->mPeerAddr, from);

    if (code == OT_COAP_CODE_POST || code == OT_COAP_CODE_PUT) {
        hb_store(message, info, from);
    } else if (code == OT_COAP_CODE_GET) {
        hb_get(message, info);
    } else {
        respond(message, info, OT_COAP_CODE_METHOD_NOT_ALLOWED, NULL);
    }
}

// --- Public API ---

void storage_coap_start(void) {
    otInstance* instance = openthread_get_default_instance();
    otError err;

    openthread_mutex_lock();
    err = otCoapStart(instance, OT_DEFAULT_COAP_PORT);
    if (err == OT_ERROR_NONE) {
        otCoapAddResource(instance, &hb_resource);
        otCoapAddResource(instance, &sub_resource);
    }
    openthread_mutex_unlock();

    if (err != OT_ERROR_NONE) {
        LOG_ERR("CoAP start failed: %s", otThreadErrorToString(err));
        return;
    }
    LOG_INF("CoAP storage service ready: /%s (POST, PUT, GET), /%s (POST, DELETE), push %s", URI_HB, URI_SUB,
            type_str(atomic_get(&push_con)));
}

void storage_coap_set_push_con(bool con) {
    atomic_set(&push_con, con);
}

bool storage_coap_push_con(void) {
    return atomic_get(&push_con);
}

uint32_t storage_coap_subscriber_count(void) {
    uint32_t n = 0;

    openthread_mutex_lock();
    purge_expired();
    for (size_t i = 0; i < CONFIG_ROUTER_MAX_SUBS; i++) n += subs[i].used;
    openthread_mutex_unlock();
    return n;
}

bool storage_coap_get_subscriber(uint32_t n, struct subscriber_info* out) {
    int64_t now = k_uptime_get();
    bool found = false;

    openthread_mutex_lock();
    purge_expired();
    for (size_t i = 0; i < CONFIG_ROUTER_MAX_SUBS && !found; i++) {
        if (!subs[i].used || n-- > 0) continue;
        addr_str(&subs[i].addr, out->addr);
        out->port = subs[i].port;
        strcpy(out->uri, subs[i].uri);
        out->age_s = (uint32_t) ((now - subs[i].refreshed_ms) / MSEC_PER_SEC);
        out->fails = subs[i].fails;
        found = true;
    }
    openthread_mutex_unlock();
    return found;
}

void storage_coap_get_push_stats(struct push_stats* out) {
    openthread_mutex_lock();
    *out = stats;
    openthread_mutex_unlock();
}

void storage_coap_clear_stats(void) {
    openthread_mutex_lock();
    memset(&stats, 0, sizeof(stats));
    openthread_mutex_unlock();
}
