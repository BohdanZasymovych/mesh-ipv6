#include "display.h"

#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(display, CONFIG_OT_SSED_LOG_LEVEL);

int display_init(void) {
    return 0;
}

void display_show(const struct update* u) {
    LOG_INF("DISPLAY %s: v=%s seq=%u boot=%u", u->id, u->has_v ? u->v : "-", (unsigned int) u->seq,
            (unsigned int) u->boot);
}

void display_show_stale(uint32_t age_s, const struct update* last) {
    if (last == NULL) {
        LOG_INF("DISPLAY stale: no data for %u s", (unsigned int) age_s);
    } else {
        LOG_INF("DISPLAY stale: %s v=%s, last update %u s ago", last->id, last->has_v ? last->v : "-",
                (unsigned int) age_s);
    }
}
