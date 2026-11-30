#ifndef DISPLAY_H_
#define DISPLAY_H_

#include <stdint.h>

#include "update.h"

// Implemented by display_log.c now; a real display driver implements the same three functions.
// Called from the system work queue, never from the OpenThread thread.
int display_init(void);
void display_show(const struct update* u);
void display_show_stale(uint32_t age_s, const struct update* last);  // last is NULL if nothing was received

#endif  // DISPLAY_H_
