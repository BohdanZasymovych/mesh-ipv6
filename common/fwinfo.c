// `fwinfo` shell command: what firmware is running on this board.

#include <openthread/instance.h>
#include <zephyr/devicetree.h>
#include <zephyr/linker/linker-defs.h>
#include <zephyr/shell/shell.h>
#include <zephyr/version.h>

// ot-node is also the topology monitor when built with CONFIG_OT_NODE_MONITOR
#ifdef CONFIG_OT_NODE_MONITOR
#define MONITOR_LABEL ", monitor"
#else
#define MONITOR_LABEL ""
#endif

// Size of the slot the image is flashed to (the bootloader and SoftDevice are outside it)
#if DT_HAS_CHOSEN(zephyr_code_partition)
#define APP_SLOT_SIZE DT_REG_SIZE(DT_CHOSEN(zephyr_code_partition))
#else
#define APP_SLOT_SIZE (CONFIG_FLASH_SIZE * 1024)
#endif

static int cmd_fw(const struct shell* sh, size_t argc, char** argv) {
    size_t used = (size_t) _flash_used;

    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    shell_print(sh, "type:       %s%s", CONFIG_MESH_FW_TYPE, MONITOR_LABEL);
    shell_print(sh, "version:    %s", MESH_GIT_VERSION);
    shell_print(sh, "built:      %s", MESH_BUILD_TIME);
    shell_print(sh, "board:      %s", CONFIG_BOARD_TARGET);
    shell_print(sh, "zephyr:     %s", KERNEL_VERSION_STRING);
    shell_print(sh, "openthread: %s", otGetVersionString());
    shell_print(sh, "flash:      %u of %u bytes (%u%%)", (unsigned int) used, (unsigned int) APP_SLOT_SIZE,
                (unsigned int) (used * 100 / APP_SLOT_SIZE));
    shell_print(sh, "dataset:    %s", sizeof(CONFIG_MESH_DATASET_HEX) > 1 ? "built in" : "none (set by hand)");
    return 0;
}

SHELL_CMD_REGISTER(fwinfo, NULL, "Firmware type, version, build, flash usage", cmd_fw);
