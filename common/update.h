#ifndef UPDATE_H_
#define UPDATE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UPDATE_ID_LEN 8
#define UPDATE_V_LEN  15

struct update {
    char id[UPDATE_ID_LEN + 1];
    uint32_t boot;
    uint32_t seq;
    uint32_t up;
    bool has_up;
    bool has_v;
    bool v_quoted;             // v was a JSON string, not a number
    char v[UPDATE_V_LEN + 1];  // the value as sent: a number or a string
    int64_t rx_ms;
};

enum update_event {
    UPDATE_FIRST,     // first update from this sender
    UPDATE_IN_ORDER,  // seq is last + 1
    UPDATE_GAP,       // seq jumped, updates were missed
    UPDATE_NEW_BOOT,  // sender restarted
    UPDATE_OLD,       // duplicate or reordered (seq not newer), not stored
};

struct sender {
    bool used;
    struct update last;
    uint32_t received;
    uint32_t missed;
    uint32_t duplicates;
    uint32_t reboots;
};

struct tracker {
    struct sender senders[CONFIG_MESH_UPDATE_MAX_SENDERS];
    uint32_t received;
    uint32_t missed;
    uint32_t duplicates;
    uint32_t reboots;
};

// Parses {"id":"a1b2","boot":3,"seq":17,"up":340,"v":22}. id, boot and seq are required, up and v optional,
// unknown fields are ignored. Returns 0 or -EINVAL.
int update_parse(const char* buf, size_t len, struct update* u);

// Records u in t. *missed is set to the number of updates missed before u (UPDATE_GAP only).
enum update_event update_track(struct tracker* t, const struct update* u, uint32_t* missed);

// Index of the sender with this id in t->senders, or -1.
int update_find(const struct tracker* t, const char* id);

// Copies the string field key of a flat JSON object into out. Returns 0, -ENOENT if the field is missing,
// or -EINVAL if the JSON is malformed or the value is not a string or does not fit.
int json_get_string(const char* buf, size_t len, const char* key, char* out, size_t out_len);

const char* update_event_str(enum update_event ev);

#endif  // UPDATE_H_
