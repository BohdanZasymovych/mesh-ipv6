#ifndef STORAGE_H_
#define STORAGE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "update.h"

struct storage_totals {
    uint32_t received;
    uint32_t missed;
    uint32_t duplicates;
    uint32_t reboots;
    uint32_t senders;
};

// All functions are thread safe (own lock), and none calls OpenThread.

void storage_clear(void);

// Tracks u and, unless it is a duplicate (UPDATE_OLD), stores it in its sender's history.
enum update_event storage_add(const struct update* u, uint32_t* missed);

void storage_get_totals(struct storage_totals* totals);

// Copies sender slot i (0 .. CONFIG_MESH_UPDATE_MAX_SENDERS-1). Returns false if the slot is unused.
bool storage_get_sender(size_t i, struct sender* out);

// Copies the n-th newest stored update of sender id (n = 0 is the newest). Returns 0 or -ENOENT.
int storage_get_history(const char* id, size_t n, struct update* out);

// JSON for GET /hb. Both stop adding entries before the buffer is full and set "truncated":true.
// Return the length, or -ENOENT (history of an unknown id).
int storage_json_all(char* buf, size_t len);
int storage_json_history(const char* id, char* buf, size_t len);

// The update in the contract format {"id","boot","seq","up","v"}. Returns the length or -ENOMEM.
int update_to_json(const struct update* u, char* buf, size_t len);

#endif  // STORAGE_H_
