#include "ssed_shell.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <openthread.h>
#include <openthread/error.h>
#include <openthread/link.h>
#include <openthread/thread.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/shell/shell.h>

#include "coap_display.h"

LOG_MODULE_REGISTER(ssed_shell, CONFIG_OT_SSED_LOG_LEVEL);

#define SETTINGS_ROOT       "ssed"
#define SETTINGS_KEY_TARGET SETTINGS_ROOT "/target"
#define SETTINGS_KEY_CSL    SETTINGS_ROOT "/csl"
#define CSL_MIN_MS          10
#define CSL_MAX_MS          10000

static uint32_t csl_ms = CONFIG_SSED_CSL_PERIOD_MS;

// The CSL period must be a multiple of 160 us (10 symbols)
uint32_t ssed_csl_period_us(void) {
    uint32_t us = csl_ms * 1000;

    return us - us % OT_LINK_CSL_PERIOD_TEN_SYMBOLS_UNIT_IN_USEC;
}

static int settings_set(const char* name, size_t len, settings_read_cb read_cb, void* cb_arg) {
    char addr[OT_IP6_ADDRESS_STRING_SIZE];
    uint32_t ms;
    ssize_t n;

    if (settings_name_steq(name, "csl", NULL)) {
        if (len != sizeof(ms) || read_cb(cb_arg, &ms, sizeof(ms)) != sizeof(ms)) return -EINVAL;
        if (ms >= CSL_MIN_MS && ms <= CSL_MAX_MS) csl_ms = ms;
        return 0;
    }

    if (!settings_name_steq(name, "target", NULL)) return -ENOENT;
    if (len >= sizeof(addr)) return -EINVAL;

    n = read_cb(cb_arg, addr, len);
    if (n < 0) return n;
    addr[n] = '\0';

    if (coap_display_set_target(addr) != 0) {
        LOG_WRN("Ignoring saved target, not an IPv6 address: %s", addr);
    } else {
        LOG_INF("Router address: %s (saved)", addr);
    }
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(ssed, SETTINGS_ROOT, NULL, settings_set, NULL, NULL);

int ssed_settings_load(void) {
    int ret = settings_subsys_init();

    if (ret == 0) ret = settings_load_subtree(SETTINGS_ROOT);
    if (ret != 0) LOG_ERR("Loading settings failed: %d", ret);
    return ret;
}

static int cmd_target(const struct shell* sh, size_t argc, char** argv) {
    struct coap_display_status st;
    int ret;

    if (argc == 1) {
        coap_display_get_status(&st);
        shell_print(sh, "%s", st.target[0] != '\0' ? st.target : "(not set)");
        return 0;
    }

    if (coap_display_set_target(argv[1]) != 0) {
        shell_error(sh, "Not an IPv6 address: %s", argv[1]);
        return -EINVAL;
    }

    ret = settings_save_one(SETTINGS_KEY_TARGET, argv[1], strlen(argv[1]));
    if (ret != 0) {
        shell_warn(sh, "Target set, but saving it failed (%d): it is lost on reboot", ret);
        return 0;
    }

    shell_print(sh, "Target set to %s and saved", argv[1]);
    return 0;
}

static int cmd_sub(const struct shell* sh, size_t argc, char** argv) {
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    coap_display_subscribe_now();
    shell_print(sh, "Subscribing (only while attached as a child), the result shows up in the log");
    return 0;
}

static int cmd_csl(const struct shell* sh, size_t argc, char** argv) {
    otInstance* instance = openthread_get_default_instance();
    unsigned long ms;
    char* end;
    otError err;
    uint32_t us;
    int ret;

    if (argc == 1) {
        openthread_mutex_lock();
        us = otLinkGetCslPeriod(instance);
        openthread_mutex_unlock();
        shell_print(sh, "%u.%03u ms", (unsigned int) (us / 1000), (unsigned int) (us % 1000));
        return 0;
    }

    ms = strtoul(argv[1], &end, 10);
    if (*end != '\0' || ms < CSL_MIN_MS || ms > CSL_MAX_MS) {
        shell_error(sh, "CSL period must be %d..%d ms", CSL_MIN_MS, CSL_MAX_MS);
        return -EINVAL;
    }

    csl_ms = ms;
    us = ssed_csl_period_us();

    openthread_mutex_lock();
    err = otLinkSetCslPeriod(instance, us);
    openthread_mutex_unlock();

    if (err != OT_ERROR_NONE) {
        shell_error(sh, "Setting CSL period failed: %s", otThreadErrorToString(err));
        return -EIO;
    }

    ret = settings_save_one(SETTINGS_KEY_CSL, &csl_ms, sizeof(csl_ms));
    if (ret != 0) {
        shell_warn(sh, "CSL period set, but saving it failed (%d): it is lost on reboot", ret);
        return 0;
    }

    shell_print(sh, "CSL period: %u.%03u ms, saved", (unsigned int) (us / 1000), (unsigned int) (us % 1000));
    return 0;
}

static int cmd_status(const struct shell* sh, size_t argc, char** argv) {
    otInstance* instance = openthread_get_default_instance();
    struct coap_display_status st;
    otRouterInfo parent = {0};
    bool has_parent, csl_enabled, csl_supported;
    otDeviceRole role;
    uint32_t poll_ms, csl_us;

    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    openthread_mutex_lock();
    role = otThreadGetDeviceRole(instance);
    has_parent = role == OT_DEVICE_ROLE_CHILD && otThreadGetParentInfo(instance, &parent) == OT_ERROR_NONE;
    poll_ms = otLinkGetPollPeriod(instance);
    csl_us = otLinkGetCslPeriod(instance);
    csl_enabled = otLinkIsCslEnabled(instance);
    csl_supported = otLinkIsCslSupported(instance);
    openthread_mutex_unlock();

    coap_display_get_status(&st);

    shell_print(sh, "role:         %s", otThreadDeviceRoleToString(role));
    if (has_parent) {
        shell_print(sh, "parent:       0x%04x", parent.mRloc16);
    } else {
        shell_print(sh, "parent:       (none)");
    }
    shell_print(sh, "csl:          %u.%03u ms, %s, parent %s CSL", (unsigned int) (csl_us / 1000),
                (unsigned int) (csl_us % 1000), csl_enabled ? "enabled" : "disabled",
                csl_supported ? "supports" : "does not support");
    shell_print(sh, "poll period:  %u ms", (unsigned int) poll_ms);
    shell_print(sh, "target:       %s", st.target[0] != '\0' ? st.target : "(not set)");
    shell_print(sh, "subscription: %s", st.subscription);
    shell_print(sh, "updates:      %u received, %u missed, %u sender(s)", (unsigned int) st.received,
                (unsigned int) st.missed, (unsigned int) st.senders);
    if (st.has_last) {
        shell_print(sh, "last update:  %s v=%s seq=%u boot=%u, %u s ago", st.last.id, st.last.has_v ? st.last.v : "-",
                    (unsigned int) st.last.seq, (unsigned int) st.last.boot,
                    (unsigned int) ((k_uptime_get() - st.last.rx_ms) / MSEC_PER_SEC));
    } else {
        shell_print(sh, "last update:  (none)");
    }
    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(ssed_cmds,
                               SHELL_CMD_ARG(target, NULL, "Show or set the router address: ssed target [<ML-EID>]",
                                             cmd_target, 1, 1),
                               SHELL_CMD(sub, NULL, "Subscribe at the router now", cmd_sub),
                               SHELL_CMD_ARG(csl, NULL, "Show or set the CSL period: ssed csl [<ms>]", cmd_csl, 1, 1),
                               SHELL_CMD(status, NULL, "Role, parent, CSL, poll period, target, subscription, updates",
                                         cmd_status),
                               SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(ssed, &ssed_cmds, "Synchronized sleepy end device (display node)", NULL);
