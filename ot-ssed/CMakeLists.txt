#
# Copyright (c) 2020 Nordic Semiconductor ASA
#
# SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
#
cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(ot_ssed)

include(${CMAKE_CURRENT_SOURCE_DIR}/../common/common.cmake)

target_sources(app PRIVATE
  src/main.c
  src/coap_display.c
  src/display_log.c
  src/ssed_shell.c
)
