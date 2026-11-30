#
# Copyright (c) 2020 Nordic Semiconductor ASA
#
# SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
#
cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(ot_ssed)

target_sources(app PRIVATE
  src/main.c
  src/coap_display.c
  src/update.c
  src/display_log.c
  src/led.c
  src/ssed_shell.c
)

target_sources_ifdef(CONFIG_SSED_LOW_POWER app PRIVATE src/low_power.c)
