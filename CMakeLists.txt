cmake_minimum_required(VERSION 3.16)
project(nhub VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_library(nhub_static STATIC src/semver.c src/sha256.c src/release.c src/registry.c)
target_include_directories(nhub_static PUBLIC include)
if(MSVC)
  target_compile_definitions(nhub_static PUBLIC _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(nhub_static PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
endif()

add_executable(nhub-cli apps/nhub_cli.c)
target_link_libraries(nhub-cli PRIVATE nhub_static)
if(NOT MSVC)
  target_compile_options(nhub-cli PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
endif()

enable_testing()
add_executable(test_nhub tests/test_nhub.c)
target_link_libraries(test_nhub PRIVATE nhub_static)
target_compile_definitions(test_nhub PRIVATE NHUB_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT MSVC)
  target_compile_options(test_nhub PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
endif()
add_test(NAME nhub_suite COMMAND test_nhub)
add_test(
  NAME nhub_cli_smoke
  COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:nhub-cli> -DSRC_DIR=${CMAKE_CURRENT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_nhub_cli.cmake
)

install(TARGETS nhub-cli RUNTIME DESTINATION bin)
install(FILES include/nhub.h DESTINATION include)
install(FILES registry/apps.json DESTINATION share/nhub)
