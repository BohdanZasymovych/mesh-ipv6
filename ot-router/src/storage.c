#include "storage.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/kernel.h>

// Room kept free for the closing `],"truncated":true}`
#define JSON_TAIL_RESERVE 24

struct ring {
    struct update items[CONFIG_ROUTER_HISTORY_LEN];
    uint16_t head;  // next write position
    uint16_t count;
};

static K_MUTEX_DEFINE(lock);
static struct tracker tracker;
static struct ring rings[CONFIG_MESH_UPDATE_MAX_SENDERS];

void storage_clear(void) {
    k_mutex_lock(&lock, K_FOREVER);
    memset(&tracker, 0, sizeof(tracker));
    memset(rings, 0, sizeof(rings));
    k_mutex_unlock(&lock);
}

enum update_event storage_add(const struct update* u, uint32_t* missed) {
    enum update_event ev;
    struct ring* r;
    int i;

    k_mutex_lock(&lock, K_FOREVER);
    ev = update_track(&tracker, u, missed);
    i = update_find(&tracker, u->id);
    if (ev != UPDATE_OLD && i >= 0) {
        r = &rings[i];
        // A new sender may reuse the slot of a forgotten one
        if (ev == UPDATE_FIRST) memset(r, 0, sizeof(*r));
        r->items[r->head] = *u;
        r->head = (r->head + 1) % CONFIG_ROUTER_HISTORY_LEN;
        if (r->count < CONFIG_ROUTER_HISTORY_LEN) r->count++;
    }
    k_mutex_unlock(&lock);
    return ev;
}

void storage_get_totals(struct storage_totals* totals) {
    k_mutex_lock(&lock, K_FOREVER);
    totals->received = tracker.received;
    totals->missed = tracker.missed;
    totals->duplicates = tracker.duplicates;
    totals->reboots = tracker.reboots;
    totals->senders = 0;
    for (size_t i = 0; i < CONFIG_MESH_UPDATE_MAX_SENDERS; i++) totals->senders += tracker.senders[i].used;
    k_mutex_unlock(&lock);
}

bool storage_get_sender(size_t i, struct sender* out) {
    bool used;

    if (i >= CONFIG_MESH_UPDATE_MAX_SENDERS) return false;
    k_mutex_lock(&lock, K_FOREVER);
    used = tracker.senders[i].used;
    *out = tracker.senders[i];
    k_mutex_unlock(&lock);
    return used;
}

// Called with the lock held
static const struct update* ring_get(const struct ring* r, size_t n) {
    if (n >= r->count) return NULL;
    return &r->items[(r->head + CONFIG_ROUTER_HISTORY_LEN - 1 - n) % CONFIG_ROUTER_HISTORY_LEN];
}

int storage_get_history(const char* id, size_t n, struct update* out) {
    const struct update* u = NULL;
    int i;

    k_mutex_lock(&lock, K_FOREVER);
    i = update_find(&tracker, id);
    if (i >= 0) u = ring_get(&rings[i], n);
    if (u != NULL) *out = *u;
    k_mutex_unlock(&lock);
    return u != NULL ? 0 : -ENOENT;
}

// --- JSON writer: appends while there is room, remembers if something did not fit ---

struct jw {
    char* buf;
    size_t len;
    size_t pos;
    bool overflow;
};

static void jw_fmt(struct jw* w, const char* fmt, ...) {
    va_list ap;
    int n;

    if (w->overflow) return;
    va_start(ap, fmt);
    n = vsnprintf(w->buf + w->pos, w->len - w->pos, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t) n >= w->len - w->pos) {
        w->overflow = true;
    } else {
        w->pos += n;
    }
}

// A JSON string with " and \ escaped and control characters dropped
static void jw_str(struct jw* w, const char* s) {
    jw_fmt(w, "\"");
    for (; *s != '\0'; s++) {
        if (*s == '"' || *s == '\\') {
            jw_fmt(w, "\\%c", *s);
        } else if ((unsigned char) *s >= 0x20) {
            jw_fmt(w, "%c", *s);
        }
    }
    jw_fmt(w, "\"");
}

static void jw_update_fields(struct jw* w, const struct update* u) {
    jw_fmt(w, "\"boot\":%u,\"seq\":%u", (unsigned int) u->boot, (unsigned int) u->seq);
    if (u->has_up) jw_fmt(w, ",\"up\":%u", (unsigned int) u->up);
    if (u->has_v) {
        jw_fmt(w, ",\"v\":");
        if (u->v_quoted) {
            jw_str(w, u->v);
        } else {
            jw_fmt(w, "%s", u->v);
        }
    }
}

static unsigned int age_s(const struct update* u, int64_t now) {
    return (unsigned int) ((now - u->rx_ms) / MSEC_PER_SEC);
}

static void jw_counters(struct jw* w, const struct sender* s) {
    jw_fmt(w, "\"rx\":%u,\"missed\":%u,\"dup\":%u,\"reboots\":%u", (unsigned int) s->received, (unsigned int) s->missed,
           (unsigned int) s->duplicates, (unsigned int) s->reboots);
}

// Starts an entry; returns false (and rolls back) if it did not fit with room for the tail
static bool jw_entry_fits(struct jw* w, size_t start) {
    if (w->overflow || w->len - w->pos < JSON_TAIL_RESERVE) {
        w->pos = start;
        w->buf[start] = '\0';
        w->overflow = false;
        return false;
    }
    return true;
}

int update_to_json(const struct update* u, char* buf, size_t len) {
    struct jw w = {.buf = buf, .len = len};

    jw_fmt(&w, "{\"id\":");
    jw_str(&w, u->id);
    jw_fmt(&w, ",");
    jw_update_fields(&w, u);
    jw_fmt(&w, "}");
    return w.overflow ? -ENOMEM : (int) w.pos;
}

int storage_json_all(char* buf, size_t len) {
    struct jw w = {.buf = buf, .len = len};
    int64_t now = k_uptime_get();
    bool truncated = false;
    bool first = true;

    jw_fmt(&w, "{\"senders\":[");

    k_mutex_lock(&lock, K_FOREVER);
    for (size_t i = 0; i < CONFIG_MESH_UPDATE_MAX_SENDERS && !truncated; i++) {
        const struct sender* s = &tracker.senders[i];
        size_t start = w.pos;

        if (!s->used) continue;
        jw_fmt(&w, "%s{\"id\":", first ? "" : ",");
        jw_str(&w, s->last.id);
        jw_fmt(&w, ",");
        jw_update_fields(&w, &s->last);
        jw_fmt(&w, ",\"age_s\":%u,", age_s(&s->last, now));
        jw_counters(&w, s);
        jw_fmt(&w, "}");
        if (!jw_entry_fits(&w, start)) {
            truncated = true;
        } else {
            first = false;
        }
    }
    k_mutex_unlock(&lock);

    jw_fmt(&w, "],\"truncated\":%s}", truncated ? "true" : "false");
    return w.overflow ? -ENOMEM : (int) w.pos;
}

int storage_json_history(const char* id, char* buf, size_t len) {
    struct jw w = {.buf = buf, .len = len};
    int64_t now = k_uptime_get();
    bool truncated = false;
    const struct ring* r;
    int i;

    k_mutex_lock(&lock, K_FOREVER);
    i = update_find(&tracker, id);
    if (i < 0) {
        k_mutex_unlock(&lock);
        return -ENOENT;
    }
    r = &rings[i];

    jw_fmt(&w, "{\"id\":");
    jw_str(&w, id);
    jw_fmt(&w, ",");
    jw_counters(&w, &tracker.senders[i]);
    jw_fmt(&w, ",\"history\":[");

    for (size_t n = 0; n < r->count && !truncated; n++) {
        const struct update* u = ring_get(r, n);
        size_t start = w.pos;

        jw_fmt(&w, "%s{", n == 0 ? "" : ",");
        jw_update_fields(&w, u);
        jw_fmt(&w, ",\"age_s\":%u}", age_s(u, now));
        truncated = !jw_entry_fits(&w, start);
    }
    k_mutex_unlock(&lock);

    jw_fmt(&w, "],\"truncated\":%s}", truncated ? "true" : "false");
    return w.overflow ? -ENOMEM : (int) w.pos;
}
