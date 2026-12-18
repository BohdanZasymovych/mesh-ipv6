#include "update.h"

#include <errno.h>
#include <string.h>

#define KEY_MAX 16

static const char* skip_ws(const char* p, const char* end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

// p points at the opening quote. Copies into out (if not NULL). Returns the position after the closing quote,
// or NULL if the string is unterminated or does not fit.
static const char* parse_string(const char* p, const char* end, char* out, size_t out_len) {
    size_t n = 0;

    for (p++; p < end && *p != '"'; p++) {
        if (*p == '\\') {
            if (++p == end) return NULL;
        }
        if (out != NULL) {
            if (n + 1 >= out_len) return NULL;
            out[n++] = *p;
        }
    }
    if (p == end) return NULL;
    if (out != NULL) out[n] = '\0';
    return p + 1;
}

// A bare value: number, true, false or null. Copies into out (if not NULL). Returns the position after it, or NULL
// if it is empty or does not fit.
static const char* parse_token(const char* p, const char* end, char* out, size_t out_len) {
    size_t n = 0;

    for (; p < end && *p != ',' && *p != '}' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n'; p++) {
        if (*p == '{' || *p == '[' || *p == '"') return NULL;
        if (out != NULL) {
            if (n + 1 >= out_len) return NULL;
            out[n] = *p;
        }
        n++;
    }
    if (n == 0) return NULL;
    if (out != NULL) out[n] = '\0';
    return p;
}

static bool to_u32(const char* s, uint32_t* out) {
    uint64_t v = 0;

    if (*s == '\0') return false;
    for (; *s != '\0'; s++) {
        if (*s < '0' || *s > '9') return false;
        v = v * 10 + (uint64_t) (*s - '0');
        if (v > UINT32_MAX) return false;
    }
    *out = (uint32_t) v;
    return true;
}

int update_parse(const char* buf, size_t len, struct update* u) {
    const char* p = buf;
    const char* end = buf + len;
    bool has_id = false, has_boot = false, has_seq = false;

    memset(u, 0, sizeof(*u));

    p = skip_ws(p, end);
    if (p == end || *p++ != '{') return -EINVAL;

    for (;;) {
        char key[KEY_MAX];
        char val[UPDATE_V_LEN + 1];
        const char* next;
        bool known;
        bool quoted;

        p = skip_ws(p, end);
        if (p < end && *p == '}') break;
        if (p == end || *p != '"') return -EINVAL;

        next = parse_string(p, end, key, sizeof(key));
        if (next == NULL) {
            // Too long for any field we know: skip it
            key[0] = '\0';
            next = parse_string(p, end, NULL, 0);
        }
        if (next == NULL) return -EINVAL;
        p = next;
        known = strcmp(key, "id") == 0 || strcmp(key, "boot") == 0 || strcmp(key, "seq") == 0 ||
                strcmp(key, "up") == 0 || strcmp(key, "v") == 0;

        p = skip_ws(p, end);
        if (p == end || *p++ != ':') return -EINVAL;
        p = skip_ws(p, end);
        if (p == end) return -EINVAL;

        // Unknown fields are skipped without copying, so their length does not matter
        quoted = *p == '"';
        if (quoted) {
            p = parse_string(p, end, known ? val : NULL, sizeof(val));
        } else {
            p = parse_token(p, end, known ? val : NULL, sizeof(val));
        }
        if (p == NULL) return -EINVAL;

        if (strcmp(key, "id") == 0) {
            if (!quoted || strlen(val) == 0 || strlen(val) > UPDATE_ID_LEN) return -EINVAL;
            strcpy(u->id, val);
            has_id = true;
        } else if (strcmp(key, "boot") == 0) {
            if (quoted || !to_u32(val, &u->boot)) return -EINVAL;
            has_boot = true;
        } else if (strcmp(key, "seq") == 0) {
            if (quoted || !to_u32(val, &u->seq)) return -EINVAL;
            has_seq = true;
        } else if (strcmp(key, "up") == 0) {
            u->has_up = !quoted && to_u32(val, &u->up);
        } else if (strcmp(key, "v") == 0) {
            strcpy(u->v, val);
            u->has_v = true;
            u->v_quoted = quoted;
        }

        p = skip_ws(p, end);
        if (p < end && *p == ',') {
            p++;
            continue;
        }
        if (p < end && *p == '}') break;
        return -EINVAL;
    }

    return (has_id && has_boot && has_seq) ? 0 : -EINVAL;
}

static struct sender* find_or_add(struct tracker* t, const char* id, bool* added) {
    struct sender* oldest = &t->senders[0];

    *added = false;
    for (size_t i = 0; i < CONFIG_MESH_UPDATE_MAX_SENDERS; i++) {
        struct sender* s = &t->senders[i];

        if (s->used && strcmp(s->last.id, id) == 0) return s;
    }

    // Take a free slot, or forget the sender heard from longest ago
    for (size_t i = 0; i < CONFIG_MESH_UPDATE_MAX_SENDERS; i++) {
        struct sender* s = &t->senders[i];

        if (!s->used) {
            oldest = s;
            break;
        }
        if (s->last.rx_ms < oldest->last.rx_ms) oldest = s;
    }

    memset(oldest, 0, sizeof(*oldest));
    oldest->used = true;
    *added = true;
    return oldest;
}

enum update_event update_track(struct tracker* t, const struct update* u, uint32_t* missed) {
    enum update_event ev;
    struct sender* s;
    bool added;

    *missed = 0;
    s = find_or_add(t, u->id, &added);

    if (added) {
        ev = UPDATE_FIRST;
    } else if (u->boot != s->last.boot) {
        ev = UPDATE_NEW_BOOT;
        s->reboots++;
        t->reboots++;
    } else if (u->seq <= s->last.seq) {
        s->duplicates++;
        t->duplicates++;
        return UPDATE_OLD;
    } else if (u->seq == s->last.seq + 1) {
        ev = UPDATE_IN_ORDER;
    } else {
        ev = UPDATE_GAP;
        *missed = u->seq - s->last.seq - 1;
        s->missed += *missed;
        t->missed += *missed;
    }

    s->last = *u;
    s->received++;
    t->received++;
    return ev;
}

int update_find(const struct tracker* t, const char* id) {
    for (size_t i = 0; i < CONFIG_MESH_UPDATE_MAX_SENDERS; i++) {
        if (t->senders[i].used && strcmp(t->senders[i].last.id, id) == 0) return (int) i;
    }
    return -1;
}

int json_get_string(const char* buf, size_t len, const char* key, char* out, size_t out_len) {
    const char* p = buf;
    const char* end = buf + len;

    p = skip_ws(p, end);
    if (p == end || *p++ != '{') return -EINVAL;

    for (;;) {
        char k[KEY_MAX];
        const char* next;
        bool match;

        p = skip_ws(p, end);
        if (p < end && *p == '}') return -ENOENT;
        if (p == end || *p != '"') return -EINVAL;

        next = parse_string(p, end, k, sizeof(k));
        if (next == NULL) {
            k[0] = '\0';
            next = parse_string(p, end, NULL, 0);
        }
        if (next == NULL) return -EINVAL;
        p = skip_ws(next, end);
        if (p == end || *p++ != ':') return -EINVAL;
        p = skip_ws(p, end);
        if (p == end) return -EINVAL;

        match = strcmp(k, key) == 0;
        if (*p == '"') {
            p = parse_string(p, end, match ? out : NULL, out_len);
            if (p == NULL) return -EINVAL;
            if (match) return 0;
        } else {
            if (match) return -EINVAL;
            p = parse_token(p, end, NULL, 0);
            if (p == NULL) return -EINVAL;
        }

        p = skip_ws(p, end);
        if (p < end && *p == ',') {
            p++;
            continue;
        }
        if (p < end && *p == '}') return -ENOENT;
        return -EINVAL;
    }
}

const char* update_event_str(enum update_event ev) {
    switch (ev) {
        case UPDATE_FIRST: return "first";
        case UPDATE_IN_ORDER: return "in_order";
        case UPDATE_GAP: return "gap";
        case UPDATE_NEW_BOOT: return "new_boot";
        case UPDATE_OLD: return "old";
    }
    return "?";
}
