#include "monitor.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(monitor, CONFIG_OT_NODE_MONITOR_LOG_LEVEL);

int monitor_init(void) {
    LOG_INF("Monitor started");

    return 0;
}
