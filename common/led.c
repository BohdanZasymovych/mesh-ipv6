#include "led.h"

#include <errno.h>

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(led, CONFIG_MESH_COMMON_LOG_LEVEL);

#define LED_NODE   DT_ALIAS(led0)
#define LED_ON_MS  60
#define LED_OFF_MS 140

#if defined(CONFIG_MESH_LED) && DT_NODE_HAS_STATUS_OKAY(LED_NODE)

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(LED_NODE, gpios);
static atomic_t steps_left;

static void blink_handler(struct k_work* work);
static K_WORK_DELAYABLE_DEFINE(blink_work, blink_handler);

static void blink_handler(struct k_work* work) {
    atomic_val_t left = atomic_dec(&steps_left) - 1;

    ARG_UNUSED(work);

    if (left <= 0) {
        atomic_set(&steps_left, 0);
        gpio_pin_set_dt(&led, 0);
        return;
    }

    // Odd steps turn the LED on, even steps turn it off
    gpio_pin_set_dt(&led, left % 2);
    k_work_schedule(&blink_work, K_MSEC(left % 2 ? LED_ON_MS : LED_OFF_MS));
}

int led_init(void) {
    if (!gpio_is_ready_dt(&led)) {
        LOG_ERR("LED GPIO not ready");
        return -ENODEV;
    }
    return gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);
}

void led_blink(unsigned int count) {
    atomic_set(&steps_left, 2 * count);
    k_work_reschedule(&blink_work, K_NO_WAIT);
}

#else

int led_init(void) {
    return 0;
}

void led_blink(unsigned int count) {
    ARG_UNUSED(count);
}

#endif
