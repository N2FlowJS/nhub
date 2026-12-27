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
