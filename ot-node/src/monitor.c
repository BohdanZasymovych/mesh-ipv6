#include "monitor.h"
#include <stdarg.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/ring_buffer.h>
#include <zephyr/sys/util.h>
#include <zephyr/logging/log.h>
#include <openthread.h>
#include <openthread/thread.h>
#include <openthread/instance.h>
#include <openthread/thread_ftd.h>
#include <openthread/netdiag.h>
#include <openthread/ip6.h>
#include <openthread/link.h>

// 2 hex characters per byte + terminating '\0'
#define EXT_ADDR_STR_LEN (OT_EXT_ADDRESS_SIZE * 2 + 1)

// Max child entries a Child Table TLV can carry
#define MON_MAX_DIAG_CHILDREN (OT_NETWORK_BASE_TLV_MAX_LENGTH / sizeof(otNetworkDiagChildEntry))

// Max addresses an IPv6 Address List TLV can carry
#define MON_MAX_DIAG_IP6 (OT_NETWORK_BASE_TLV_MAX_LENGTH / sizeof(otIp6Address))

/* Bits for report.have: which TLVs were present in the response */
#define MON_HAVE_EXT_ADDR BIT(0)
#define MON_HAVE_RLOC16   BIT(1)
#define MON_HAVE_ROUTE    BIT(2)
#define MON_HAVE_CHILDREN BIT(3)
#define MON_HAVE_IP6      BIT(4)
#define MON_HAVE_MODE     BIT(5)

/* RLOC16 layout: bits 15..10 = router ID, bits 8..0 = child ID (0 for the router itself) */
#define MON_ROUTER_ID_SHIFT 10
#define MON_CHILD_ID_MASK   0x01ff

typedef struct {
    uint8_t have;
    otExtAddress ext_addr;
    uint16_t rloc16;
    otNetworkDiagRoute route;
    uint8_t child_count;
    otNetworkDiagChildEntry children[MON_MAX_DIAG_CHILDREN];
    otLinkModeConfig mode; /* the node's own link mode: r = rx on when idle, d = full device, n = full netdata */
    uint8_t ip6_count;
    otIp6Address ip6[MON_MAX_DIAG_IP6]; /* the node's unicast addresses */
} mon_node_report;

/*
 * Minimal JSON line writer: appends formatted text to a fixed buffer.
 * Once something does not fit, `overflow` is set and all further appends are ignored.
 * Strings written into lines are only hex digits, role names and mode letters, so no escaping is needed.
 * Anything with free text (e.g. a vendor name) would have to be escaped first.
 */
struct json_writer {
    char* buf;
    size_t size;   /* total buffer size */
    size_t pos;    /* chars written so far */
    bool overflow; /* set once anything did not fit */
};

LOG_MODULE_REGISTER(monitor, CONFIG_OT_NODE_MONITOR_LOG_LEVEL);

/* The readable table dumps exist only for debugging; skip the work when debug logs are compiled out */
/* IS_ENABLED: without CONFIG_LOG the level options do not exist at all, which counts as off */
#define MON_DEBUG_LOGS IS_ENABLED(CONFIG_OT_NODE_MONITOR_LOG_LEVEL_DBG)


static void poll_handler(struct k_work* work);
static void on_state_changed(otChangedFlags flags, void* user_data);

/* Caller must hold the OpenThread lock (openthread_mutex_lock). */
static void log_router_table(otInstance* ot);

/* Caller must hold the OpenThread lock (openthread_mutex_lock). */
static void log_child_table(otInstance* ot);

/* Caller must hold the OpenThread lock (openthread_mutex_lock). */
static void log_neighbor_table(otInstance* ot);

/* Caller must hold the OpenThread lock (openthread_mutex_lock). */
static void send_diagnostic_sweep(otInstance* ot);

static void diagnostic_cb(otError error, otMessage* msg, const otMessageInfo* info, void* ctx);

/* Print one decoded diagnostic response. Prints only the parts present in report->have. */
static void log_node_report(const mon_node_report* report, uint32_t seq);

static void jw_init(struct json_writer* w, char* buf, size_t size);
static void jw_append(struct json_writer* w, const char* fmt, ...) __printf_like(2, 3);

static void encode_hello(struct json_writer* w);

/* Caller must hold the OpenThread lock (openthread_mutex_lock). */
static void encode_self(struct json_writer* w, otInstance* ot);
static void encode_sweep(struct json_writer* w, uint32_t seq);
static void encode_node(struct json_writer* w, const mon_node_report* report, uint32_t seq);

/* Send one finished line to the host, or drop it if it overflowed. The only place that decides where lines go. */
static void emit_line(const struct json_writer* w);


static K_WORK_DELAYABLE_DEFINE(poll_work, poll_handler);

static struct openthread_state_changed_callback state_changed_cb = {
        .otCallback = on_state_changed,
};

static uint32_t sweep_seq;    /* number of the last sweep sent, 0 = none yet */
static int64_t last_sweep_ms; /* uptime in ms when it was sent */
static bool sweep_now;        /* a host just connected: send the next sweep without waiting for the interval */

/*
 * One shared line buffer. Every encoder runs with the OpenThread lock held: poll_handler takes it,
 * diagnostic_cb runs inside OpenThread with it held. (The hello line uses its own small buffer.)
 * So two lines can never be encoded at the same time. Only use line_buf with the lock held.
 */
static char line_buf[CONFIG_OT_NODE_MONITOR_LINE_MAX];
static uint32_t dropped_lines;

/*
 * Data port: second USB serial port (CDC ACM), defined in extra_conf/monitor.overlay.
 * Lines go into tx_rb whole (or not at all); the UART callback moves bytes from there to the driver.
 * tx_lock protects tx_rb between emit_line (puts) and the UART callback (gets).
 */
#if !DT_HAS_CHOSEN(ot_monitor_uart)
#error "Monitor data port missing (extra_conf/monitor.overlay): build with scripts/build.sh ot-node monitor"
#endif

static const struct device* const data_uart = DEVICE_DT_GET(DT_CHOSEN(ot_monitor_uart));
RING_BUF_DECLARE(tx_rb, CONFIG_OT_NODE_MONITOR_TX_BUF_SIZE);
static struct k_spinlock tx_lock;
static bool host_connected; /* DTR state seen by the last emit_line */

static bool is_attached(otDeviceRole role) {
    return role == OT_DEVICE_ROLE_CHILD || role == OT_DEVICE_ROLE_ROUTER || role == OT_DEVICE_ROLE_LEADER;
}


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

            LOG_DBG("router id=%u rloc16=0x%04x next_hop=%u cost=%u lq_in=%u lq_out=%u age=%u link=%u ext=%s",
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

            LOG_DBG("child rloc16=0x%04x timeout=%u age=%u lq_in=%u avg_rssi=%d mode=%c%c%c ext=%s", childInfo.mRloc16,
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

        LOG_DBG("neighbor %s rloc16=0x%04x age=%u avg_rssi=%d last_rssi=%d lq_in=%u ext=%s",
                neighborInfo.mIsChild ? "child" : "router", neighborInfo.mRloc16, neighborInfo.mAge,
                neighborInfo.mAverageRssi, neighborInfo.mLastRssi, neighborInfo.mLinkQualityIn,
                ext_addr_to_str(&neighborInfo.mExtAddress, ext, sizeof(ext)));
    }
}

static void send_diagnostic_sweep(otInstance* ot) {
    const int64_t now = k_uptime_get();

    if (!sweep_now && sweep_seq != 0 && now - last_sweep_ms < CONFIG_OT_NODE_MONITOR_SWEEP_INTERVAL_SEC * MSEC_PER_SEC) {
        return;
    }

    otIp6Address dst;

    if (otIp6AddressFromString("ff03::2", &dst) != OT_ERROR_NONE) {
        LOG_ERR("bad sweep address");
        return;
    }

    static const uint8_t tlvs[] = {
            OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS,   OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS,
            OT_NETWORK_DIAGNOSTIC_TLV_ROUTE,         OT_NETWORK_DIAGNOSTIC_TLV_CHILD_TABLE,
            OT_NETWORK_DIAGNOSTIC_TLV_IP6_ADDR_LIST, OT_NETWORK_DIAGNOSTIC_TLV_MODE,
    };

    const uint32_t seq = sweep_seq + 1;

    otError err = otThreadSendDiagnosticGet(ot, &dst, tlvs, ARRAY_SIZE(tlvs), diagnostic_cb, (void*) (uintptr_t) seq);

    if (err == OT_ERROR_NONE) {
        last_sweep_ms = now;
        sweep_seq = seq;
        sweep_now = false;
        LOG_DBG("sweep %u sent", sweep_seq);

        struct json_writer w;
        jw_init(&w, line_buf, sizeof(line_buf));
        encode_sweep(&w, seq);
        emit_line(&w);
    } else {
        LOG_ERR("sending sweep failed: %s", otThreadErrorToString(err));
    }
}

static void log_node_report(const mon_node_report* report, uint32_t seq) {
    const bool have_rloc16 = (report->have & MON_HAVE_RLOC16) != 0;
    const bool is_child = have_rloc16 && (report->rloc16 & MON_CHILD_ID_MASK) != 0;
    const uint8_t own_router_id = report->rloc16 >> MON_ROUTER_ID_SHIFT;

    char ext[EXT_ADDR_STR_LEN] = "?";
    if (report->have & MON_HAVE_EXT_ADDR) { ext_addr_to_str(&report->ext_addr, ext, sizeof(ext)); }

    if (have_rloc16) {
        LOG_DBG("sweep %u: node rloc16=0x%04x ext=%s type=%s", seq, report->rloc16, ext, is_child ? "child" : "router");
    } else {
        LOG_DBG("sweep %u: node rloc16=? ext=%s", seq, ext);
    }

    if (report->have & MON_HAVE_MODE) {
        LOG_DBG("  mode=%c%c%c", report->mode.mRxOnWhenIdle ? 'r' : '-', report->mode.mDeviceType ? 'd' : '-',
                report->mode.mNetworkData ? 'n' : '-');
    }

    if (report->have & MON_HAVE_ROUTE) {
        const uint8_t count = MIN(report->route.mRouteCount, ARRAY_SIZE(report->route.mRouteData));

        for (uint8_t i = 0; i < count; ++i) {
            const otNetworkDiagRouteData* route = &report->route.mRouteData[i];

            if (have_rloc16 && !is_child && route->mRouterId == own_router_id) {
                LOG_DBG("  route to id=%u (self)", route->mRouterId);
                continue;
            }

            const bool link = route->mLinkQualityIn > 0 || route->mLinkQualityOut > 0;

            LOG_DBG("  route to id=%u lq_in=%u lq_out=%u cost=%u%s%s", route->mRouterId, route->mLinkQualityIn,
                    route->mLinkQualityOut, route->mRouteCost, link ? " link" : "",
                    route->mRouteCost == 0 ? " unreachable" : "");
        }
    }

    if (report->have & MON_HAVE_CHILDREN) {
        if (report->child_count == 0) { LOG_DBG("  no children"); }

        for (uint8_t i = 0; i < report->child_count; ++i) {
            const otNetworkDiagChildEntry* child = &report->children[i];

            const uint32_t timeout_s = (child->mTimeout >= 4) ? BIT(child->mTimeout - 4) : 0;
            const char mode_r = child->mMode.mRxOnWhenIdle ? 'r' : '-';
            const char mode_d = child->mMode.mDeviceType ? 'd' : '-';
            const char mode_n = child->mMode.mNetworkData ? 'n' : '-';

            if (have_rloc16) {
                LOG_DBG("  child rloc16=0x%04x lq=%u timeout=%us mode=%c%c%c", report->rloc16 | child->mChildId,
                        child->mLinkQuality, timeout_s, mode_r, mode_d, mode_n);
            } else {
                LOG_DBG("  child id=%u lq=%u timeout=%us mode=%c%c%c", child->mChildId, child->mLinkQuality, timeout_s,
                        mode_r, mode_d, mode_n);
            }
        }
    }

    if (report->have & MON_HAVE_IP6) {
        for (uint8_t i = 0; i < report->ip6_count; ++i) {
            char addr[OT_IP6_ADDRESS_STRING_SIZE];
            otIp6AddressToString(&report->ip6[i], addr, sizeof(addr));
            LOG_DBG("  ip6 %s", addr);
        }
    }
}

static void jw_init(struct json_writer* w, char* buf, size_t size) {
    w->buf = buf;
    w->size = size;
    w->pos = 0;
    w->overflow = (size == 0);

    if (size > 0) { buf[0] = '\0'; }
}

static void jw_append(struct json_writer* w, const char* fmt, ...) {
    if (w->overflow) { return; }

    va_list ap;
    va_start(ap, fmt);
    /* Returns the length the text would have, even if it did not fit */
    const int ret = vsnprintk(w->buf + w->pos, w->size - w->pos, fmt, ap);
    va_end(ap);

    /* ret == remaining space is also an overflow: the terminating '\0' must fit too */
    if (ret < 0 || (size_t) ret >= w->size - w->pos) {
        w->overflow = true;
        return;
    }

    w->pos += ret;
}

/* {"t":"hello","fw":"ot-node-monitor","poll":15,"sweep":20} */
static void encode_hello(struct json_writer* w) {
    jw_append(w, "{\"t\":\"hello\",\"fw\":\"ot-node-monitor\",\"poll\":%d,\"sweep\":%d}",
              CONFIG_OT_NODE_MONITOR_INTERVAL_SEC, CONFIG_OT_NODE_MONITOR_SWEEP_INTERVAL_SEC);
}

/*
 * {"t":"self","role":"leader","ext":"…","rloc16":"0x8c00","partition":823198216,"leader":35,
 *  "neighbors":[{"rloc16":"0x8c01","ext":"…","child":true,"avg_rssi":-79,"last_rssi":-80,"lq_in":3,"age":0}]}
 * rloc16, partition, leader and neighbors only while attached: when detached they are stale.
 */
static void encode_self(struct json_writer* w, otInstance* ot) {
    const otDeviceRole role = otThreadGetDeviceRole(ot);
    char ext[EXT_ADDR_STR_LEN];

    jw_append(w, "{\"t\":\"self\",\"role\":\"%s\",\"ext\":\"%s\"", otThreadDeviceRoleToString(role),
              ext_addr_to_str(otLinkGetExtendedAddress(ot), ext, sizeof(ext)));

    if (is_attached(role)) {
        jw_append(w, ",\"rloc16\":\"0x%04x\",\"partition\":%u,\"leader\":%u", otThreadGetRloc16(ot),
                  otThreadGetPartitionId(ot), otThreadGetLeaderRouterId(ot));

        jw_append(w, ",\"neighbors\":[");

        otNeighborInfo info;
        otNeighborInfoIterator iter = OT_NEIGHBOR_INFO_ITERATOR_INIT;
        bool first = true;

        while (otThreadGetNextNeighborInfo(ot, &iter, &info) == OT_ERROR_NONE) {
            jw_append(w,
                      "%s{\"rloc16\":\"0x%04x\",\"ext\":\"%s\",\"child\":%s,\"avg_rssi\":%d,\"last_rssi\":%d,"
                      "\"lq_in\":%u,\"age\":%u}",
                      first ? "" : ",", info.mRloc16, ext_addr_to_str(&info.mExtAddress, ext, sizeof(ext)),
                      info.mIsChild ? "true" : "false", info.mAverageRssi, info.mLastRssi, info.mLinkQualityIn,
                      info.mAge);
            first = false;
        }

        jw_append(w, "]");
    }

    jw_append(w, "}");
}

/* {"t":"sweep","seq":3} */
static void encode_sweep(struct json_writer* w, uint32_t seq) {
    jw_append(w, "{\"t\":\"sweep\",\"seq\":%u}", seq);
}

/*
 * {"t":"node","seq":3,"ext":"…","rloc16":"0x8c00","type":"router",
 *  "routes":[{"id":55,"lq_in":2,"lq_out":2,"cost":2}],
 *  "children":[{"id":1,"rloc16":"0x8c01","lq":3,"timeout":256,"mode":"rdn"}]}
 * Same rules as log_node_report: a missing TLV means the key is left out, the self route is skipped,
 * cost 0 means unreachable, LQ > 0 means a direct link.
 */
static void encode_node(struct json_writer* w, const mon_node_report* report, uint32_t seq) {
    const bool have_rloc16 = (report->have & MON_HAVE_RLOC16) != 0;
    const bool is_child = have_rloc16 && (report->rloc16 & MON_CHILD_ID_MASK) != 0;
    const uint8_t own_router_id = report->rloc16 >> MON_ROUTER_ID_SHIFT;

    jw_append(w, "{\"t\":\"node\",\"seq\":%u", seq);

    if (report->have & MON_HAVE_EXT_ADDR) {
        char ext[EXT_ADDR_STR_LEN];
        jw_append(w, ",\"ext\":\"%s\"", ext_addr_to_str(&report->ext_addr, ext, sizeof(ext)));
    }

    if (have_rloc16) {
        jw_append(w, ",\"rloc16\":\"0x%04x\",\"type\":\"%s\"", report->rloc16, is_child ? "child" : "router");
    }

    /* The node's own link mode, same letters as the child table: "rdn", "---", ... */
    if (report->have & MON_HAVE_MODE) {
        jw_append(w, ",\"mode\":\"%c%c%c\"", report->mode.mRxOnWhenIdle ? 'r' : '-',
                  report->mode.mDeviceType ? 'd' : '-', report->mode.mNetworkData ? 'n' : '-');
    }

    if (report->have & MON_HAVE_ROUTE) {
        const uint8_t count = MIN(report->route.mRouteCount, ARRAY_SIZE(report->route.mRouteData));
        bool first = true;

        jw_append(w, ",\"routes\":[");

        for (uint8_t i = 0; i < count; ++i) {
            const otNetworkDiagRouteData* route = &report->route.mRouteData[i];

            if (have_rloc16 && !is_child && route->mRouterId == own_router_id) { continue; }

            jw_append(w, "%s{\"id\":%u,\"lq_in\":%u,\"lq_out\":%u,\"cost\":%u}", first ? "" : ",", route->mRouterId,
                      route->mLinkQualityIn, route->mLinkQualityOut, route->mRouteCost);
            first = false;
        }

        jw_append(w, "]");
    }

    if (report->have & MON_HAVE_CHILDREN) {
        jw_append(w, ",\"children\":[");

        for (uint8_t i = 0; i < report->child_count; ++i) {
            const otNetworkDiagChildEntry* child = &report->children[i];
            const uint32_t timeout_s = (child->mTimeout >= 4) ? BIT(child->mTimeout - 4) : 0;

            jw_append(w, "%s{\"id\":%u", (i == 0) ? "" : ",", child->mChildId);

            /* Child RLOC16 = parent RLOC16 with the child ID in the low bits */
            if (have_rloc16) { jw_append(w, ",\"rloc16\":\"0x%04x\"", report->rloc16 | child->mChildId); }

            jw_append(w, ",\"lq\":%u,\"timeout\":%u,\"mode\":\"%c%c%c\"}", child->mLinkQuality, timeout_s,
                      child->mMode.mRxOnWhenIdle ? 'r' : '-', child->mMode.mDeviceType ? 'd' : '-',
                      child->mMode.mNetworkData ? 'n' : '-');
        }

        jw_append(w, "]");
    }

    /* "ip6":["fe80::…","fdd5:…:0:ff:fe00:8c00",…]: all unicast addresses; the host tells their types apart */
    if (report->have & MON_HAVE_IP6) {
        jw_append(w, ",\"ip6\":[");

        for (uint8_t i = 0; i < report->ip6_count; ++i) {
            char addr[OT_IP6_ADDRESS_STRING_SIZE];
            otIp6AddressToString(&report->ip6[i], addr, sizeof(addr));
            jw_append(w, "%s\"%s\"", (i == 0) ? "" : ",", addr);
        }

        jw_append(w, "]");
    }

    jw_append(w, "}");
}

/* True if a program on the host has the data port open. */
static bool data_port_host_connected(void) {
    uint32_t dtr = 0;

    if (uart_line_ctrl_get(data_uart, UART_LINE_CTRL_DTR, &dtr) != 0) { return false; }

    return dtr != 0;
}

/* Queue one whole line plus '\n'. Returns false (and queues nothing) if it does not fit completely. */
static bool data_port_queue(const char* buf, size_t len) {
    bool queued = false;
    k_spinlock_key_t key = k_spin_lock(&tx_lock);

    if (ring_buf_space_get(&tx_rb) >= len + 1) {
        ring_buf_put(&tx_rb, (const uint8_t*) buf, len);
        ring_buf_put(&tx_rb, (const uint8_t*) "\n", 1);
        queued = true;
    }

    k_spin_unlock(&tx_lock, key);

    /* Ask the driver to call data_uart_cb when it can take data. After the unlock, see data_uart_cb. */
    if (queued) { uart_irq_tx_enable(data_uart); }

    return queued;
}

/*
 * Called by the CDC ACM driver when it can take more data (in this USB stack from a work queue,
 * but written like an interrupt handler: no logging, no OpenThread calls, no waiting).
 */
static void data_uart_cb(const struct device* dev, void* user_data) {
    ARG_UNUSED(user_data);

    if (!uart_irq_update(dev)) { return; }

    while (uart_irq_tx_ready(dev)) {
        uint8_t* data;
        k_spinlock_key_t key = k_spin_lock(&tx_lock);

        /* Look at the next contiguous bytes without copying them */
        const uint32_t len = ring_buf_get_claim(&tx_rb, &data, 64);

        if (len == 0) {
            ring_buf_get_finish(&tx_rb, 0);
            /*
             * Disable while still holding the lock: emit_line puts data under the same lock and enables
             * only after it, so it can never be switched off right after new data was queued.
             */
            uart_irq_tx_disable(dev);
            k_spin_unlock(&tx_lock, key);
            return;
        }

        /* The driver may take fewer bytes than offered; remove only what it actually took */
        const int sent = uart_fifo_fill(dev, data, len);
        ring_buf_get_finish(&tx_rb, sent > 0 ? (uint32_t) sent : 0);
        k_spin_unlock(&tx_lock, key);

        if (sent <= 0) { break; }
    }
}

static void emit_line(const struct json_writer* w) {
    if (w->overflow) {
        ++dropped_lines;
        LOG_WRN("line longer than %u bytes, dropped (%u so far)", (unsigned int) w->size, dropped_lines);
        return;
    }

    /* With debug logs on, the JSON is also visible on the shell port */
    LOG_DBG("%s", w->buf);

    /* Nobody has the port open: drop the line, so no stale lines arrive in a burst on the next connect */
    if (!data_port_host_connected()) {
        if (host_connected) {
            host_connected = false;
            /* Forget what was queued for the old connection */
            k_spinlock_key_t key = k_spin_lock(&tx_lock);
            ring_buf_reset(&tx_rb);
            k_spin_unlock(&tx_lock, key);
        }
        return;
    }

    /* A program just opened the port: start its stream with a hello */
    if (!host_connected) {
        host_connected = true;
        /* Sweeps sent before this were dropped: the host needs a fresh one, not one up to a full interval later */
        sweep_now = true;

        char hello_buf[96];
        struct json_writer hello;
        jw_init(&hello, hello_buf, sizeof(hello_buf));
        encode_hello(&hello);

        if (!hello.overflow) { (void) data_port_queue(hello.buf, hello.pos); }
    }

    if (!data_port_queue(w->buf, w->pos)) {
        ++dropped_lines;
        LOG_WRN("data port buffer full, line dropped (%u so far)", dropped_lines);
    }
}

static void diagnostic_cb(otError error, otMessage* msg, const otMessageInfo* info, void* ctx) {
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Error while receiving network diagnostic response: %s", otThreadErrorToString(error));
        return;
    }

    uint32_t seq = (uint32_t) (uintptr_t) ctx;

    char peer[OT_IP6_ADDRESS_STRING_SIZE];
    otIp6AddressToString(&info->mPeerAddr, peer, sizeof(peer));
    LOG_DBG("sweep %u: response from %s", seq, peer);

    static otNetworkDiagTlv tlv;
    otNetworkDiagIterator networkDiagIter = OT_NETWORK_DIAGNOSTIC_ITERATOR_INIT;

    static mon_node_report report;
    memset(&report, 0, sizeof(report));

    while (otThreadGetNextDiagnosticTlv(msg, &networkDiagIter, &tlv) == OT_ERROR_NONE) {
        const uint8_t tlvType = tlv.mType;
        LOG_DBG("  tlv type=%u", tlvType);

        switch (tlvType) {
            case OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS:
                report.have |= MON_HAVE_EXT_ADDR;
                report.ext_addr = tlv.mData.mExtAddress;
                break;
            case OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS:
                report.have |= MON_HAVE_RLOC16;
                report.rloc16 = tlv.mData.mAddr16;
                break;
            case OT_NETWORK_DIAGNOSTIC_TLV_ROUTE:
                report.have |= MON_HAVE_ROUTE;
                report.route = tlv.mData.mRoute;
                break;
            case OT_NETWORK_DIAGNOSTIC_TLV_CHILD_TABLE: {
                report.have |= MON_HAVE_CHILDREN;
                const uint8_t n = MIN(tlv.mData.mChildTable.mCount, MON_MAX_DIAG_CHILDREN);
                report.child_count = n;
                memcpy(report.children, tlv.mData.mChildTable.mTable, n * sizeof(report.children[0]));
                break;
            }
            case OT_NETWORK_DIAGNOSTIC_TLV_MODE:
                report.have |= MON_HAVE_MODE;
                report.mode = tlv.mData.mMode;
                break;
            case OT_NETWORK_DIAGNOSTIC_TLV_IP6_ADDR_LIST: {
                report.have |= MON_HAVE_IP6;
                const uint8_t n = MIN(tlv.mData.mIp6AddrList.mCount, MON_MAX_DIAG_IP6);
                report.ip6_count = n;
                memcpy(report.ip6, tlv.mData.mIp6AddrList.mList, n * sizeof(report.ip6[0]));
                break;
            }
            default: break;
        }
    }

    log_node_report(&report, seq);

    struct json_writer w;
    jw_init(&w, line_buf, sizeof(line_buf));
    encode_node(&w, &report, seq);
    emit_line(&w);
}

static void poll_handler(struct k_work* work) {
    otInstance* ot = openthread_get_default_instance();

    openthread_mutex_lock();

    const otDeviceRole role = otThreadGetDeviceRole(ot);
    const uint16_t rloc16 = otThreadGetRloc16(ot);
    LOG_DBG("role=%s, rloc=0x%04x", otThreadDeviceRoleToString(role), rloc16);

    struct json_writer w;
    jw_init(&w, line_buf, sizeof(line_buf));
    encode_self(&w, ot);
    emit_line(&w);

    if (is_attached(role)) {
        if (MON_DEBUG_LOGS) {
            log_router_table(ot);
            log_child_table(ot);
            log_neighbor_table(ot);
        }
        send_diagnostic_sweep(ot);
    }

    openthread_mutex_unlock();


    k_work_schedule(&poll_work, K_SECONDS(CONFIG_OT_NODE_MONITOR_INTERVAL_SEC));
}

static void on_state_changed(otChangedFlags flags, void* user_data) {
    k_work_reschedule(&poll_work, K_NO_WAIT);
}

int monitor_init(void) {
    LOG_INF("Monitor started");

    if (!device_is_ready(data_uart)) {
        LOG_ERR("Monitor data port %s not ready", data_uart->name);
        return -ENODEV;
    }

    int err = uart_irq_callback_user_data_set(data_uart, data_uart_cb, NULL);

    if (err) {
        LOG_ERR("Failed to set data port callback: %d", err);
        return err;
    }

    err = openthread_state_changed_callback_register(&state_changed_cb);

    if (err) {
        LOG_ERR("Failed to register state changed callback: %d", err);
        return err;
    }

    k_work_schedule(&poll_work, K_NO_WAIT);

    return 0;
}
