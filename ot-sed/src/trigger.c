#include "trigger.h"

#include <errno.h>

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "heartbeat.h"

LOG_MODULE_REGISTER(trigger, CONFIG_OT_SED_LOG_LEVEL);

#define TRIGGER_NODE DT_ALIAS(sed_trigger)

#if DT_NODE_HAS_STATUS_OKAY(TRIGGER_NODE)

static const struct gpio_dt_spec trigger = GPIO_DT_SPEC_GET(TRIGGER_NODE, gpios);
static struct gpio_callback trigger_cb;

static void debounce_handler(struct k_work* work) {
    ARG_UNUSED(work);

    if (gpio_pin_get_dt(&trigger) > 0) {
        LOG_INF("Trigger: sending a heartbeat now");
        heartbeat_send_now();
    }
}

static K_WORK_DELAYABLE_DEFINE(debounce_work, debounce_handler);

static void trigger_isr(const struct device* port, struct gpio_callback* cb, gpio_port_pins_t pins) {
    ARG_UNUSED(port);
    ARG_UNUSED(cb);
    ARG_UNUSED(pins);

    k_work_reschedule(&debounce_work, K_MSEC(CONFIG_SED_TRIGGER_DEBOUNCE_MS));
}

int trigger_init(void) {
    int ret;

    if (!gpio_is_ready_dt(&trigger)) {
        LOG_ERR("Trigger GPIO not ready");
        return -ENODEV;
    }

    ret = gpio_pin_configure_dt(&trigger, GPIO_INPUT);
    if (ret == 0) ret = gpio_pin_interrupt_configure_dt(&trigger, GPIO_INT_EDGE_TO_ACTIVE);
    if (ret != 0) {
        LOG_ERR("Trigger GPIO setup failed: %d", ret);
        return ret;
    }

    gpio_init_callback(&trigger_cb, trigger_isr, BIT(trigger.pin));
    ret = gpio_add_callback_dt(&trigger, &trigger_cb);
    if (ret != 0) {
        LOG_ERR("Trigger callback setup failed: %d", ret);
        return ret;
    }

    LOG_INF("Trigger ready on %s pin %u", trigger.port->name, trigger.pin);
    return 0;
}

#else

int trigger_init(void) {
    LOG_WRN("No sed-trigger alias in the devicetree, trigger disabled");
    return -ENODEV;
}

#endif
