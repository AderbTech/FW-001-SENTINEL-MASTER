# Sentinel Master — Zephyr RTOS bench-test firmware (FW-001)
# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.20.0)

# Out-of-tree Guition JC-ESP32P4-M3-DEV board definition
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_SOURCE_DIR})

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(sentinel_master LANGUAGES C)

# Portable COMBUS core (no Zephyr headers inside lib/combus)
target_sources(app PRIVATE
	lib/combus/src/crc16.c
	lib/combus/src/codec.c
	lib/combus/src/addr.c
	lib/combus/src/master.c
	src/main.c
	src/rs485.c
	src/sim_nodes.c
	src/poll_loop.c
	src/shell_cli.c
)

target_include_directories(app PRIVATE
	src
	lib/combus/include
)
