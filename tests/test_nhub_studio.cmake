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
if(NOT OUT_RV_OK MATCHES "\"tag\":\"v1\\.2\\.3\"" OR NOT OUT_RV_OK MATCHES "\"status\":\"verified\"" OR NOT OUT_RV_OK MATCHES "\"asset_size\":11" OR NOT OUT_RV_OK MATCHES "\"install_percent\":[0-9]+")
  file(REMOVE_RECURSE "${RV_DIR}")
  message(FATAL_ERROR "Unexpected release verify JSON: ${OUT_RV_OK}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON rv_pct ERROR_VARIABLE rv_jerr0 GET "${OUT_RV_OK}" install_percent)
  string(JSON rv_tag ERROR_VARIABLE rv_jerr1 GET "${OUT_RV_OK}" release tag)
  string(JSON rv_st ERROR_VARIABLE rv_jerr2 GET "${OUT_RV_OK}" release status)
  string(JSON rv_dl ERROR_VARIABLE rv_jerr3 GET "${OUT_RV_OK}" release download_url)
  string(JSON rv_cs ERROR_VARIABLE rv_jerr4 GET "${OUT_RV_OK}" release checksums_url)
  string(JSON rv_al_vis ERROR_VARIABLE rv_jerr5 GET "${OUT_RV_OK}" release alert visible)
  string(JSON rv_al_tone ERROR_VARIABLE rv_jerr6 GET "${OUT_RV_OK}" release alert tone)
  string(JSON rv_al_title ERROR_VARIABLE rv_jerr7 GET "${OUT_RV_OK}" release alert title)
  if(rv_jerr0 OR rv_jerr1 OR rv_jerr2 OR rv_jerr3 OR rv_jerr4 OR rv_jerr5 OR rv_jerr6 OR rv_jerr7 OR
     rv_pct LESS 0 OR rv_pct GREATER 100 OR
     NOT rv_tag STREQUAL "v1.2.3" OR NOT rv_st STREQUAL "verified" OR
     NOT rv_dl STREQUAL "https://github.com/N2FlowJS/nbase/releases/download/v1.2.3/nbase-linux.tar.gz" OR
     NOT rv_cs STREQUAL "https://github.com/N2FlowJS/nbase/releases/download/v1.2.3/SHA256SUMS.txt" OR
     NOT rv_al_vis STREQUAL "ON" OR NOT rv_al_tone STREQUAL "ok" OR NOT rv_al_title STREQUAL "SHA-256 Verified")
    file(REMOVE_RECURSE "${RV_DIR}")
    message(FATAL_ERROR "Invalid release JSON fields: ${rv_jerr1} ${rv_jerr2} ${rv_jerr3} ${rv_jerr4} ${rv_jerr5} ${OUT_RV_OK}")
  endif()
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
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON mis_al_vis GET "${OUT_RV_BAD}" release alert visible)
  string(JSON mis_al_tone GET "${OUT_RV_BAD}" release alert tone)
  string(JSON mis_al_title GET "${OUT_RV_BAD}" release alert title)
  if(NOT mis_al_vis STREQUAL "ON" OR NOT mis_al_tone STREQUAL "err" OR NOT mis_al_title STREQUAL "SHA-256 Checksum Mismatch")
    message(FATAL_ERROR "Unexpected mismatch alert JSON: ${OUT_RV_BAD}")
  endif()
endif()

# Draft + prerelease flags, --verify-file without checksums (status=hashed), and error branches
set(RV_PRE_JSON "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_pre_release.json")
set(RV_PRE_FILE "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_pre_asset.bin")
file(WRITE "${RV_PRE_FILE}" "pre-asset-bytes")
file(WRITE "${RV_PRE_JSON}" "{\"tag_name\":\"v2.0.0-rc.1\",\"draft\":true,\"prerelease\":true,\"html_url\":\"https://github.com/N2FlowJS/nbase/releases/tag/v2.0.0-rc.1\",\"assets\":[{\"name\":\"nbase-linux.tar.gz\",\"size\":15,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v2.0.0-rc.1/nbase-linux.tar.gz\"}]}")

execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json"
          --release-json "${RV_PRE_JSON}"
          --asset "nbase-linux.tar.gz"
          --dump-status
  RESULT_VARIABLE RC_PRE
  OUTPUT_VARIABLE OUT_PRE
)
if(NOT RC_PRE EQUAL 0 OR NOT OUT_PRE MATCHES "\"draft\":true" OR NOT OUT_PRE MATCHES "\"prerelease\":true" OR NOT OUT_PRE MATCHES "\"status\":\"pending\"")
  file(REMOVE "${RV_PRE_JSON}" "${RV_PRE_FILE}")
  message(FATAL_ERROR "Expected draft/prerelease/pending JSON (${RC_PRE}): ${OUT_PRE}")
endif()

execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json"
          --verify-file "${RV_PRE_FILE}"
          --dump-status
  RESULT_VARIABLE RC_HASHED
  OUTPUT_VARIABLE OUT_HASHED
)
file(REMOVE "${RV_PRE_FILE}")
if(NOT RC_HASHED EQUAL 0 OR NOT OUT_HASHED MATCHES "\"status\":\"hashed\"" OR NOT OUT_HASHED MATCHES "\"actual_sha256\":\"[0-9a-f]+\"")
  file(REMOVE "${RV_PRE_JSON}")
  message(FATAL_ERROR "Expected status=hashed JSON (${RC_HASHED}): ${OUT_HASHED}")
endif()

execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json"
          --release-json "${RV_PRE_JSON}"
          --dump-status
  RESULT_VARIABLE RC_RERR
  OUTPUT_VARIABLE OUT_RERR
)
file(REMOVE "${RV_PRE_JSON}")
if(NOT RC_RERR EQUAL 0 OR NOT OUT_RERR MATCHES "\"status\":\"error\"" OR NOT OUT_RERR MATCHES "missing --asset for --release-json")
  message(FATAL_ERROR "Expected release error JSON (${RC_RERR}): ${OUT_RERR}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON err_al_tone GET "${OUT_RERR}" release alert tone)
  string(JSON err_al_title GET "${OUT_RERR}" release alert title)
  if(NOT err_al_tone STREQUAL "err" OR NOT err_al_title STREQUAL "Release Verification Error")
    message(FATAL_ERROR "Unexpected error alert JSON: ${OUT_RERR}")
  endif()
endif()

execute_process(
  COMMAND "${PROG}" --asset "../evil"
  RESULT_VARIABLE RC_BAD_ASSET
  ERROR_VARIABLE ERR_BAD_ASSET
)
if(RC_BAD_ASSET EQUAL 0 OR NOT ERR_BAD_ASSET MATCHES "Invalid --asset name")
  message(FATAL_ERROR "Expected invalid --asset rejection: ${RC_BAD_ASSET} ${ERR_BAD_ASSET}")
endif()

foreach(missing_flag --release-json --asset --checksums --verify-file)
  execute_process(COMMAND "${PROG}" "${missing_flag}" RESULT_VARIABLE RC_MF ERROR_VARIABLE ERR_MF)
  if(RC_MF EQUAL 0 OR NOT ERR_MF MATCHES "Missing value for ${missing_flag}")
    message(FATAL_ERROR "Expected missing value rejection for ${missing_flag}: ${RC_MF} ${ERR_MF}")
  endif()
endforeach()

foreach(empty_flag --release-json --checksums --verify-file)
  execute_process(COMMAND "${PROG}" "${empty_flag}" "" RESULT_VARIABLE RC_EF ERROR_VARIABLE ERR_EF)
  if(RC_EF EQUAL 0 OR NOT ERR_EF MATCHES "Empty ${empty_flag} is not allowed")
    message(FATAL_ERROR "Expected empty value rejection for ${empty_flag}: ${RC_EF} ${ERR_EF}")
  endif()
endforeach()

# Installed-prefix fallback discovery (../share/nhub/apps.json & sibling bins relative to executable dir)
get_filename_component(PROG_NAME "${PROG}" NAME)
set(INST_DIR "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_install_test")
file(REMOVE_RECURSE "${INST_DIR}")
file(MAKE_DIRECTORY "${INST_DIR}/bin" "${INST_DIR}/share/nhub" "${INST_DIR}/empty_cwd")
file(COPY "${PROG}" DESTINATION "${INST_DIR}/bin")
if(WIN32)
  file(WRITE "${INST_DIR}/bin/nbased.exe" "")
  file(WRITE "${INST_DIR}/bin/nflowd.exe" "")
else()
  file(WRITE "${INST_DIR}/bin/nbased" "")
  file(WRITE "${INST_DIR}/bin/nflowd" "")
endif()
file(COPY_FILE "${SRC_DIR}/registry/apps.json" "${INST_DIR}/share/nhub/apps.json")
if(WIN32)
  execute_process(
    COMMAND "${INST_DIR}/bin/${PROG_NAME}" --dump-status
    WORKING_DIRECTORY "${INST_DIR}/empty_cwd"
    RESULT_VARIABLE RC_INST
    OUTPUT_VARIABLE OUT_INST
    ERROR_VARIABLE ERR_INST
  )
else()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "HOME=${INST_DIR}/empty_cwd" "PATH=/nonexistent" "${INST_DIR}/bin/${PROG_NAME}" --dump-status
    WORKING_DIRECTORY "${INST_DIR}/empty_cwd"
    RESULT_VARIABLE RC_INST
    OUTPUT_VARIABLE OUT_INST
    ERROR_VARIABLE ERR_INST
  )
endif()
file(REMOVE_RECURSE "${INST_DIR}")
if(NOT RC_INST EQUAL 0 OR NOT OUT_INST MATCHES "share/nhub/apps\\.json" OR NOT OUT_INST MATCHES "\"total_installed\":2" OR NOT OUT_INST MATCHES "\"install_percent\":[1-9][0-9]*")
  message(FATAL_ERROR "Expected installed share/nhub/apps.json, bin_dir discovery, and per-app install_percent (${RC_INST}): ${OUT_INST} ${ERR_INST}")
endif()

# Missing file error branches for --release-json, --checksums, and --verify-file
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --release-json "${CMAKE_CURRENT_BINARY_DIR}/missing_rel.json" --asset "a.zip" --dump-status
  RESULT_VARIABLE RC_MREL OUTPUT_VARIABLE OUT_MREL
)
if(NOT RC_MREL EQUAL 0 OR NOT OUT_MREL MATCHES "\"status\":\"error\"" OR NOT OUT_MREL MATCHES "failed to read release json")
  message(FATAL_ERROR "Expected failed to read release json: ${OUT_MREL}")
endif()
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --checksums "${CMAKE_CURRENT_BINARY_DIR}/missing_sums.txt" --asset "a.zip" --dump-status
  RESULT_VARIABLE RC_MSUM OUTPUT_VARIABLE OUT_MSUM
)
if(NOT RC_MSUM EQUAL 0 OR NOT OUT_MSUM MATCHES "\"status\":\"error\"" OR NOT OUT_MSUM MATCHES "failed to read checksums file")
  message(FATAL_ERROR "Expected failed to read checksums file: ${OUT_MSUM}")
endif()
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --verify-file "${CMAKE_CURRENT_BINARY_DIR}/missing_bin.tar.gz" --dump-status
  RESULT_VARIABLE RC_MVF OUTPUT_VARIABLE OUT_MVF
)
if(NOT RC_MVF EQUAL 0 OR NOT OUT_MVF MATCHES "\"status\":\"error\"" OR NOT OUT_MVF MATCHES "failed to hash verify file")
  message(FATAL_ERROR "Expected failed to hash verify file: ${OUT_MVF}")
endif()
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --release-json "${SRC_DIR}/registry" --asset "a.zip" --dump-status
  RESULT_VARIABLE RC_DREL OUTPUT_VARIABLE OUT_DREL
)
if(NOT RC_DREL EQUAL 0 OR NOT OUT_DREL MATCHES "\"status\":\"error\"" OR NOT OUT_DREL MATCHES "failed to read release json")
  message(FATAL_ERROR "Expected directory rejection for --release-json: ${OUT_DREL}")
endif()
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --checksums "${SRC_DIR}/registry" --asset "a.zip" --dump-status
  RESULT_VARIABLE RC_DSUM OUTPUT_VARIABLE OUT_DSUM
)
if(NOT RC_DSUM EQUAL 0 OR NOT OUT_DSUM MATCHES "\"status\":\"error\"" OR NOT OUT_DSUM MATCHES "failed to read checksums file")
  message(FATAL_ERROR "Expected directory rejection for --checksums: ${OUT_DSUM}")
endif()

# Studio + daemon launcher discovery (studio_ready / studio_bin / daemon_ready / daemon_bin) & port_open JSON fields
set(LAUNCH_BIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_launch_bins")
file(REMOVE_RECURSE "${LAUNCH_BIN_DIR}")
file(MAKE_DIRECTORY "${LAUNCH_BIN_DIR}")
if(WIN32)
  file(WRITE "${LAUNCH_BIN_DIR}/nbased.exe" "")
  file(WRITE "${LAUNCH_BIN_DIR}/nbase-studio.exe" "")
  file(WRITE "${LAUNCH_BIN_DIR}/nflow-cli.exe" "")
else()
  file(WRITE "${LAUNCH_BIN_DIR}/nbased" "")
  file(WRITE "${LAUNCH_BIN_DIR}/nbase-studio" "")
  file(WRITE "${LAUNCH_BIN_DIR}/nflow-cli" "")
endif()
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --bin-dir "${LAUNCH_BIN_DIR}" --dump-status
  RESULT_VARIABLE RC_ST
  OUTPUT_VARIABLE OUT_ST
  ERROR_VARIABLE ERR_ST
)
file(REMOVE_RECURSE "${LAUNCH_BIN_DIR}")
if(NOT RC_ST EQUAL 0)
  message(FATAL_ERROR "nhub-studio studio_ready check failed (${RC_ST}): ${ERR_ST}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON st_nbase_ready GET "${OUT_ST}" apps 0 studio_ready)
  string(JSON st_nbase_bin GET "${OUT_ST}" apps 0 studio_bin)
  string(JSON st_nbase_dready GET "${OUT_ST}" apps 0 daemon_ready)
  string(JSON st_nbase_dbin GET "${OUT_ST}" apps 0 daemon_bin)
  string(JSON st_nflow_ready GET "${OUT_ST}" apps 1 studio_ready)
  string(JSON st_nflow_bin GET "${OUT_ST}" apps 1 studio_bin)
  string(JSON st_nflow_dready GET "${OUT_ST}" apps 1 daemon_ready)
  string(JSON st_nflow_dbin GET "${OUT_ST}" apps 1 daemon_bin)
  if(NOT st_nbase_ready OR NOT st_nbase_dready OR st_nflow_ready OR st_nflow_dready OR
     NOT st_nbase_bin MATCHES "^nbase-studio(\\.exe)?$" OR
     NOT st_nbase_dbin MATCHES "^nbased(\\.exe)?$" OR
     NOT st_nflow_bin STREQUAL "" OR NOT st_nflow_dbin STREQUAL "")
    message(FATAL_ERROR "Unexpected studio/daemon discovery JSON: ${OUT_ST}")
  endif()
endif()

# Live localhost port probe (port_open=true on listening socket, false on closed socket)
find_program(NHUB_PY3 python3)
if(NHUB_PY3 AND NOT WIN32)
  set(PROBE_REG_FILE "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_probe_apps.json")
  execute_process(
    COMMAND "${NHUB_PY3}" -c
      "import json,pathlib,socket,subprocess,sys; prog,reg=sys.argv[1],sys.argv[2]; s1=socket.socket(); s1.bind(('127.0.0.1',0)); s1.listen(1); p1=s1.getsockname()[1]; s2=socket.socket(); s2.bind(('127.0.0.1',0)); p2=s2.getsockname()[1]; s2.close(); pathlib.Path(reg).write_text(json.dumps({'organization':'N2FlowJS','apps':[{'id':'liveapp','repo':'N2FlowJS/nbase','default_port':p1},{'id':'downapp','repo':'N2FlowJS/nflow','default_port':p2}]})); r=subprocess.run([prog,'--registry',reg,'--dump-status'],check=True,capture_output=True,text=True); s1.close(); sys.stdout.write(r.stdout)"
      "${PROG}" "${PROBE_REG_FILE}"
    RESULT_VARIABLE RC_PROBE
    OUTPUT_VARIABLE OUT_PROBE
    ERROR_VARIABLE ERR_PROBE
  )
  file(REMOVE "${PROBE_REG_FILE}")
  if(NOT RC_PROBE EQUAL 0)
    message(FATAL_ERROR "nhub-studio port probe test failed (${RC_PROBE}): ${ERR_PROBE}")
  endif()
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
    string(JSON pr_total GET "${OUT_PROBE}" total_running)
    string(JSON pr_live GET "${OUT_PROBE}" apps 0 port_open)
    string(JSON pr_down GET "${OUT_PROBE}" apps 1 port_open)
    if(NOT pr_total EQUAL 1 OR NOT pr_live OR pr_down)
      message(FATAL_ERROR "Unexpected port probe JSON: ${OUT_PROBE}")
    endif()
  endif()

  # Per-app isolated HOME prefix auto-discovery when --bin-dir is omitted
  set(PFX_HOME "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_pfx_home")
  file(REMOVE_RECURSE "${PFX_HOME}")
  file(MAKE_DIRECTORY "${PFX_HOME}/.local/share/nbase/bin" "${PFX_HOME}/.local/share/nflow/bin")
  file(WRITE "${PFX_HOME}/.local/share/nbase/bin/nbased" "stub")
  file(WRITE "${PFX_HOME}/.local/share/nbase/bin/nbase-studio" "stub")
  file(WRITE "${PFX_HOME}/.local/share/nflow/bin/nflowd" "stub")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "HOME=${PFX_HOME}" "PATH=/nonexistent" "${PROG}" "${SRC_DIR}/registry/apps.json" --dump-status
    RESULT_VARIABLE RC_PFX
    OUTPUT_VARIABLE OUT_PFX
    ERROR_VARIABLE ERR_PFX
  )
  file(REMOVE_RECURSE "${PFX_HOME}")
  if(NOT RC_PFX EQUAL 0)
    message(FATAL_ERROR "nhub-studio per-app prefix discovery failed (${RC_PFX}): ${ERR_PFX}")
  endif()
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
    string(JSON pfx_tot GET "${OUT_PFX}" total_installed)
    string(JSON pfx_dir0 GET "${OUT_PFX}" apps 0 resolved_bin_dir)
    string(JSON pfx_dir1 GET "${OUT_PFX}" apps 1 resolved_bin_dir)
    if(NOT pfx_tot EQUAL 3 OR
       NOT pfx_dir0 MATCHES "nbase/bin$" OR
       NOT pfx_dir1 MATCHES "nflow/bin$")
      message(FATAL_ERROR "Unexpected per-app prefix discovery JSON: ${OUT_PFX}")
    endif()
  endif()

  # PATH auto-discovery fallback when --bin-dir is omitted and HOME has no per-app prefix
  set(PATH_BIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_path_bins")
  set(EMPTY_HOME "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_empty_home")
  file(REMOVE_RECURSE "${PATH_BIN_DIR}" "${EMPTY_HOME}")
  file(MAKE_DIRECTORY "${PATH_BIN_DIR}" "${EMPTY_HOME}")
  file(WRITE "${PATH_BIN_DIR}/nbased" "stub")
  file(WRITE "${PATH_BIN_DIR}/nflowd" "stub")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "HOME=${EMPTY_HOME}" "PATH=${PATH_BIN_DIR}" "${PROG}" "${SRC_DIR}/registry/apps.json" --dump-status
    RESULT_VARIABLE RC_PATH_P
    OUTPUT_VARIABLE OUT_PATH_P
    ERROR_VARIABLE ERR_PATH_P
  )
  file(REMOVE_RECURSE "${PATH_BIN_DIR}" "${EMPTY_HOME}")
  if(NOT RC_PATH_P EQUAL 0)
    message(FATAL_ERROR "nhub-studio PATH auto-discovery failed (${RC_PATH_P}): ${ERR_PATH_P}")
  endif()
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
    string(JSON path_tot GET "${OUT_PATH_P}" total_installed)
    string(JSON path_dir0 GET "${OUT_PATH_P}" apps 0 resolved_bin_dir)
    string(JSON path_dir1 GET "${OUT_PATH_P}" apps 1 resolved_bin_dir)
    string(JSON path_det0 GET "${OUT_PATH_P}" apps 0 detail)
    if(NOT path_tot EQUAL 2 OR
       NOT path_dir0 STREQUAL "${PATH_BIN_DIR}" OR
       NOT path_dir1 STREQUAL "${PATH_BIN_DIR}" OR
       NOT path_det0 MATCHES "\\[dir: " OR
       NOT path_det0 MATCHES "\\[ok: nbased\\]" OR
       NOT path_det0 MATCHES "\\[missing: ")
      message(FATAL_ERROR "Unexpected PATH auto-discovery JSON: ${OUT_PATH_P}")
    endif()
  endif()
endif()

# Verify-file without --asset infers basename and rejects directories cleanly
set(VF_SAMPLE "${CMAKE_CURRENT_BINARY_DIR}/nhub-sample-artifact.tar.gz")
set(VF_REL_JSON "${CMAKE_CURRENT_BINARY_DIR}/nhub-sample-release.json")
set(VF_SUMS "${CMAKE_CURRENT_BINARY_DIR}/nhub-sample-SHA256SUMS.txt")
set(VF_BAD_SUMS "${CMAKE_CURRENT_BINARY_DIR}/nhub-bad-SHA256SUMS.txt")
set(VF_DIR "${CMAKE_CURRENT_BINARY_DIR}/nhub_verify_dir_dummy")
file(WRITE "${VF_SAMPLE}" "nhub-studio-sha256-sample")
file(MAKE_DIRECTORY "${VF_DIR}")
file(SHA256 "${VF_SAMPLE}" VF_EXPECTED_HEX)
file(WRITE "${VF_REL_JSON}"
  "{\"tag_name\":\"v9.9.9\",\"draft\":false,\"prerelease\":false,"
  "\"html_url\":\"https://github.com/N2FlowJS/nhub/releases/tag/v9.9.9\","
  "\"assets\":[{\"name\":\"nhub-sample-artifact.tar.gz\",\"size\":25,"
  "\"browser_download_url\":\"https://github.com/N2FlowJS/nhub/releases/download/v9.9.9/nhub-sample-artifact.tar.gz\"}]}\n")
file(WRITE "${VF_SUMS}" "${VF_EXPECTED_HEX}  nhub-sample-artifact.tar.gz\n")
file(WRITE "${VF_BAD_SUMS}" "0000000000000000000000000000000000000000000000000000000000000000  nhub-sample-artifact.tar.gz\n")
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --bin-dir "${VF_DIR}" --verify-file "${VF_SAMPLE}" --dump-status
  RESULT_VARIABLE RC_VF
  OUTPUT_VARIABLE OUT_VF
  ERROR_VARIABLE ERR_VF
)
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --bin-dir "${VF_DIR}" --release-json "${VF_REL_JSON}" --verify-file "${VF_SAMPLE}" --dump-status
  RESULT_VARIABLE RC_VF_REL
  OUTPUT_VARIABLE OUT_VF_REL
  ERROR_VARIABLE ERR_VF_REL
)
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --bin-dir "${VF_DIR}" --checksums "${VF_SUMS}" --verify-file "${VF_SAMPLE}" --dump-status
  RESULT_VARIABLE RC_VF_OK
  OUTPUT_VARIABLE OUT_VF_OK
  ERROR_VARIABLE ERR_VF_OK
)
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --bin-dir "${VF_DIR}" --checksums "${VF_BAD_SUMS}" --verify-file "${VF_SAMPLE}" --dump-status
  RESULT_VARIABLE RC_VF_MIS
  OUTPUT_VARIABLE OUT_VF_MIS
  ERROR_VARIABLE ERR_VF_MIS
)
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --bin-dir "${VF_DIR}" --verify-file "${VF_DIR}" --dump-status
  RESULT_VARIABLE RC_VF_DIR
  OUTPUT_VARIABLE OUT_VF_DIR
  ERROR_VARIABLE ERR_VF_DIR
)
file(REMOVE "${VF_SAMPLE}" "${VF_REL_JSON}" "${VF_SUMS}" "${VF_BAD_SUMS}")
file(REMOVE_RECURSE "${VF_DIR}")
if(NOT RC_VF EQUAL 0 OR NOT RC_VF_REL EQUAL 0 OR NOT RC_VF_OK EQUAL 0 OR NOT RC_VF_MIS EQUAL 0 OR NOT RC_VF_DIR EQUAL 0)
  message(FATAL_ERROR "nhub-studio verify-file check failed (${RC_VF}/${RC_VF_REL}/${RC_VF_OK}/${RC_VF_MIS}/${RC_VF_DIR}): ${ERR_VF} ${ERR_VF_REL} ${ERR_VF_OK} ${ERR_VF_MIS} ${ERR_VF_DIR}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON vf_st GET "${OUT_VF}" release status)
  string(JSON vf_as GET "${OUT_VF}" release asset)
  string(JSON vf_act GET "${OUT_VF}" release actual_sha256)
  string(JSON vf_rel_tag GET "${OUT_VF_REL}" release tag)
  string(JSON vf_rel_sz GET "${OUT_VF_REL}" release asset_size)
  string(JSON vf_rel_fsz GET "${OUT_VF_REL}" release file_size)
  string(JSON vf_rel_sm GET "${OUT_VF_REL}" release size_match)
  string(JSON vf_rel_st GET "${OUT_VF_REL}" release status)
  string(JSON vf_ok_st GET "${OUT_VF_OK}" release status)
  string(JSON vf_ok_exp GET "${OUT_VF_OK}" release expected_sha256)
  string(JSON vf_mis_st GET "${OUT_VF_MIS}" release status)
  string(JSON vf_dir_st GET "${OUT_VF_DIR}" release status)
  if(NOT vf_st STREQUAL "hashed" OR
     NOT vf_as STREQUAL "nhub-sample-artifact.tar.gz" OR
     NOT vf_act STREQUAL "${VF_EXPECTED_HEX}" OR
     NOT vf_rel_tag STREQUAL "v9.9.9" OR
     NOT vf_rel_sz EQUAL 25 OR
     NOT vf_rel_fsz EQUAL 25 OR
     NOT vf_rel_sm STREQUAL "ON" OR
     NOT vf_rel_st STREQUAL "hashed" OR
     NOT vf_ok_st STREQUAL "verified" OR
     NOT vf_ok_exp STREQUAL "${VF_EXPECTED_HEX}" OR
     NOT vf_mis_st STREQUAL "mismatch" OR
     NOT vf_dir_st STREQUAL "error")
    message(FATAL_ERROR "Unexpected verify-file JSON (${OUT_VF} / ${OUT_VF_REL} / ${OUT_VF_OK} / ${OUT_VF_MIS} / ${OUT_VF_DIR})")
  endif()
endif()

# --auto-asset release asset inference (skipping SHA256SUMS, platform priority, fallback, empty-assets error)
set(AUTO_DIR "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_auto_asset_test")
file(REMOVE_RECURSE "${AUTO_DIR}")
file(MAKE_DIRECTORY "${AUTO_DIR}")
set(AUTO_JSON_PLAT "${AUTO_DIR}/release_plat.json")
set(AUTO_JSON_FALL "${AUTO_DIR}/release_fallback.json")
set(AUTO_JSON_SUMS_ONLY "${AUTO_DIR}/release_sums_only.json")
file(WRITE "${AUTO_JSON_PLAT}"
  "{\"tag_name\":\"v3.1.0\",\"draft\":false,\"prerelease\":false,"
  "\"html_url\":\"https://github.com/N2FlowJS/nbase/releases/tag/v3.1.0\","
  "\"assets\":["
  "{\"name\":\"SHA256SUMS.txt\",\"size\":128,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v3.1.0/SHA256SUMS.txt\"},"
  "{\"name\":\"nbase-v3.1.0-windows-x64-setup.exe\",\"size\":4096,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v3.1.0/nbase-v3.1.0-windows-x64-setup.exe\"},"
  "{\"name\":\"nbase-v3.1.0-linux-x64.tar.gz\",\"size\":2048,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v3.1.0/nbase-v3.1.0-linux-x64.tar.gz\"}"
  "]}\n")
file(WRITE "${AUTO_JSON_FALL}"
  "{\"tag_name\":\"v3.1.1\",\"draft\":false,\"prerelease\":false,"
  "\"html_url\":\"https://github.com/N2FlowJS/nbase/releases/tag/v3.1.1\","
  "\"assets\":["
  "{\"name\":\"SHA256SUMS.txt\",\"size\":64,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v3.1.1/SHA256SUMS.txt\"},"
  "{\"name\":\"custom-portable-archive.bin\",\"size\":512,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v3.1.1/custom-portable-archive.bin\"}"
  "]}\n")
file(WRITE "${AUTO_JSON_SUMS_ONLY}"
  "{\"tag_name\":\"v3.1.2\",\"draft\":false,\"prerelease\":false,"
  "\"html_url\":\"https://github.com/N2FlowJS/nbase/releases/tag/v3.1.2\","
  "\"assets\":["
  "{\"name\":\"SHA256SUMS.txt\",\"size\":64,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v3.1.2/SHA256SUMS.txt\"}"
  "]}\n")
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --release-json "${AUTO_JSON_PLAT}" --auto-asset --current-version 3.0.0 --dump-status
  RESULT_VARIABLE RC_AP
  OUTPUT_VARIABLE OUT_AP
  ERROR_VARIABLE ERR_AP
)
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --release-json "${AUTO_JSON_PLAT}" --auto-asset --current-version 3.1.0 --dump-status
  RESULT_VARIABLE RC_AP_CUR
  OUTPUT_VARIABLE OUT_AP_CUR
  ERROR_VARIABLE ERR_AP_CUR
)
foreach(bad_cur "not-semver" "")
  execute_process(
    COMMAND "${PROG}" --current-version "${bad_cur}"
    RESULT_VARIABLE RC_BCV
    ERROR_VARIABLE ERR_BCV
  )
  if(RC_BCV EQUAL 0 OR NOT ERR_BCV MATCHES "Invalid --current-version")
    message(FATAL_ERROR "Expected Invalid --current-version for '${bad_cur}': ${RC_BCV} ${ERR_BCV}")
  endif()
endforeach()
execute_process(
  COMMAND "${PROG}" --current-version
  RESULT_VARIABLE RC_MCV
  ERROR_VARIABLE ERR_MCV
)
if(RC_MCV EQUAL 0 OR NOT ERR_MCV MATCHES "Missing value for --current-version")
  message(FATAL_ERROR "Expected Missing value for --current-version: ${RC_MCV} ${ERR_MCV}")
endif()
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --release-json "${AUTO_JSON_FALL}" --auto-asset --dump-status
  RESULT_VARIABLE RC_AF
  OUTPUT_VARIABLE OUT_AF
  ERROR_VARIABLE ERR_AF
)
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --release-json "${AUTO_JSON_SUMS_ONLY}" --auto-asset --dump-status
  RESULT_VARIABLE RC_AS
  OUTPUT_VARIABLE OUT_AS
  ERROR_VARIABLE ERR_AS
)
file(REMOVE_RECURSE "${AUTO_DIR}")
if(NOT RC_AP EQUAL 0 OR NOT RC_AP_CUR EQUAL 0 OR NOT RC_AF EQUAL 0 OR NOT RC_AS EQUAL 0)
  message(FATAL_ERROR "nhub-studio --auto-asset check failed (${RC_AP}/${RC_AP_CUR}/${RC_AF}/${RC_AS}): ${ERR_AP} ${ERR_AP_CUR} ${ERR_AF} ${ERR_AS}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON ap_as GET "${OUT_AP}" release asset)
  string(JSON ap_cv GET "${OUT_AP}" release current_version)
  string(JSON ap_uc GET "${OUT_AP}" release update_checked)
  string(JSON ap_ua GET "${OUT_AP}" release update_available)
  string(JSON cur_uc GET "${OUT_AP_CUR}" release update_checked)
  string(JSON cur_ua GET "${OUT_AP_CUR}" release update_available)
  string(JSON ap_dl GET "${OUT_AP}" release download_url)
  string(JSON ap_cs GET "${OUT_AP}" release checksums_url)
  string(JSON ap_st GET "${OUT_AP}" release status)
  string(JSON ap_tn GET "${OUT_AP}" release tone)
  string(JSON ap_alen LENGTH "${OUT_AP}" release assets)
  string(JSON ap_a0 GET "${OUT_AP}" release assets 0 name)
  string(JSON ap_a0_sz GET "${OUT_AP}" release assets 0 size)
  string(JSON ap_a1 GET "${OUT_AP}" release assets 1 name)
  string(JSON ap_a1_dl GET "${OUT_AP}" release assets 1 download_url)
  string(JSON af_as GET "${OUT_AF}" release asset)
  string(JSON af_uc GET "${OUT_AF}" release update_checked)
  string(JSON af_ua GET "${OUT_AF}" release update_available)
  string(JSON af_st GET "${OUT_AF}" release status)
  string(JSON af_tn GET "${OUT_AF}" release tone)
  string(JSON af_alen LENGTH "${OUT_AF}" release assets)
  string(JSON as_st GET "${OUT_AS}" release status)
  string(JSON as_tn GET "${OUT_AS}" release tone)
  string(JSON as_er GET "${OUT_AS}" release error)
  string(JSON as_tag GET "${OUT_AS}" release tag)
  string(JSON as_dl GET "${OUT_AS}" release download_url)
  string(JSON as_sz GET "${OUT_AS}" release asset_size)
  string(JSON as_alen LENGTH "${OUT_AS}" release assets)
  if(WIN32)
    set(EXPECT_AP_ASSET "nbase-v3.1.0-windows-x64-setup.exe")
  else()
    set(EXPECT_AP_ASSET "nbase-v3.1.0-linux-x64.tar.gz")
  endif()
  if(NOT ap_as STREQUAL "${EXPECT_AP_ASSET}" OR
     NOT ap_cv STREQUAL "3.0.0" OR
     NOT ap_uc STREQUAL "ON" OR
     NOT ap_ua STREQUAL "ON" OR
     NOT cur_uc STREQUAL "ON" OR
     NOT cur_ua STREQUAL "OFF" OR
     NOT af_uc STREQUAL "OFF" OR
     NOT af_ua STREQUAL "OFF" OR
     NOT ap_dl STREQUAL "https://github.com/N2FlowJS/nbase/releases/download/v3.1.0/${EXPECT_AP_ASSET}" OR
     NOT ap_cs STREQUAL "https://github.com/N2FlowJS/nbase/releases/download/v3.1.0/SHA256SUMS.txt" OR
     NOT ap_st STREQUAL "pending" OR
     NOT ap_tn STREQUAL "neutral" OR
     NOT ap_alen EQUAL 2 OR
     NOT ap_a0 STREQUAL "nbase-v3.1.0-windows-x64-setup.exe" OR
     NOT ap_a0_sz EQUAL 4096 OR
     NOT ap_a1 STREQUAL "nbase-v3.1.0-linux-x64.tar.gz" OR
     NOT ap_a1_dl STREQUAL "https://github.com/N2FlowJS/nbase/releases/download/v3.1.0/nbase-v3.1.0-linux-x64.tar.gz" OR
     NOT af_as STREQUAL "custom-portable-archive.bin" OR
     NOT af_st STREQUAL "pending" OR
     NOT af_tn STREQUAL "neutral" OR
     NOT af_alen EQUAL 1 OR
     NOT as_st STREQUAL "error" OR
     NOT as_tn STREQUAL "err" OR
     NOT as_er STREQUAL "no downloadable asset found in release json" OR
     NOT as_tag STREQUAL "" OR
     NOT as_dl STREQUAL "" OR
     NOT as_sz EQUAL 0 OR
     NOT as_alen EQUAL 0)
    message(FATAL_ERROR "Unexpected --auto-asset JSON (${OUT_AP} / ${OUT_AF} / ${OUT_AS})")
  endif()
endif()

# Verify --current-version handles SemVer prerelease and build metadata
set(META_VER_JSON "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_semver_meta.json")
file(WRITE "${META_VER_JSON}" "{\"tag_name\":\"v3.1.0\",\"draft\":false,\"prerelease\":false,\"html_url\":\"https://github.com/N2FlowJS/nbase/releases/tag/v3.1.0\",\"assets\":[{\"name\":\"nbase-v3.1.0-linux-x64.tar.gz\",\"size\":2048,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v3.1.0/nbase-v3.1.0-linux-x64.tar.gz\"}]}")
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --release-json "${META_VER_JSON}" --auto-asset --current-version 3.1.0-rc.1 --dump-status
  RESULT_VARIABLE RC_PREREAL
  OUTPUT_VARIABLE OUT_PREREAL
)
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --release-json "${META_VER_JSON}" --auto-asset --current-version 3.1.0+build.5 --dump-status
  RESULT_VARIABLE RC_BUILDMETA
  OUTPUT_VARIABLE OUT_BUILDMETA
)
file(REMOVE "${META_VER_JSON}")
if(NOT RC_PREREAL EQUAL 0 OR NOT RC_BUILDMETA EQUAL 0)
  message(FATAL_ERROR "SemVer prerelease/build-metadata check failed (${RC_PREREAL}/${RC_BUILDMETA})")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON pr_uc GET "${OUT_PREREAL}" release update_checked)
  string(JSON pr_ua GET "${OUT_PREREAL}" release update_available)
  string(JSON bm_uc GET "${OUT_BUILDMETA}" release update_checked)
  string(JSON bm_ua GET "${OUT_BUILDMETA}" release update_available)
  if(NOT pr_uc STREQUAL "ON" OR NOT pr_ua STREQUAL "ON" OR NOT bm_uc STREQUAL "ON" OR NOT bm_ua STREQUAL "OFF")
    message(FATAL_ERROR "Unexpected prerelease/build-metadata SemVer result: ${OUT_PREREAL} / ${OUT_BUILDMETA}")
  endif()
endif()

# Verify prerelease metadata surfaces warning alert tone in --dump-status JSON
set(PRE_REL_JSON "${CMAKE_CURRENT_BINARY_DIR}/nhub_studio_prerelease.json")
file(WRITE "${PRE_REL_JSON}" "{\"tag_name\":\"v2.0.0-rc.1\",\"draft\":false,\"prerelease\":true,\"html_url\":\"https://github.com/N2FlowJS/nbase/releases/tag/v2.0.0-rc.1\",\"assets\":[{\"name\":\"nbase-v2.0.0-rc.1-linux-x64.tar.gz\",\"size\":1024,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v2.0.0-rc.1/nbase-v2.0.0-rc.1-linux-x64.tar.gz\"}]}")
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --release-json "${PRE_REL_JSON}" --auto-asset --dump-status
  RESULT_VARIABLE RC_PRE_ALERT
  OUTPUT_VARIABLE OUT_PRE_ALERT
)
file(REMOVE "${PRE_REL_JSON}")
if(NOT RC_PRE_ALERT EQUAL 0)
  message(FATAL_ERROR "nhub-studio prerelease alert check failed (${RC_PRE_ALERT})")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON pre_al_tone GET "${OUT_PRE_ALERT}" release alert tone)
  string(JSON pre_al_title GET "${OUT_PRE_ALERT}" release alert title)
  if(NOT pre_al_tone STREQUAL "warn" OR NOT pre_al_title STREQUAL "Prerelease Build Loaded")
    message(FATAL_ERROR "Unexpected prerelease alert JSON: ${OUT_PRE_ALERT}")
  endif()
endif()

# Verify --search <query> filtering in --dump-status JSON
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --search " nbase " --dump-status
  RESULT_VARIABLE RC_SRCH_HIT
  OUTPUT_VARIABLE OUT_SRCH_HIT
)
execute_process(
  COMMAND "${PROG}" "${SRC_DIR}/registry/apps.json" --search "no_such_app_xyz" --dump-status
  RESULT_VARIABLE RC_SRCH_MISS
  OUTPUT_VARIABLE OUT_SRCH_MISS
)
if(NOT RC_SRCH_HIT EQUAL 0 OR NOT RC_SRCH_MISS EQUAL 0)
  message(FATAL_ERROR "nhub-studio --search check failed (${RC_SRCH_HIT}/${RC_SRCH_MISS})")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON sh_q GET "${OUT_SRCH_HIT}" search)
  string(JSON sh_vis GET "${OUT_SRCH_HIT}" visible_apps)
  string(JSON sm_q GET "${OUT_SRCH_MISS}" search)
  string(JSON sm_vis GET "${OUT_SRCH_MISS}" visible_apps)
  if(NOT sh_q STREQUAL "nbase" OR NOT sh_vis EQUAL 1 OR
     NOT sm_q STREQUAL "no_such_app_xyz" OR NOT sm_vis EQUAL 0)
    message(FATAL_ERROR "Unexpected --search JSON: ${OUT_SRCH_HIT} / ${OUT_SRCH_MISS}")
  endif()
endif()
