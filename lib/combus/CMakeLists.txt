# Portable COMBUS codec / master core (SEN-PRO-001 Rev 0.9).
# Host: static library for CTest. Zephyr: sources added by the app CMakeLists.

cmake_minimum_required(VERSION 3.20)

set(COMBUS_SOURCES
	${CMAKE_CURRENT_SOURCE_DIR}/src/crc16.c
	${CMAKE_CURRENT_SOURCE_DIR}/src/codec.c
	${CMAKE_CURRENT_SOURCE_DIR}/src/addr.c
	${CMAKE_CURRENT_SOURCE_DIR}/src/master.c
	PARENT_SCOPE
)

set(COMBUS_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include PARENT_SCOPE)

if(NOT ZEPHYR_BASE)
	add_library(combus STATIC
		src/crc16.c
		src/codec.c
		src/addr.c
		src/master.c
	)
	target_include_directories(combus PUBLIC include)
	target_compile_features(combus PUBLIC c_std_11)
	target_compile_options(combus PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
