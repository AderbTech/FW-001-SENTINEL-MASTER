cmake_minimum_required(VERSION 3.20)
project(combus_host_tests C)

enable_testing()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../lib/combus ${CMAKE_CURRENT_BINARY_DIR}/combus)

function(combus_add_test name)
	add_executable(${name} ${name}.c)
	target_link_libraries(${name} PRIVATE combus)
	target_compile_features(${name} PRIVATE c_std_11)
	target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
	add_test(NAME ${name} COMMAND ${name})
endfunction()

combus_add_test(test_crc16)
combus_add_test(test_frame)
combus_add_test(test_stream)
combus_add_test(test_master)
combus_add_test(test_enrol)
