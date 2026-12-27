if(NOT DEFINED PROG OR NOT DEFINED SRC_DIR)
  message(FATAL_ERROR "PROG and SRC_DIR must be defined")
endif()

set(TEST_BIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_test_bins")
file(REMOVE_RECURSE "${TEST_BIN_DIR}")
file(MAKE_DIRECTORY "${TEST_BIN_DIR}")
file(WRITE "${TEST_BIN_DIR}/nbased" "")

execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --bin-dir "${TEST_BIN_DIR}" --dump-status
  RESULT_VARIABLE RC
  OUTPUT_VARIABLE OUT
  ERROR_VARIABLE ERR
)
file(REMOVE_RECURSE "${TEST_BIN_DIR}")

if(NOT RC EQUAL 0)
  message(FATAL_ERROR "nhub-studio --dump-status failed (${RC}): ${ERR}")
endif()
if(NOT OUT MATCHES "\"organization\":\"N2FlowJS\"")
  message(FATAL_ERROR "Missing organization field in: ${OUT}")
endif()
if(NOT OUT MATCHES "\"total_installed\":1")
  message(FATAL_ERROR "Expected total_installed=1 in: ${OUT}")
endif()
if(NOT OUT MATCHES "\"id\":\"nbase\"")
  message(FATAL_ERROR "Missing nbase entry in: ${OUT}")
endif()

# Empty bin-dir should report total_installed=0
set(EMPTY_BIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_empty_bins")
file(REMOVE_RECURSE "${EMPTY_BIN_DIR}")
file(MAKE_DIRECTORY "${EMPTY_BIN_DIR}")
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --bin-dir "${EMPTY_BIN_DIR}" --dump-status
  RESULT_VARIABLE RC_EMPTY
  OUTPUT_VARIABLE OUT_EMPTY
  ERROR_VARIABLE ERR_EMPTY
)
file(REMOVE_RECURSE "${EMPTY_BIN_DIR}")

if(NOT RC_EMPTY EQUAL 0)
  message(FATAL_ERROR "nhub-studio empty bin-dir failed (${RC_EMPTY}): ${ERR_EMPTY}")
endif()
if(NOT OUT_EMPTY MATCHES "\"total_installed\":0")
  message(FATAL_ERROR "Expected total_installed=0 in: ${OUT_EMPTY}")
endif()

# Missing registry should gracefully fall back to built-in app list
execute_process(
  COMMAND "${PROG}" "${CMAKE_CURRENT_BINARY_DIR}/nonexistent_apps.json" --dump-status
  RESULT_VARIABLE RC_FALLBACK
  OUTPUT_VARIABLE OUT_FALLBACK
  ERROR_VARIABLE ERR_FALLBACK
)
if(NOT RC_FALLBACK EQUAL 0)
  message(FATAL_ERROR "nhub-studio built-in fallback failed (${RC_FALLBACK}): ${ERR_FALLBACK}")
endif()
if(NOT OUT_FALLBACK MATCHES "\"source\":\"built-in\"")
  message(FATAL_ERROR "Expected source=built-in in: ${OUT_FALLBACK}")
endif()
if(NOT OUT_FALLBACK MATCHES "\"total_installed\":0")
  message(FATAL_ERROR "Expected total_installed=0 in fallback: ${OUT_FALLBACK}")
endif()
if(NOT OUT_FALLBACK MATCHES "\"id\":\"nbase\"")
  message(FATAL_ERROR "Missing nbase entry in fallback: ${OUT_FALLBACK}")
endif()
