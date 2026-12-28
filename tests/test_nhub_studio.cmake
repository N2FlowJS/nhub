if(NOT DEFINED PROG OR NOT DEFINED SRC_DIR)
  message(FATAL_ERROR "PROG and SRC_DIR must be defined")
endif()

set(TEST_BIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_test_bins")
file(REMOVE_RECURSE "${TEST_BIN_DIR}")
file(MAKE_DIRECTORY "${TEST_BIN_DIR}")
if(WIN32)
  file(WRITE "${TEST_BIN_DIR}/nbased.exe" "")
  file(MAKE_DIRECTORY "${TEST_BIN_DIR}/nbase-cli.exe")
else()
  file(WRITE "${TEST_BIN_DIR}/nbased" "")
  file(MAKE_DIRECTORY "${TEST_BIN_DIR}/nbase-cli")
endif()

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
if(NOT OUT MATCHES "\"bin_dir\":\"[^\"]*nhub_studio_test_bins\"")
  message(FATAL_ERROR "Missing bin_dir field in: ${OUT}")
endif()
if(NOT OUT MATCHES "\"total_installed\":1")
  message(FATAL_ERROR "Expected total_installed=1 in: ${OUT}")
endif()
if(NOT OUT MATCHES "\"missing_bins\":4")
  message(FATAL_ERROR "Expected missing_bins=4 for nbase in: ${OUT}")
endif()
if(NOT OUT MATCHES "\"installed\":\\[\"nbased(\\.exe)?\"\\]")
  message(FATAL_ERROR "Expected installed array with nbased in: ${OUT}")
endif()
if(NOT OUT MATCHES "\"missing\":\\[\"nbase-studio(\\.exe)?\"")
  message(FATAL_ERROR "Expected missing array with nbase-studio in: ${OUT}")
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

# Named --registry flag + --version + strict missing-arg/unknown-flag rejection
execute_process(
  COMMAND "${PROG}" --registry "${SRC_DIR}/registry/apps.json" --dump-status
  RESULT_VARIABLE RC_NAMED
  OUTPUT_VARIABLE OUT_NAMED
  ERROR_VARIABLE ERR_NAMED
)
if(NOT RC_NAMED EQUAL 0 OR NOT OUT_NAMED MATCHES "\"source\":\"[^\"]*apps\\.json\"")
  message(FATAL_ERROR "nhub-studio --registry flag failed (${RC_NAMED}): ${OUT_NAMED} ${ERR_NAMED}")
endif()

execute_process(
  COMMAND "${PROG}" --version
  RESULT_VARIABLE RC_VER
  OUTPUT_VARIABLE OUT_VER
)
if(NOT RC_VER EQUAL 0 OR NOT OUT_VER MATCHES "^nhub-studio ")
  message(FATAL_ERROR "nhub-studio --version failed (${RC_VER}): ${OUT_VER}")
endif()

execute_process(
  COMMAND "${PROG}" --help
  RESULT_VARIABLE RC_HELP
  OUTPUT_VARIABLE OUT_HELP
)
if(NOT RC_HELP EQUAL 0 OR NOT OUT_HELP MATCHES "Usage:")
  message(FATAL_ERROR "nhub-studio --help failed (${RC_HELP}): ${OUT_HELP}")
endif()

execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" "extra_positional"
  RESULT_VARIABLE RC_EXTRA
  ERROR_VARIABLE ERR_EXTRA
)
if(RC_EXTRA EQUAL 0 OR NOT ERR_EXTRA MATCHES "Unexpected argument")
  message(FATAL_ERROR "Expected extra positional failure: ${RC_EXTRA} ${ERR_EXTRA}")
endif()

execute_process(COMMAND "${PROG}" --bin-dir RESULT_VARIABLE RC_MISS_BIN ERROR_VARIABLE ERR_MISS_BIN)
if(RC_MISS_BIN EQUAL 0 OR NOT ERR_MISS_BIN MATCHES "Missing value for --bin-dir")
  message(FATAL_ERROR "Expected --bin-dir missing value failure: ${RC_MISS_BIN} ${ERR_MISS_BIN}")
endif()

execute_process(COMMAND "${PROG}" --registry RESULT_VARIABLE RC_MISS_REG ERROR_VARIABLE ERR_MISS_REG)
if(RC_MISS_REG EQUAL 0 OR NOT ERR_MISS_REG MATCHES "Missing value for --registry")
  message(FATAL_ERROR "Expected --registry missing value failure: ${RC_MISS_REG} ${ERR_MISS_REG}")
endif()

execute_process(COMMAND "${PROG}" --bin-dir "" RESULT_VARIABLE RC_EMPTY_BIN ERROR_VARIABLE ERR_EMPTY_BIN)
if(RC_EMPTY_BIN EQUAL 0 OR NOT ERR_EMPTY_BIN MATCHES "Empty --bin-dir is not allowed")
  message(FATAL_ERROR "Expected empty --bin-dir failure: ${RC_EMPTY_BIN} ${ERR_EMPTY_BIN}")
endif()

execute_process(COMMAND "${PROG}" --registry "" RESULT_VARIABLE RC_EMPTY_REG ERROR_VARIABLE ERR_EMPTY_REG)
if(RC_EMPTY_REG EQUAL 0 OR NOT ERR_EMPTY_REG MATCHES "Empty --registry is not allowed")
  message(FATAL_ERROR "Expected empty --registry failure: ${RC_EMPTY_REG} ${ERR_EMPTY_REG}")
endif()

execute_process(COMMAND "${PROG}" --unknown-flag RESULT_VARIABLE RC_UNK ERROR_VARIABLE ERR_UNK)
if(RC_UNK EQUAL 0 OR NOT ERR_UNK MATCHES "Unknown option")
  message(FATAL_ERROR "Expected unknown option failure: ${RC_UNK} ${ERR_UNK}")
endif()

# Verify --dump-status escapes organization & path strings as valid JSON
set(ESC_REG_FILE "${CMAKE_CURRENT_BINARY_DIR}/nhub \"quoted\"_apps.json")
file(WRITE "${ESC_REG_FILE}" "{\"organization\":\"N2Flow \\\"Org\\\"\\\\Dev\",\"apps\":[{\"id\":\"demo\",\"repo\":\"N2FlowJS/demo\",\"default_port\":8080}]}")
execute_process(
  COMMAND "${PROG}" --registry "${ESC_REG_FILE}" --dump-status
  RESULT_VARIABLE RC_ESC
  OUTPUT_VARIABLE OUT_ESC
  ERROR_VARIABLE ERR_ESC
)
file(REMOVE "${ESC_REG_FILE}")
if(NOT RC_ESC EQUAL 0)
  message(FATAL_ERROR "nhub-studio escaped JSON test failed (${RC_ESC}): ${ERR_ESC}")
endif()
if(NOT OUT_ESC MATCHES "\"organization\":\"N2Flow \\\\\"Org\\\\\"\\\\\\\\Dev\"")
  message(FATAL_ERROR "Expected escaped organization in --dump-status output: ${OUT_ESC}")
endif()
if(NOT OUT_ESC MATCHES "\\\\\"quoted\\\\\"_apps\\.json")
  message(FATAL_ERROR "Expected escaped registry path in --dump-status output: ${OUT_ESC}")
endif()

# Release & Checksum Viewer headless tests (verified match + tampered mismatch + invalid --asset)
set(RV_DIR "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_release_test")
file(REMOVE_RECURSE "${RV_DIR}")
file(MAKE_DIRECTORY "${RV_DIR}")
set(RV_ASSET_FILE "${RV_DIR}/nbase-linux.tar.gz")
file(WRITE "${RV_ASSET_FILE}" "hello-nbase")
file(SHA256 "${RV_ASSET_FILE}" RV_HEX)
set(RV_SUMS_FILE "${RV_DIR}/SHA256SUMS.txt")
file(WRITE "${RV_SUMS_FILE}" "${RV_HEX}  nbase-linux.tar.gz\n")
set(RV_JSON_FILE "${RV_DIR}/release.json")
file(WRITE "${RV_JSON_FILE}" "{\"tag_name\":\"v1.2.3\",\"draft\":false,\"prerelease\":false,\"html_url\":\"https://github.com/N2FlowJS/nbase/releases/tag/v1.2.3\",\"assets\":[{\"name\":\"nbase-linux.tar.gz\",\"size\":11,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v1.2.3/nbase-linux.tar.gz\"},{\"name\":\"SHA256SUMS.txt\",\"size\":84,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v1.2.3/SHA256SUMS.txt\"}]}")

execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json"
          --release-json "${RV_JSON_FILE}"
          --asset "nbase-linux.tar.gz"
          --checksums "${RV_SUMS_FILE}"
          --verify-file "${RV_ASSET_FILE}"
          --dump-status
  RESULT_VARIABLE RC_RV_OK
  OUTPUT_VARIABLE OUT_RV_OK
  ERROR_VARIABLE ERR_RV_OK
)
if(NOT RC_RV_OK EQUAL 0)
  file(REMOVE_RECURSE "${RV_DIR}")
  message(FATAL_ERROR "nhub-studio release verify test failed (${RC_RV_OK}): ${ERR_RV_OK}")
endif()
if(NOT OUT_RV_OK MATCHES "\"tag\":\"v1\\.2\\.3\"" OR NOT OUT_RV_OK MATCHES "\"status\":\"verified\"" OR NOT OUT_RV_OK MATCHES "\"asset_size\":11")
  file(REMOVE_RECURSE "${RV_DIR}")
  message(FATAL_ERROR "Unexpected release verify JSON: ${OUT_RV_OK}")
endif()

# Tampered file should report status=mismatch
file(WRITE "${RV_ASSET_FILE}" "tampered-nbase")
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json"
          --release-json "${RV_JSON_FILE}"
          --asset "nbase-linux.tar.gz"
          --checksums "${RV_SUMS_FILE}"
          --verify-file "${RV_ASSET_FILE}"
          --dump-status
  RESULT_VARIABLE RC_RV_BAD
  OUTPUT_VARIABLE OUT_RV_BAD
  ERROR_VARIABLE ERR_RV_BAD
)
file(REMOVE_RECURSE "${RV_DIR}")
if(NOT RC_RV_BAD EQUAL 0 OR NOT OUT_RV_BAD MATCHES "\"status\":\"mismatch\"")
  message(FATAL_ERROR "Expected status=mismatch for tampered file (${RC_RV_BAD}): ${OUT_RV_BAD} ${ERR_RV_BAD}")
endif()

execute_process(
  COMMAND "${PROG}" --asset "../evil"
  RESULT_VARIABLE RC_BAD_ASSET
  ERROR_VARIABLE ERR_BAD_ASSET
)
if(RC_BAD_ASSET EQUAL 0 OR NOT ERR_BAD_ASSET MATCHES "Invalid --asset name")
  message(FATAL_ERROR "Expected invalid --asset rejection: ${RC_BAD_ASSET} ${ERR_BAD_ASSET}")
endif()
