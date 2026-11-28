#include "sed_shell.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <openthread.h>
#include <openthread/link.h>
#include <openthread/thread.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/shell/shell.h>

#include "heartbeat.h"

LOG_MODULE_REGISTER(sed_shell, CONFIG_OT_SED_LOG_LEVEL);

#define SETTINGS_ROOT       "sed"
#define SETTINGS_KEY_TARGET SETTINGS_ROOT "/target"
#define SETTINGS_KEY_TYPE   SETTINGS_ROOT "/type"
#define SETTINGS_KEY_BOOT   SETTINGS_ROOT "/boot"
#define PERIOD_MAX_S        86400

static uint32_t boot_count;

static int load_type(size_t len, settings_read_cb read_cb, void* cb_arg) {
    uint8_t con;

    if (len != sizeof(con) || read_cb(cb_arg, &con, sizeof(con)) != sizeof(con)) return -EINVAL;
    heartbeat_set_confirmable(con);
    return 0;
}

static int load_boot(size_t len, settings_read_cb read_cb, void* cb_arg) {
    if (len != sizeof(boot_count) || read_cb(cb_arg, &boot_count, sizeof(boot_count)) != sizeof(boot_count)) {
        return -EINVAL;
    }
    return 0;
}

static int settings_set(const char* name, size_t len, settings_read_cb read_cb, void* cb_arg) {
    char addr[OT_IP6_ADDRESS_STRING_SIZE];
    ssize_t n;

    if (settings_name_steq(name, "type", NULL)) return load_type(len, read_cb, cb_arg);
    if (settings_name_steq(name, "boot", NULL)) return load_boot(len, read_cb, cb_arg);
    if (!settings_name_steq(name, "target", NULL)) return -ENOENT;
    if (len >= sizeof(addr)) return -EINVAL;

    n = read_cb(cb_arg, addr, len);
    if (n < 0) return n;
    addr[n] = '\0';

    if (heartbeat_set_target(addr) != 0) {
        LOG_WRN("Ignoring saved target, not an IPv6 address: %s", addr);
    } else {
        LOG_INF("Heartbeat target: %s (saved)", addr);
    }
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(sed, SETTINGS_ROOT, NULL, settings_set, NULL, NULL);

int sed_settings_load(void) {
    int ret = settings_subsys_init();

    if (ret == 0) ret = settings_load_subtree(SETTINGS_ROOT);
    if (ret != 0) {
        LOG_ERR("Loading settings failed: %d", ret);
        return ret;
    }

    boot_count++;
    heartbeat_set_boot(boot_count);
    ret = settings_save_one(SETTINGS_KEY_BOOT, &boot_count, sizeof(boot_count));
    if (ret != 0) LOG_ERR("Saving boot counter failed: %d", ret);
    LOG_INF("Boot %u", (unsigned int) boot_count);
    return ret;
}

static int cmd_target(const struct shell* sh, size_t argc, char** argv) {
    struct heartbeat_status st;
    int ret;

    if (argc == 1) {
        heartbeat_get_status(&st);
        shell_print(sh, "%s", st.target[0] != '\0' ? st.target : "(not set)");
        return 0;
    }

    if (heartbeat_set_target(argv[1]) != 0) {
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

static int cmd_period(const struct shell* sh, size_t argc, char** argv) {
    char* end;
    unsigned long seconds;

    ARG_UNUSED(argc);

    seconds = strtoul(argv[1], &end, 10);
    if (*end != '\0' || seconds == 0 || seconds > PERIOD_MAX_S) {
        shell_error(sh, "Period must be 1..%d seconds", PERIOD_MAX_S);
        return -EINVAL;
    }

    heartbeat_set_period(seconds);
    shell_print(sh, "Heartbeat period: %lu s (until reboot)", seconds);
    return 0;
}

static int cmd_type(const struct shell* sh, size_t argc, char** argv) {
    struct heartbeat_status st;
    uint8_t con;
    int ret;

    if (argc == 1) {
        heartbeat_get_status(&st);
        shell_print(sh, "%s", st.confirmable ? "con" : "non");
        return 0;
    }

    if (strcmp(argv[1], "con") == 0) {
        con = 1;
    } else if (strcmp(argv[1], "non") == 0) {
        con = 0;
    } else {
        shell_error(sh, "Type must be con or non");
        return -EINVAL;
    }

    heartbeat_set_confirmable(con);
    ret = settings_save_one(SETTINGS_KEY_TYPE, &con, sizeof(con));
    if (ret != 0) {
        shell_warn(sh, "Type set, but saving it failed (%d): it is lost on reboot", ret);
        return 0;
    }

    shell_print(sh, "Heartbeat type: %s, saved", argv[1]);
    return 0;
}

static int cmd_send(const struct shell* sh, size_t argc, char** argv) {
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    heartbeat_send_now();
    shell_print(sh, "Sending a heartbeat, the result shows up in the log");
    return 0;
}

static int cmd_status(const struct shell* sh, size_t argc, char** argv) {
    otInstance* instance = openthread_get_default_instance();
    struct heartbeat_status st;
    otRouterInfo parent = {0};
    bool has_parent;
    otDeviceRole role;
    uint32_t poll_ms;

    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    openthread_mutex_lock();
    role = otThreadGetDeviceRole(instance);
    has_parent = role == OT_DEVICE_ROLE_CHILD && otThreadGetParentInfo(instance, &parent) == OT_ERROR_NONE;
    poll_ms = otLinkGetPollPeriod(instance);
    openthread_mutex_unlock();

    heartbeat_get_status(&st);

    shell_print(sh, "role:        %s", otThreadDeviceRoleToString(role));
    if (has_parent) {
        shell_print(sh, "parent:      0x%04x", parent.mRloc16);
    } else {
        shell_print(sh, "parent:      (none)");
    }
    shell_print(sh, "poll period: %u ms", (unsigned int) poll_ms);
    shell_print(sh, "target:      %s", st.target[0] != '\0' ? st.target : "(not set)");
    shell_print(sh, "heartbeat:   %s, every %u s, %s", st.running ? "running" : "stopped", (unsigned int) st.period_s,
                st.confirmable ? "CON" : "NON");
    shell_print(sh, "boot:        %u", (unsigned int) st.boot);
    shell_print(sh, "seq:         %u", (unsigned int) st.seq);
    shell_print(sh, "last result: %s", st.last_result);
    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(
        sed_cmds,
        SHELL_CMD_ARG(target, NULL, "Show or set the heartbeat target: sed target [<ML-EID>]", cmd_target, 1, 1),
        SHELL_CMD_ARG(period, NULL, "Set the heartbeat period: sed period <seconds>", cmd_period, 2, 0),
        SHELL_CMD_ARG(type, NULL, "Show or set the message type: sed type [con|non]", cmd_type, 1, 1),
        SHELL_CMD(send, NULL, "Send one heartbeat now", cmd_send),
        SHELL_CMD(status, NULL, "Role, parent, poll period, target, type, boot, seq, last result", cmd_status),
        SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(sed, &sed_cmds, "Sleepy end device heartbeat", NULL);
