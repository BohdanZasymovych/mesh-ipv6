#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <openthread.h>
#include <openthread/thread.h>
#include <openthread/thread_ftd.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>

#include "storage.h"
#include "storage_coap.h"

static void print_update(const struct shell* sh, const char* prefix, const struct update* u, int64_t now) {
    char up[12] = "-";

    if (u->has_up) snprintf(up, sizeof(up), "%u", (unsigned int) u->up);
    shell_print(sh, "%sboot=%u seq=%u up=%s v=%s age=%us", prefix, (unsigned int) u->boot, (unsigned int) u->seq, up,
                u->has_v ? u->v : "-", (unsigned int) ((now - u->rx_ms) / MSEC_PER_SEC));
}

static int cmd_status(const struct shell* sh, size_t argc, char** argv) {
    otInstance* instance = openthread_get_default_instance();
    char mleid[OT_IP6_ADDRESS_STRING_SIZE];
    struct storage_totals t;
    struct push_stats ps;
    otChildInfo child;
    otDeviceRole role;
    uint16_t rloc16, max_children, children = 0;
    bool eligible;
    uint32_t subs;

    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    openthread_mutex_lock();
    role = otThreadGetDeviceRole(instance);
    rloc16 = otThreadGetRloc16(instance);
    eligible = otThreadIsRouterEligible(instance);
    otIp6AddressToString(otThreadGetMeshLocalEid(instance), mleid, sizeof(mleid));
    max_children = otThreadGetMaxAllowedChildren(instance);
    for (uint16_t i = 0; i < max_children; i++) {
        if (otThreadGetChildInfoByIndex(instance, i, &child) == OT_ERROR_NONE) children++;
    }
    openthread_mutex_unlock();

    storage_get_totals(&t);
    storage_coap_get_push_stats(&ps);
    subs = storage_coap_subscriber_count();

    shell_print(sh, "role:        %s%s", otThreadDeviceRoleToString(role), eligible ? "" : " (not router eligible)");
    shell_print(sh, "rloc16:      0x%04x", rloc16);
    shell_print(sh, "ml-eid:      %s", mleid);
    shell_print(sh, "children:    %u", children);
    shell_print(sh, "heartbeats:  %u received, %u missed, %u duplicates, %u reboots, %u sender(s)",
                (unsigned int) t.received, (unsigned int) t.missed, (unsigned int) t.duplicates,
                (unsigned int) t.reboots, (unsigned int) t.senders);
    shell_print(sh, "subscribers: %u", (unsigned int) subs);
    shell_print(sh, "push:        %s, %u sent, %u acked, %u failed", storage_coap_push_con() ? "CON" : "NON",
                (unsigned int) ps.sent, (unsigned int) ps.acked, (unsigned int) ps.failed);
    return 0;
}

static int cmd_data(const struct shell* sh, size_t argc, char** argv) {
    int64_t now = k_uptime_get();
    struct sender s;
    struct update u;
    bool any = false;

    if (argc == 2) {
        for (size_t n = 0; storage_get_history(argv[1], n, &u) == 0; n++) {
            print_update(sh, "  ", &u, now);
            any = true;
        }
        if (!any) shell_print(sh, "No data from %s", argv[1]);
        return 0;
    }

    for (size_t i = 0; i < CONFIG_MESH_UPDATE_MAX_SENDERS; i++) {
        char prefix[16];

        if (!storage_get_sender(i, &s)) continue;
        snprintf(prefix, sizeof(prefix), "%-8s ", s.last.id);
        print_update(sh, prefix, &s.last, now);
        shell_print(sh, "         received=%u missed=%u dup=%u reboots=%u", (unsigned int) s.received,
                    (unsigned int) s.missed, (unsigned int) s.duplicates, (unsigned int) s.reboots);
        any = true;
    }
    if (!any) shell_print(sh, "No data yet");
    return 0;
}

static int cmd_subs(const struct shell* sh, size_t argc, char** argv) {
    struct subscriber_info si;
    uint32_t n;

    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    for (n = 0; storage_coap_get_subscriber(n, &si); n++) {
        shell_print(sh, "[%s]:%u /%s refreshed %us ago, %u failure(s)", si.addr, si.port, si.uri,
                    (unsigned int) si.age_s, si.fails);
    }
    if (n == 0) shell_print(sh, "No subscribers");
    return 0;
}

static int cmd_push(const struct shell* sh, size_t argc, char** argv) {
    if (argc == 2) {
        if (strcmp(argv[1], "con") == 0) {
            storage_coap_set_push_con(true);
        } else if (strcmp(argv[1], "non") == 0) {
            storage_coap_set_push_con(false);
        } else {
            shell_error(sh, "Type must be con or non");
            return -EINVAL;
        }
    }
    shell_print(sh, "Push type: %s", storage_coap_push_con() ? "CON" : "NON");
    return 0;
}

static int cmd_clear(const struct shell* sh, size_t argc, char** argv) {
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    storage_clear();
    storage_coap_clear_stats();
    shell_print(sh, "Stored data and counters cleared (subscribers kept)");
    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(
        router_cmds, SHELL_CMD(status, NULL, "Role, RLOC16, ML-EID, children, heartbeat and push counters", cmd_status),
        SHELL_CMD_ARG(data, NULL, "Latest update of every sender, or the history of one: router data [<id>]", cmd_data,
                      1, 1),
        SHELL_CMD(subs, NULL, "Subscribers", cmd_subs),
        SHELL_CMD_ARG(push, NULL, "Show or set the push type: router push [con|non]", cmd_push, 1, 1),
        SHELL_CMD(clear, NULL, "Clear stored data and counters", cmd_clear), SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(router, &router_cmds, "Storage router", NULL);
