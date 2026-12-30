if(NOT DEFINED PROG)
  message(FATAL_ERROR "PROG not defined")
endif()

execute_process(COMMAND "${PROG}" --version RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "nhub-cli [0-9]+\\.[0-9]+\\.[0-9]+")
  message(FATAL_ERROR "nhub-cli --version failed: ${rc} ${out}")
endif()
if(DEFINED SRC_DIR AND EXISTS "${SRC_DIR}/project.conf")
  file(STRINGS "${SRC_DIR}/project.conf" conf_lines REGEX "^VERSION=")
  if(NOT conf_lines MATCHES "^VERSION=(.+)$")
    message(FATAL_ERROR "project.conf missing VERSION=")
  endif()
  set(conf_ver "${CMAKE_MATCH_1}")
  string(STRIP "${out}" out_stripped)
  if(NOT out_stripped STREQUAL "nhub-cli ${conf_ver}")
    message(FATAL_ERROR "nhub-cli --version mismatch vs project.conf: got '${out_stripped}', expected 'nhub-cli ${conf_ver}'")
  endif()
endif()

execute_process(COMMAND "${PROG}" list RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "N2FlowJS/nbase" OR NOT out MATCHES "N2FlowJS/nflow")
  message(FATAL_ERROR "nhub-cli list failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" list --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"id\":\"nbase\""
   OR NOT out MATCHES "\"repo\":\"N2FlowJS/nbase\""
   OR NOT out MATCHES "\"default_port\":1307"
   OR NOT out MATCHES "\"repo\":\"N2FlowJS/nflow\"")
  message(FATAL_ERROR "nhub-cli list --json failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON list_len ERROR_VARIABLE json_err LENGTH "${out}")
  string(JSON list_0_id ERROR_VARIABLE json_err2 GET "${out}" 0 id)
  string(JSON list_0_repo ERROR_VARIABLE json_err3 GET "${out}" 0 repo)
  string(JSON list_0_port ERROR_VARIABLE json_err4 GET "${out}" 0 default_port)
  string(JSON list_0_sum ERROR_VARIABLE json_err5 GET "${out}" 0 summary)
  if(json_err OR json_err2 OR json_err3 OR json_err4 OR json_err5
     OR list_len EQUAL 0 OR list_0_id STREQUAL "" OR list_0_repo STREQUAL ""
     OR list_0_port EQUAL 0 OR list_0_sum STREQUAL "")
    message(FATAL_ERROR "nhub-cli list --json produced invalid JSON: ${json_err} ${json_err2} ${json_err3} ${json_err4} ${json_err5} ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" list --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli list should reject invalid trailing flag")
endif()

execute_process(COMMAND "${PROG}" info nbase RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "default_port=1307")
  message(FATAL_ERROR "nhub-cli info nbase failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" info nbase --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"id\":\"nbase\""
   OR NOT out MATCHES "\"repo\":\"N2FlowJS/nbase\""
   OR NOT out MATCHES "\"default_port\":1307"
   OR NOT out MATCHES "\"summary\":\"")
  message(FATAL_ERROR "nhub-cli info nbase --json failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON info_id ERROR_VARIABLE json_err GET "${out}" id)
  string(JSON info_repo ERROR_VARIABLE json_err2 GET "${out}" repo)
  string(JSON info_port ERROR_VARIABLE json_err3 GET "${out}" default_port)
  string(JSON info_sum ERROR_VARIABLE json_err4 GET "${out}" summary)
  if(json_err OR json_err2 OR json_err3 OR json_err4
     OR NOT info_id STREQUAL "nbase"
     OR NOT info_repo STREQUAL "N2FlowJS/nbase"
     OR NOT info_port EQUAL 1307
     OR info_sum STREQUAL "")
    message(FATAL_ERROR "nhub-cli info --json produced invalid JSON: ${json_err} ${json_err2} ${json_err3} ${json_err4} ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" info nbase --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli info should reject invalid trailing flag")
endif()

execute_process(COMMAND "${PROG}" cmp 1.35.51 v1.35.52 RESULT_VARIABLE rc OUTPUT_VARIABLE out)
string(STRIP "${out}" out_stripped)
if(NOT rc EQUAL 0 OR NOT out_stripped STREQUAL "-1")
  message(FATAL_ERROR "nhub-cli cmp failed: ${rc} '${out_stripped}'")
endif()

execute_process(COMMAND "${PROG}" cmp 1.0.0-alpha.1 1.0.0-alpha.beta RESULT_VARIABLE rc OUTPUT_VARIABLE out)
string(STRIP "${out}" out_stripped)
if(NOT rc EQUAL 0 OR NOT out_stripped STREQUAL "-1")
  message(FATAL_ERROR "nhub-cli cmp prerelease failed: ${rc} '${out_stripped}'")
endif()

execute_process(COMMAND "${PROG}" cmp 1.0.0+build1 1.0.0+build2 RESULT_VARIABLE rc OUTPUT_VARIABLE out)
string(STRIP "${out}" out_stripped)
if(NOT rc EQUAL 0 OR NOT out_stripped STREQUAL "0")
  message(FATAL_ERROR "nhub-cli cmp +build metadata failed: ${rc} '${out_stripped}'")
endif()

execute_process(COMMAND "${PROG}" cmp v01.02.03 1.2.3 RESULT_VARIABLE rc OUTPUT_VARIABLE out)
string(STRIP "${out}" out_stripped)
if(NOT rc EQUAL 0 OR NOT out_stripped STREQUAL "0")
  message(FATAL_ERROR "nhub-cli cmp leading-zero failed: ${rc} '${out_stripped}'")
endif()

execute_process(COMMAND "${PROG}" cmp 1.35.51 v1.35.52 --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"a\":\"1\\.35\\.51\""
   OR NOT out MATCHES "\"b\":\"v1\\.35\\.52\""
   OR NOT out MATCHES "\"cmp\":-1"
   OR NOT out MATCHES "\"update_available\":true")
  message(FATAL_ERROR "nhub-cli cmp --json failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON cmp_a ERROR_VARIABLE json_err GET "${out}" a)
  string(JSON cmp_b ERROR_VARIABLE json_err2 GET "${out}" b)
  string(JSON cmp_val ERROR_VARIABLE json_err3 GET "${out}" cmp)
  string(JSON cmp_upd ERROR_VARIABLE json_err4 GET "${out}" update_available)
  if(json_err OR json_err2 OR json_err3 OR json_err4
     OR NOT cmp_a STREQUAL "1.35.51"
     OR NOT cmp_b STREQUAL "v1.35.52"
     OR NOT cmp_val EQUAL -1
     OR NOT cmp_upd STREQUAL "ON")
    message(FATAL_ERROR "nhub-cli cmp --json produced invalid JSON: ${json_err} ${json_err2} ${json_err3} ${json_err4} (cmp=${cmp_val} upd=${cmp_upd}) ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" cmp 1.35.52 v1.35.52 --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"cmp\":0" OR NOT out MATCHES "\"update_available\":false")
  message(FATAL_ERROR "nhub-cli cmp --json equal failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON cmp_val ERROR_VARIABLE json_err GET "${out}" cmp)
  string(JSON cmp_upd ERROR_VARIABLE json_err2 GET "${out}" update_available)
  if(json_err OR json_err2 OR NOT cmp_val EQUAL 0 OR NOT cmp_upd STREQUAL "OFF")
    message(FATAL_ERROR "nhub-cli cmp --json equal invalid JSON: ${json_err} ${json_err2} ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" cmp 2.0.0 1.9.9 --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"cmp\":1" OR NOT out MATCHES "\"update_available\":false")
  message(FATAL_ERROR "nhub-cli cmp --json newer failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON cmp_val ERROR_VARIABLE json_err GET "${out}" cmp)
  string(JSON cmp_upd ERROR_VARIABLE json_err2 GET "${out}" update_available)
  if(json_err OR json_err2 OR NOT cmp_val EQUAL 1 OR NOT cmp_upd STREQUAL "OFF")
    message(FATAL_ERROR "nhub-cli cmp --json newer invalid JSON: ${json_err} ${json_err2} ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" cmp 1.0.0 2.0.0 --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli cmp should reject invalid trailing flag")
endif()

execute_process(COMMAND "${PROG}" cmp 1.0.0 RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli cmp should fail with missing second argument")
endif()

execute_process(COMMAND "${PROG}" cmp 1.0.0abc 2.0.0 RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli cmp should reject trailing garbage in semver")
endif()

execute_process(COMMAND "${PROG}" cmp 1.0.0 1.2.3.4 RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli cmp should reject 4-part semver")
endif()

execute_process(COMMAND "${PROG}" --help RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "Usage:" OR NOT out MATCHES "nhub-cli install" OR NOT out MATCHES "nhub-cli self-update")
  message(FATAL_ERROR "nhub-cli --help failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "Usage:")
  message(FATAL_ERROR "nhub-cli no-args failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" unknown-subcmd RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli unknown subcommand should fail")
endif()

execute_process(COMMAND "${PROG}" release-urls nflow v2.4.34 nflow-v2.4.34.zip RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "https://github.com/N2FlowJS/nflow/releases/download/v2.4.34/SHA256SUMS.txt")
  message(FATAL_ERROR "nhub-cli release-urls failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" release-urls nbase v1.35.52-rc.1 nbase-1.35.52-rc.1-win64.zip RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "download/v1\\.35\\.52-rc\\.1/nbase-1\\.35\\.52-rc\\.1-win64\\.zip")
  message(FATAL_ERROR "nhub-cli prerelease release-urls failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" release-urls nbase ../bad nbase.zip RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli release-urls should reject traversal tag")
endif()

execute_process(COMMAND "${PROG}" release-urls ./evil v1.0.0 nbase.zip RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli release-urls should reject single-dot owner")
endif()

execute_process(COMMAND "${PROG}" release-urls org/. v1.0.0 nbase.zip RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli release-urls should reject single-dot repo")
endif()

execute_process(COMMAND "${PROG}" release-urls nbase . nbase.zip RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli release-urls should reject single-dot tag")
endif()

execute_process(COMMAND "${PROG}" release-urls nbase v1.0.0 . RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli release-urls should reject single-dot asset")
endif()

set(sample_file "${CMAKE_CURRENT_BINARY_DIR}/nhub_smoke_sample.txt")
set(sums_file "${CMAKE_CURRENT_BINARY_DIR}/SHA256SUMS.txt")
file(WRITE "${sample_file}" "abc")
file(WRITE "${sums_file}" "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  nhub_smoke_sample.txt\n")

execute_process(COMMAND "${PROG}" sha256 "${sample_file}" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "^ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
  message(FATAL_ERROR "nhub-cli sha256 failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" sha256 "${sample_file}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"file\":"
   OR NOT out MATCHES "\"sha256\":\"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\"")
  message(FATAL_ERROR "nhub-cli sha256 --json failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON sha_file ERROR_VARIABLE json_err GET "${out}" file)
  string(JSON sha_hex ERROR_VARIABLE json_err2 GET "${out}" sha256)
  if(json_err OR json_err2
     OR NOT sha_file STREQUAL "${sample_file}"
     OR NOT sha_hex STREQUAL "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
    message(FATAL_ERROR "nhub-cli sha256 --json invalid JSON: ${json_err} ${json_err2} ${out}")
  endif()
endif()
execute_process(COMMAND "${PROG}" sha256 "${sample_file}" --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli sha256 should reject invalid trailing flag")
endif()

execute_process(COMMAND "${PROG}" verify "${sample_file}" "${sums_file}" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "OK:")
  message(FATAL_ERROR "nhub-cli verify SHA256SUMS.txt failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" verify "${sample_file}" "${sums_file}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"expected_sha256\":\"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\""
   OR NOT out MATCHES "\"actual_sha256\":\"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\""
   OR NOT out MATCHES "\"status\":\"verified\"")
  message(FATAL_ERROR "nhub-cli verify --json failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON ver_file ERROR_VARIABLE json_err GET "${out}" file)
  string(JSON ver_exp ERROR_VARIABLE json_err2 GET "${out}" expected_sha256)
  string(JSON ver_act ERROR_VARIABLE json_err3 GET "${out}" actual_sha256)
  string(JSON ver_status ERROR_VARIABLE json_err4 GET "${out}" status)
  if(json_err OR json_err2 OR json_err3 OR json_err4
     OR NOT ver_file STREQUAL "${sample_file}"
     OR NOT ver_exp STREQUAL "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
     OR NOT ver_act STREQUAL "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
     OR NOT ver_status STREQUAL "verified")
    message(FATAL_ERROR "nhub-cli verify --json invalid JSON: ${json_err} ${json_err2} ${json_err3} ${json_err4} ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" verify "${sample_file}" "0000000000000000000000000000000000000000000000000000000000000000" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(rc EQUAL 0 OR NOT out MATCHES "\"status\":\"mismatch\"")
  message(FATAL_ERROR "nhub-cli verify --json should fail with status=mismatch (${rc}): ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON ver_mis_exp ERROR_VARIABLE json_err GET "${out}" expected_sha256)
  string(JSON ver_mis_act ERROR_VARIABLE json_err2 GET "${out}" actual_sha256)
  string(JSON ver_mis_status ERROR_VARIABLE json_err3 GET "${out}" status)
  if(json_err OR json_err2 OR json_err3
     OR NOT ver_mis_exp STREQUAL "0000000000000000000000000000000000000000000000000000000000000000"
     OR NOT ver_mis_act STREQUAL "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
     OR NOT ver_mis_status STREQUAL "mismatch")
    message(FATAL_ERROR "nhub-cli verify --json mismatch invalid JSON: ${json_err} ${json_err2} ${json_err3} ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" verify "${sample_file}" "${sums_file}" --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli verify should reject invalid trailing flag")
endif()

# JSON-escaping edge case: filename containing double quotes and spaces (POSIX)
if(NOT WIN32)
  set(quoted_file "${CMAKE_CURRENT_BINARY_DIR}/nhub \"quoted\" sample.txt")
  file(WRITE "${quoted_file}" "abc")
  execute_process(COMMAND "${PROG}" sha256 "${quoted_file}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
  if(NOT rc EQUAL 0
     OR NOT out MATCHES "\\\\\"quoted\\\\\""
     OR NOT out MATCHES "\"sha256\":\"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\"")
    file(REMOVE "${quoted_file}")
    message(FATAL_ERROR "nhub-cli sha256 --json quoted-file failed (${rc}): ${out}")
  endif()
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
    string(JSON qsha_file ERROR_VARIABLE json_err GET "${out}" file)
    string(JSON qsha_hex ERROR_VARIABLE json_err2 GET "${out}" sha256)
    if(json_err OR json_err2
       OR NOT qsha_file STREQUAL "${quoted_file}"
       OR NOT qsha_hex STREQUAL "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
      file(REMOVE "${quoted_file}")
      message(FATAL_ERROR "nhub-cli sha256 --json quoted-file invalid JSON: ${json_err} ${json_err2} ${out}")
    endif()
  endif()

  execute_process(COMMAND "${PROG}" verify "${quoted_file}" "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
  file(REMOVE "${quoted_file}")
  if(NOT rc EQUAL 0
     OR NOT out MATCHES "\\\\\"quoted\\\\\""
     OR NOT out MATCHES "\"status\":\"verified\"")
    message(FATAL_ERROR "nhub-cli verify --json quoted-file failed (${rc}): ${out}")
  endif()
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
    string(JSON qver_file ERROR_VARIABLE json_err GET "${out}" file)
    string(JSON qver_exp ERROR_VARIABLE json_err2 GET "${out}" expected_sha256)
    string(JSON qver_act ERROR_VARIABLE json_err3 GET "${out}" actual_sha256)
    string(JSON qver_status ERROR_VARIABLE json_err4 GET "${out}" status)
    if(json_err OR json_err2 OR json_err3 OR json_err4
       OR NOT qver_file STREQUAL "${quoted_file}"
       OR NOT qver_exp STREQUAL "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
       OR NOT qver_act STREQUAL "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
       OR NOT qver_status STREQUAL "verified")
      message(FATAL_ERROR "nhub-cli verify --json quoted-file invalid JSON: ${json_err} ${json_err2} ${json_err3} ${json_err4} ${out}")
    endif()
  endif()
endif()

# Verify mixed-case hex + CRLF comment + second-line '*./filename' lookup
file(WRITE "${sums_file}"
  "# generated by release pipeline\r\n"
  "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855  empty.txt\r\n"
  "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD *./nhub_smoke_sample.txt\r\n")
execute_process(COMMAND "${PROG}" verify "${sample_file}" "${sums_file}" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "OK:")
  message(FATAL_ERROR "nhub-cli verify multi-line *./ SHA256SUMS.txt failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" verify "${sample_file}" "BA7816bf8f01CFEA414140de5dae2223b00361a396177a9CB410FF61f20015ad" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "OK:")
  message(FATAL_ERROR "nhub-cli verify mixed-case inline hex failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" verify "nonexistent_nhub_sample.bin" "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli verify should fail on missing input file")
endif()

execute_process(COMMAND "${PROG}" verify "${sample_file}" "0000000000000000000000000000000000000000000000000000000000000000" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli verify should fail on mismatched hash")
endif()

file(WRITE "${sums_file}" "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  different_file.txt\n")
execute_process(COMMAND "${PROG}" verify "${sample_file}" "${sums_file}" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli verify should fail when asset name is missing from SHA256SUMS.txt")
endif()

# Verify trailing whitespace succeeds, while empty / comment-only SHA256SUMS.txt fails cleanly
file(WRITE "${sums_file}" "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  nhub_smoke_sample.txt   \t\r\n")
execute_process(COMMAND "${PROG}" verify "${sample_file}" "${sums_file}" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "OK:")
  message(FATAL_ERROR "nhub-cli verify trailing whitespace failed: ${rc} ${out}")
endif()

file(WRITE "${sums_file}" "")
execute_process(COMMAND "${PROG}" verify "${sample_file}" "${sums_file}" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli verify should fail on empty SHA256SUMS.txt")
endif()

file(WRITE "${sums_file}" "# checksums comment only\n\n")
execute_process(COMMAND "${PROG}" verify "${sample_file}" "${sums_file}" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli verify should fail on comment-only SHA256SUMS.txt")
endif()

if(DEFINED SRC_DIR)
  execute_process(COMMAND "${PROG}" registry "${SRC_DIR}/registry/apps.json" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
  if(NOT rc EQUAL 0 OR NOT out MATCHES "organization=N2FlowJS" OR NOT out MATCHES "linux=5  windows=5")
    message(FATAL_ERROR "nhub-cli registry failed: ${rc} ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" registry "missing_registry_xyz.json" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli registry should fail on missing file")
endif()

set(bad_reg_file "${CMAKE_CURRENT_BINARY_DIR}/nhub_bad_registry.json")
file(WRITE "${bad_reg_file}" "{\"organization\":\"N2FlowJS\",\"apps\":[{\"id\":\"x\",\"repo\":\"N2FlowJS/x\",\"default_port\":0}]}")
execute_process(COMMAND "${PROG}" registry "${bad_reg_file}" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  file(REMOVE "${bad_reg_file}")
  message(FATAL_ERROR "nhub-cli registry should fail on port=0")
endif()

file(WRITE "${bad_reg_file}" "{\"organization\":\"N2FlowJS\",\"apps\":[{\"id\":\"x\",\"repo\":\"../evil\",\"default_port\":8080}]}")
execute_process(COMMAND "${PROG}" registry "${bad_reg_file}" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  file(REMOVE "${bad_reg_file}")
  message(FATAL_ERROR "nhub-cli registry should fail on traversal repo")
endif()

file(WRITE "${bad_reg_file}" "{\"organization\":\"N2FlowJS\",\"apps\":[{\"id\":\"a\",\"repo\":\"N2FlowJS/a\",\"default_port\":8080},{\"id\":\"b\",\"repo\":\"N2FlowJS/b\",\"default_port\":8080}]}")
execute_process(COMMAND "${PROG}" registry "${bad_reg_file}" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  file(REMOVE "${bad_reg_file}")
  message(FATAL_ERROR "nhub-cli registry should fail on duplicate default_port")
endif()

file(WRITE "${bad_reg_file}" "")
execute_process(COMMAND "${PROG}" registry "${bad_reg_file}" RESULT_VARIABLE rc)
file(REMOVE "${bad_reg_file}")
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli registry should fail on empty file")
endif()

execute_process(COMMAND "${PROG}" check nbase 1.35.51 --latest v1.35.52 RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "update_available=true")
  message(FATAL_ERROR "nhub-cli check failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" check nbase v1.35.52-rc.1 --latest 1.35.52 RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "update_available=true")
  message(FATAL_ERROR "nhub-cli prerelease check failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" check nbase 1.35.52+dirty --latest v1.35.52 RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "update_available=false")
  message(FATAL_ERROR "nhub-cli +build check failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" check nbase 1.35.51 --latest v1.35.52 --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"app\":\"nbase\""
   OR NOT out MATCHES "\"repo\":\"N2FlowJS/nbase\""
   OR NOT out MATCHES "\"current\":\"1\\.35\\.51\""
   OR NOT out MATCHES "\"latest\":\"v1\\.35\\.52\""
   OR NOT out MATCHES "\"update_available\":true"
   OR NOT out MATCHES "\"cmp\":-1")
  message(FATAL_ERROR "nhub-cli check --json failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON chk_app ERROR_VARIABLE json_err GET "${out}" app)
  string(JSON chk_repo ERROR_VARIABLE json_err2 GET "${out}" repo)
  string(JSON chk_cur ERROR_VARIABLE json_err3 GET "${out}" current)
  string(JSON chk_lat ERROR_VARIABLE json_err4 GET "${out}" latest)
  string(JSON chk_upd ERROR_VARIABLE json_err5 GET "${out}" update_available)
  string(JSON chk_cmp ERROR_VARIABLE json_err6 GET "${out}" cmp)
  if(json_err OR json_err2 OR json_err3 OR json_err4 OR json_err5 OR json_err6
     OR NOT chk_app STREQUAL "nbase"
     OR NOT chk_repo STREQUAL "N2FlowJS/nbase"
     OR NOT chk_cur STREQUAL "1.35.51"
     OR NOT chk_lat STREQUAL "v1.35.52"
     OR NOT chk_upd STREQUAL "ON"
     OR NOT chk_cmp EQUAL -1)
    message(FATAL_ERROR "nhub-cli check --json produced invalid JSON: ${json_err} ${json_err2} ${json_err3} ${json_err4} ${json_err5} ${json_err6} (upd=${chk_upd} cmp=${chk_cmp}) ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" check nbase 1.35.52+dirty --latest v1.35.52 --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"update_available\":false"
   OR NOT out MATCHES "\"cmp\":0")
  message(FATAL_ERROR "nhub-cli check --json up-to-date failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" check nbase 1.0.0 --latest 2.0.0 --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli check should reject invalid trailing flag")
endif()

execute_process(COMMAND "${PROG}" check unknown 1.0.0 --latest 2.0.0 RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli check should fail for unknown app")
endif()

execute_process(COMMAND "${PROG}" check nbase not-a-semver --latest 2.0.0 RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli check should fail for invalid current semver")
endif()

execute_process(COMMAND "${PROG}" check nbase 1.0.0 --latest v RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli check should fail for invalid latest semver")
endif()

execute_process(COMMAND "${PROG}" check nbase 1abc --latest 2.0.0 RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli check should reject trailing junk in current semver")
endif()

execute_process(COMMAND "${PROG}" check nbase 1.0.0 --latest 2.0.0- RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli check should reject empty prerelease in latest semver")
endif()

if(DEFINED SRC_DIR)
  execute_process(COMMAND "${PROG}" status "${SRC_DIR}/registry/apps.json" "${CMAKE_CURRENT_BINARY_DIR}" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
  if(NOT rc EQUAL 0 OR NOT out MATCHES "nbase" OR NOT out MATCHES "installed=")
    message(FATAL_ERROR "nhub-cli status failed: ${rc} ${out}")
  endif()
  execute_process(COMMAND "${PROG}" status "${SRC_DIR}/registry/apps.json" "${CMAKE_CURRENT_BINARY_DIR}/missing_bin_dir_xyz" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
  if(NOT rc EQUAL 0 OR NOT out MATCHES "installed=0/")
    message(FATAL_ERROR "nhub-cli status with missing bin-dir failed: ${rc} ${out}")
  endif()

  set(mixed_dir "${CMAKE_CURRENT_BINARY_DIR}/nhub_mixed_bins")
  file(REMOVE_RECURSE "${mixed_dir}")
  if(WIN32)
    file(MAKE_DIRECTORY "${mixed_dir}/nbase-cli.exe")
    file(WRITE "${mixed_dir}/nbased.exe" "stub")
    file(WRITE "${mixed_dir}/nflowd.exe" "stub")
  else()
    file(MAKE_DIRECTORY "${mixed_dir}/nbase-cli")
    file(WRITE "${mixed_dir}/nbased" "stub")
    file(WRITE "${mixed_dir}/nflowd" "stub")
  endif()
  execute_process(COMMAND "${PROG}" status "${SRC_DIR}/registry/apps.json" "${mixed_dir}" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
  if(NOT rc EQUAL 0 OR NOT out MATCHES "nbase[ \t]+installed=1/5" OR NOT out MATCHES "nflow[ \t]+installed=1/4" OR NOT out MATCHES "dir=")
    file(REMOVE_RECURSE "${mixed_dir}")
    message(FATAL_ERROR "nhub-cli status mixed-dir failed (expected nbase=1/5, nflow=1/4, dir=): ${rc} ${out}")
  endif()
  execute_process(COMMAND "${PROG}" status "${SRC_DIR}/registry/apps.json" "${mixed_dir}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
  file(REMOVE_RECURSE "${mixed_dir}")
  if(NOT rc EQUAL 0
     OR NOT out MATCHES "\"organization\":\"N2FlowJS\""
     OR NOT out MATCHES "\"id\":\"nbase\",\"installed\":1,\"total\":5"
     OR NOT out MATCHES "\"id\":\"nflow\",\"installed\":1,\"total\":4")
    message(FATAL_ERROR "nhub-cli status --json mixed-dir failed: ${rc} ${out}")
  endif()
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
    string(JSON status_org ERROR_VARIABLE json_err GET "${out}" organization)
    string(JSON status_apps_len ERROR_VARIABLE json_err2 LENGTH "${out}" apps)
    if(json_err OR json_err2 OR NOT status_org STREQUAL "N2FlowJS" OR status_apps_len EQUAL 0)
      message(FATAL_ERROR "nhub-cli status --json produced invalid JSON: ${json_err} ${json_err2} ${out}")
    endif()
  endif()
  execute_process(COMMAND "${PROG}" status "${SRC_DIR}/registry/apps.json" "${CMAKE_CURRENT_BINARY_DIR}" --bad-flag RESULT_VARIABLE rc)
  if(rc EQUAL 0)
    message(FATAL_ERROR "nhub-cli status should reject invalid trailing flag")
  endif()
endif()

execute_process(COMMAND "${PROG}" status "missing_registry_xyz.json" "${CMAKE_CURRENT_BINARY_DIR}" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli status should fail on missing registry")
endif()

execute_process(COMMAND "${PROG}" status "only_one_arg.json" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli status should fail when bin-dir argument is missing")
endif()

execute_process(COMMAND "${PROG}" api-url nbase RESULT_VARIABLE rc OUTPUT_VARIABLE out)
string(STRIP "${out}" out_stripped)
if(NOT rc EQUAL 0 OR NOT out_stripped STREQUAL "https://api.github.com/repos/N2FlowJS/nbase/releases/latest")
  message(FATAL_ERROR "nhub-cli api-url latest failed: ${rc} ${out_stripped}")
endif()

execute_process(COMMAND "${PROG}" api-url nbase --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"repo\":\"N2FlowJS/nbase\""
   OR NOT out MATCHES "\"tag\":null"
   OR NOT out MATCHES "\"api_url\":\"https://api\\.github\\.com/repos/N2FlowJS/nbase/releases/latest\"")
  message(FATAL_ERROR "nhub-cli api-url latest --json failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON au_repo ERROR_VARIABLE json_err GET "${out}" repo)
  string(JSON au_tag_type ERROR_VARIABLE json_err2 TYPE "${out}" tag)
  string(JSON au_url ERROR_VARIABLE json_err3 GET "${out}" api_url)
  if(json_err OR json_err2 OR json_err3
     OR NOT au_repo STREQUAL "N2FlowJS/nbase"
     OR NOT au_tag_type STREQUAL "NULL"
     OR NOT au_url STREQUAL "https://api.github.com/repos/N2FlowJS/nbase/releases/latest")
    message(FATAL_ERROR "nhub-cli api-url latest --json invalid JSON: ${json_err} ${json_err2} ${json_err3} ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" api-url nflow v2.4.34 RESULT_VARIABLE rc OUTPUT_VARIABLE out)
string(STRIP "${out}" out_stripped)
if(NOT rc EQUAL 0 OR NOT out_stripped STREQUAL "https://api.github.com/repos/N2FlowJS/nflow/releases/tags/v2.4.34")
  message(FATAL_ERROR "nhub-cli api-url tag failed: ${rc} ${out_stripped}")
endif()

execute_process(COMMAND "${PROG}" api-url nflow v2.4.34 --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"repo\":\"N2FlowJS/nflow\""
   OR NOT out MATCHES "\"tag\":\"v2\\.4\\.34\""
   OR NOT out MATCHES "\"api_url\":\"https://api\\.github\\.com/repos/N2FlowJS/nflow/releases/tags/v2\\.4\\.34\"")
  message(FATAL_ERROR "nhub-cli api-url tag --json failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON au_repo ERROR_VARIABLE json_err GET "${out}" repo)
  string(JSON au_tag ERROR_VARIABLE json_err2 GET "${out}" tag)
  string(JSON au_url ERROR_VARIABLE json_err3 GET "${out}" api_url)
  if(json_err OR json_err2 OR json_err3
     OR NOT au_repo STREQUAL "N2FlowJS/nflow"
     OR NOT au_tag STREQUAL "v2.4.34"
     OR NOT au_url STREQUAL "https://api.github.com/repos/N2FlowJS/nflow/releases/tags/v2.4.34")
    message(FATAL_ERROR "nhub-cli api-url tag --json invalid JSON: ${json_err} ${json_err2} ${json_err3} ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" api-url nbase --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli api-url should reject invalid flag")
endif()

execute_process(COMMAND "${PROG}" api-url nflow v2.4.34 --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli api-url should reject invalid trailing flag")
endif()

execute_process(COMMAND "${PROG}" api-url ../bad RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli api-url should reject invalid repo")
endif()

set(rel_json_file "${CMAKE_CURRENT_BINARY_DIR}/nhub_sample_release.json")
file(WRITE "${rel_json_file}"
  "{\"tag_name\":\"v2.4.34\",\"draft\":false,\"prerelease\":false,"
  "\"html_url\":\"https://github.com/N2FlowJS/nflow/releases/tag/v2.4.34\","
  "\"assets\":[{\"name\":\"nflow-linux-x86_64.tar.gz\",\"size\":4096,"
  "\"browser_download_url\":\"https://github.com/N2FlowJS/nflow/releases/download/v2.4.34/nflow-linux-x86_64.tar.gz\"},"
  "{\"name\":\"SHA256SUMS.txt\",\"size\":96,"
  "\"browser_download_url\":\"https://github.com/N2FlowJS/nflow/releases/download/v2.4.34/SHA256SUMS.txt\"}]}")
execute_process(COMMAND "${PROG}" parse-release "${rel_json_file}" "nflow-linux-x86_64.tar.gz" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "tag=v2\\.4\\.34" OR NOT out MATCHES "asset_size=4096" OR NOT out MATCHES "checksums=https://github\\.com/N2FlowJS/nflow/releases/download/v2\\.4\\.34/SHA256SUMS\\.txt")
  file(REMOVE "${rel_json_file}")
  message(FATAL_ERROR "nhub-cli parse-release failed: ${rc} ${out}")
endif()
execute_process(COMMAND "${PROG}" parse-release "${rel_json_file}" "nflow-linux-x86_64.tar.gz" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"tag\":\"v2\\.4\\.34\""
   OR NOT out MATCHES "\"draft\":false"
   OR NOT out MATCHES "\"prerelease\":false"
   OR NOT out MATCHES "\"html_url\":\"https://github\\.com/N2FlowJS/nflow/releases/tag/v2\\.4\\.34\""
   OR NOT out MATCHES "\"download\":\"https://github\\.com/N2FlowJS/nflow/releases/download/v2\\.4\\.34/nflow-linux-x86_64\\.tar\\.gz\""
   OR NOT out MATCHES "\"checksums\":\"https://github\\.com/N2FlowJS/nflow/releases/download/v2\\.4\\.34/SHA256SUMS\\.txt\""
   OR NOT out MATCHES "\"asset_size\":4096")
  file(REMOVE "${rel_json_file}")
  message(FATAL_ERROR "nhub-cli parse-release --json failed: ${rc} ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON pr_tag ERROR_VARIABLE json_err GET "${out}" tag)
  string(JSON pr_size ERROR_VARIABLE json_err2 GET "${out}" asset_size)
  if(json_err OR json_err2 OR NOT pr_tag STREQUAL "v2.4.34" OR NOT pr_size EQUAL 4096)
    file(REMOVE "${rel_json_file}")
    message(FATAL_ERROR "nhub-cli parse-release --json produced invalid JSON: ${json_err} ${json_err2} ${out}")
  endif()
endif()
execute_process(COMMAND "${PROG}" parse-release "${rel_json_file}" "nflow-linux-x86_64.tar.gz" --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  file(REMOVE "${rel_json_file}")
  message(FATAL_ERROR "nhub-cli parse-release should reject invalid trailing flag")
endif()
execute_process(COMMAND "${PROG}" parse-release "${rel_json_file}" "missing-asset.zip" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  file(REMOVE "${rel_json_file}")
  message(FATAL_ERROR "nhub-cli parse-release should fail on missing asset")
endif()

# End-to-end inspect-release (api-url + parse-release + SHA256SUMS + file verification)
set(ir_asset "${CMAKE_CURRENT_BINARY_DIR}/nflow-linux-x86_64.tar.gz")
file(WRITE "${ir_asset}" "nhub-inspect-release-ok")
file(SHA256 "${ir_asset}" ir_hex)
set(ir_sums "${CMAKE_CURRENT_BINARY_DIR}/nhub_ir_SHA256SUMS.txt")
file(WRITE "${ir_sums}" "${ir_hex}  nflow-linux-x86_64.tar.gz\n")
execute_process(
  COMMAND "${PROG}" inspect-release nflow "${rel_json_file}" "nflow-linux-x86_64.tar.gz" "${ir_sums}" "${ir_asset}"
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err
)
if(NOT rc EQUAL 0 OR NOT out MATCHES "api_url=https://api\\.github\\.com/repos/N2FlowJS/nflow/releases/tags/v2\\.4\\.34"
   OR NOT out MATCHES "status=verified" OR NOT out MATCHES "expected_sha256=${ir_hex}")
  file(REMOVE "${rel_json_file}" "${ir_asset}" "${ir_sums}")
  message(FATAL_ERROR "nhub-cli inspect-release verify failed (${rc}): ${out} ${err}")
endif()

execute_process(
  COMMAND "${PROG}" inspect-release nflow "${rel_json_file}" "nflow-linux-x86_64.tar.gz" "${ir_sums}" "${ir_asset}" --json
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err
)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"repo\":\"N2FlowJS/nflow\""
   OR NOT out MATCHES "\"api_url\":\"https://api\\.github\\.com/repos/N2FlowJS/nflow/releases/tags/v2\\.4\\.34\""
   OR NOT out MATCHES "\"tag\":\"v2\\.4\\.34\""
   OR NOT out MATCHES "\"asset\":\"nflow-linux-x86_64\\.tar\\.gz\""
   OR NOT out MATCHES "\"asset_size\":4096"
   OR NOT out MATCHES "\"download\":\"https://github\\.com/N2FlowJS/nflow/releases/download/v2\\.4\\.34/nflow-linux-x86_64\\.tar\\.gz\""
   OR NOT out MATCHES "\"checksums\":\"https://github\\.com/N2FlowJS/nflow/releases/download/v2\\.4\\.34/SHA256SUMS\\.txt\""
   OR NOT out MATCHES "\"expected_sha256\":\"${ir_hex}\""
   OR NOT out MATCHES "\"actual_sha256\":\"${ir_hex}\""
   OR NOT out MATCHES "\"status\":\"verified\"")
  file(REMOVE "${rel_json_file}" "${ir_asset}" "${ir_sums}")
  message(FATAL_ERROR "nhub-cli inspect-release --json verify failed (${rc}): ${out} ${err}")
endif()

file(WRITE "${ir_asset}" "nhub-inspect-release-tampered")
execute_process(
  COMMAND "${PROG}" inspect-release nflow "${rel_json_file}" "nflow-linux-x86_64.tar.gz" "${ir_sums}" "${ir_asset}"
  RESULT_VARIABLE rc OUTPUT_VARIABLE out
)
if(rc EQUAL 0 OR NOT out MATCHES "status=mismatch")
  file(REMOVE "${rel_json_file}" "${ir_asset}" "${ir_sums}")
  message(FATAL_ERROR "nhub-cli inspect-release should fail with status=mismatch (${rc}): ${out}")
endif()

execute_process(
  COMMAND "${PROG}" inspect-release nflow "${rel_json_file}" "nflow-linux-x86_64.tar.gz" "${ir_sums}" "${ir_asset}" --json
  RESULT_VARIABLE rc OUTPUT_VARIABLE out
)
if(rc EQUAL 0 OR NOT out MATCHES "\"status\":\"mismatch\"" OR NOT out MATCHES "\"expected_sha256\":\"${ir_hex}\"")
  file(REMOVE "${rel_json_file}" "${ir_asset}" "${ir_sums}")
  message(FATAL_ERROR "nhub-cli inspect-release --json should fail with status=mismatch (${rc}): ${out}")
endif()

execute_process(
  COMMAND "${PROG}" inspect-release nflow "${rel_json_file}" "nflow-linux-x86_64.tar.gz" "${ir_sums}" "${ir_asset}" --bad-flag
  RESULT_VARIABLE rc
)
if(rc EQUAL 0)
  file(REMOVE "${rel_json_file}" "${ir_asset}" "${ir_sums}")
  message(FATAL_ERROR "nhub-cli inspect-release should reject invalid trailing flag")
endif()

execute_process(
  COMMAND "${PROG}" inspect-release ../evil "${rel_json_file}" "nflow-linux-x86_64.tar.gz" "${ir_sums}" "${ir_asset}"
  RESULT_VARIABLE rc
)
file(REMOVE "${rel_json_file}" "${ir_asset}" "${ir_sums}")
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli inspect-release should reject invalid repo")
endif()

# --json parity for registry and release-urls
execute_process(COMMAND "${PROG}" registry "${SRC_DIR}/registry/apps.json" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"organization\":\"N2FlowJS\"" OR NOT out MATCHES "\"id\":\"nbase\"")
  message(FATAL_ERROR "nhub-cli registry --json failed (${rc}): ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON reg_org ERROR_VARIABLE json_err GET "${out}" organization)
  string(JSON reg_cnt ERROR_VARIABLE json_err2 GET "${out}" app_count)
  if(json_err OR json_err2 OR NOT reg_org STREQUAL "N2FlowJS" OR reg_cnt LESS 1)
    message(FATAL_ERROR "nhub-cli registry --json invalid JSON: ${json_err} ${json_err2} ${out}")
  endif()
endif()
execute_process(COMMAND "${PROG}" registry "${SRC_DIR}/registry/apps.json" --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli registry should reject invalid trailing flag")
endif()

execute_process(COMMAND "${PROG}" release-urls nbase v1.2.3 nbase-linux.tar.gz --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"repo\":\"N2FlowJS/nbase\"" OR NOT out MATCHES "\"tag\":\"v1\\.2\\.3\"" OR NOT out MATCHES "\"checksums\":\"https://github\\.com/N2FlowJS/nbase/releases/download/v1\\.2\\.3/SHA256SUMS\\.txt\"")
  message(FATAL_ERROR "nhub-cli release-urls --json failed (${rc}): ${out}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON ru_repo ERROR_VARIABLE json_err GET "${out}" repo)
  string(JSON ru_tag ERROR_VARIABLE json_err2 GET "${out}" tag)
  if(json_err OR json_err2 OR NOT ru_repo STREQUAL "N2FlowJS/nbase" OR NOT ru_tag STREQUAL "v1.2.3")
    message(FATAL_ERROR "nhub-cli release-urls --json invalid JSON: ${json_err} ${json_err2} ${out}")
  endif()
endif()
execute_process(COMMAND "${PROG}" release-urls nbase v1.2.3 nbase-linux.tar.gz --bad-flag RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli release-urls should reject invalid trailing flag")
endif()

# Cross-platform CRLF *./ SHA256SUMS.txt + spaces (and quotes on POSIX) for inspect-release --json
set(crlf_dir "${CMAKE_CURRENT_BINARY_DIR}/nhub crlf test")
if(NOT WIN32)
  set(crlf_dir "${CMAKE_CURRENT_BINARY_DIR}/nhub \"crlf\" test")
endif()
file(REMOVE_RECURSE "${crlf_dir}")
file(MAKE_DIRECTORY "${crlf_dir}")
set(crlf_asset "${crlf_dir}/nflow-linux-x86_64.tar.gz")
set(crlf_sums "${crlf_dir}/SHA256SUMS.txt")
set(crlf_json "${crlf_dir}/release.json")
file(WRITE "${crlf_asset}" "crlf-inspect-payload")
file(SHA256 "${crlf_asset}" crlf_hex)
string(TOUPPER "${crlf_hex}" crlf_hex_upper)
file(WRITE "${crlf_sums}" "# comment line\r\n${crlf_hex_upper} *./nflow-linux-x86_64.tar.gz\r\n")
file(WRITE "${crlf_json}"
  "{\"tag_name\":\"v2.4.34\",\"draft\":false,\"prerelease\":false,"
  "\"html_url\":\"https://github.com/N2FlowJS/nflow/releases/tag/v2.4.34\","
  "\"assets\":[{\"name\":\"nflow-linux-x86_64.tar.gz\",\"size\":20,"
  "\"browser_download_url\":\"https://github.com/N2FlowJS/nflow/releases/download/v2.4.34/nflow-linux-x86_64.tar.gz\"},"
  "{\"name\":\"SHA256SUMS.txt\",\"size\":96,"
  "\"browser_download_url\":\"https://github.com/N2FlowJS/nflow/releases/download/v2.4.34/SHA256SUMS.txt\"}]}")
execute_process(
  COMMAND "${PROG}" inspect-release nflow "${crlf_json}" "nflow-linux-x86_64.tar.gz" "${crlf_sums}" "${crlf_asset}" --json
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err
)
file(REMOVE_RECURSE "${crlf_dir}")
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"status\":\"verified\"")
  message(FATAL_ERROR "nhub-cli inspect-release CRLF/spaced-path --json failed (${rc}): ${out} ${err}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON crlf_status ERROR_VARIABLE json_err GET "${out}" status)
  string(JSON crlf_tag ERROR_VARIABLE json_err2 GET "${out}" tag)
  if(json_err OR json_err2 OR NOT crlf_status STREQUAL "verified" OR NOT crlf_tag STREQUAL "v2.4.34")
    message(FATAL_ERROR "nhub-cli inspect-release CRLF --json invalid JSON: ${json_err} ${json_err2} ${out}")
  endif()
endif()

execute_process(COMMAND "${PROG}" sha256 "${SRC_DIR}" RESULT_VARIABLE dir_rc OUTPUT_VARIABLE dir_out ERROR_VARIABLE dir_err)
if(dir_rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli sha256 should reject directory paths: ${dir_out}")
endif()
execute_process(COMMAND "${PROG}" verify "${SRC_DIR}" "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" RESULT_VARIABLE dir_vrc)
if(dir_vrc EQUAL 0)
  message(FATAL_ERROR "nhub-cli verify should reject directory paths")
endif()
execute_process(COMMAND "${PROG}" registry "${SRC_DIR}/registry" RESULT_VARIABLE dir_rrc)
if(dir_rrc EQUAL 0)
  message(FATAL_ERROR "nhub-cli registry should reject directory paths")
endif()
execute_process(COMMAND "${PROG}" parse-release "${SRC_DIR}/registry" "a.zip" RESULT_VARIABLE dir_prc)
if(dir_prc EQUAL 0)
  message(FATAL_ERROR "nhub-cli parse-release should reject directory paths")
endif()
execute_process(COMMAND "${PROG}" verify "${sample_file}" "${SRC_DIR}/registry" RESULT_VARIABLE dir_src)
if(dir_src EQUAL 0)
  message(FATAL_ERROR "nhub-cli verify should reject directory checksums path")
endif()

# Custom --registry resolution across list, info, check, api-url, release-urls, and inspect-release
set(cust_dir "${CMAKE_CURRENT_BINARY_DIR}/nhub_custom_reg_test")
file(REMOVE_RECURSE "${cust_dir}")
file(MAKE_DIRECTORY "${cust_dir}")
set(cust_reg "${cust_dir}/apps.json")
set(cust_asset "${cust_dir}/nhub-0.2.0-linux.tar.gz")
set(cust_sums "${cust_dir}/SHA256SUMS.txt")
set(cust_rel "${cust_dir}/release.json")
file(WRITE "${cust_reg}"
  "{\"organization\":\"N2FlowJS\",\"apps\":[{\"id\":\"nhub\",\"repo\":\"N2FlowJS/nhub\",\"default_port\":9090,\"description\":\"Central updater & launcher\",\"binaries\":{\"linux\":[\"nhub-cli\"],\"windows\":[\"nhub-cli.exe\"]}}]}")
file(WRITE "${cust_asset}" "nhub-release-payload")
file(SHA256 "${cust_asset}" cust_hex)
file(WRITE "${cust_sums}" "${cust_hex}  nhub-0.2.0-linux.tar.gz\n")
file(WRITE "${cust_rel}"
  "{\"tag_name\":\"v0.2.0\",\"draft\":false,\"prerelease\":false,"
  "\"html_url\":\"https://github.com/N2FlowJS/nhub/releases/tag/v0.2.0\","
  "\"assets\":[{\"name\":\"nhub-0.2.0-linux.tar.gz\",\"size\":20,"
  "\"browser_download_url\":\"https://github.com/N2FlowJS/nhub/releases/download/v0.2.0/nhub-0.2.0-linux.tar.gz\"},"
  "{\"name\":\"SHA256SUMS.txt\",\"size\":90,"
  "\"browser_download_url\":\"https://github.com/N2FlowJS/nhub/releases/download/v0.2.0/SHA256SUMS.txt\"}]}")

execute_process(COMMAND "${PROG}" list --registry "${cust_reg}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"id\":\"nhub\"" OR NOT out MATCHES "\"default_port\":9090")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli list --registry failed (${rc}): ${out}")
endif()

execute_process(COMMAND "${PROG}" info nhub --registry "${cust_reg}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"repo\":\"N2FlowJS/nhub\"" OR NOT out MATCHES "\"Central updater & launcher\"")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli info --registry failed (${rc}): ${out}")
endif()

execute_process(COMMAND "${PROG}" check nhub 0.1.1 --latest v0.2.0 --registry "${cust_reg}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"repo\":\"N2FlowJS/nhub\"" OR NOT out MATCHES "\"update_available\":true")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli check --registry failed (${rc}): ${out}")
endif()

execute_process(COMMAND "${PROG}" api-url nhub v0.2.0 --registry "${cust_reg}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "https://api\\.github\\.com/repos/N2FlowJS/nhub/releases/tags/v0\\.2\\.0")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli api-url --registry failed (${rc}): ${out}")
endif()

execute_process(COMMAND "${PROG}" release-urls nhub v0.2.0 nhub-0.2.0-linux.tar.gz --registry "${cust_reg}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "https://github\\.com/N2FlowJS/nhub/releases/download/v0\\.2\\.0/nhub-0\\.2\\.0-linux\\.tar\\.gz")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli release-urls --registry failed (${rc}): ${out}")
endif()

execute_process(COMMAND "${PROG}" inspect-release nhub "${cust_rel}" "nhub-0.2.0-linux.tar.gz" "${cust_sums}" "${cust_asset}" --registry "${cust_reg}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"repo\":\"N2FlowJS/nhub\""
   OR NOT out MATCHES "\"file_size\":20"
   OR NOT out MATCHES "\"size_match\":true"
   OR NOT out MATCHES "\"status\":\"verified\"")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli inspect-release --registry failed (${rc}): ${out}")
endif()

execute_process(COMMAND "${PROG}" inspect-release nhub "${cust_rel}" "nhub-0.2.0-linux.tar.gz" "${cust_sums}" "${cust_asset}" --verify-size --registry "${cust_reg}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"size_match\":true" OR NOT out MATCHES "\"status\":\"verified\"")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli inspect-release --verify-size failed (${rc}): ${out}")
endif()

file(WRITE "${cust_asset}" "nhub-release-payload-extra")
file(SHA256 "${cust_asset}" cust_sz_hex)
file(WRITE "${cust_sums}" "${cust_sz_hex}  nhub-0.2.0-linux.tar.gz\n")
execute_process(COMMAND "${PROG}" inspect-release nhub "${cust_rel}" "nhub-0.2.0-linux.tar.gz" "${cust_sums}" "${cust_asset}" --verify-size --registry "${cust_reg}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(rc EQUAL 0 OR NOT out MATCHES "\"file_size\":26" OR NOT out MATCHES "\"size_match\":false" OR NOT out MATCHES "\"status\":\"size_mismatch\"")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli inspect-release --verify-size should fail on size mismatch (${rc}): ${out}")
endif()
file(WRITE "${cust_asset}" "nhub-release-payload")
file(SHA256 "${cust_asset}" cust_hex)
file(WRITE "${cust_sums}" "${cust_hex}  nhub-0.2.0-linux.tar.gz\n")

execute_process(COMMAND "${PROG}" inspect-release nhub "${cust_rel}" "${cust_sums}" "${cust_asset}" --auto-asset --registry "${cust_reg}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"asset\":\"nhub-0\\.2\\.0-linux\\.tar\\.gz\"" OR NOT out MATCHES "\"status\":\"verified\"")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli inspect-release --auto-asset failed (${rc}): ${out}")
endif()

execute_process(COMMAND "${PROG}" inspect-release nhub "${cust_rel}" "nhub-0.2.0-linux.tar.gz" "${cust_sums}" "${cust_asset}" --auto-asset RESULT_VARIABLE rc)
if(rc EQUAL 0)
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli inspect-release --auto-asset should reject 5 positional args")
endif()

file(SHA256 "${cust_asset}" cust_hex)
string(ASCII 239 187 191 utf8_bom)
file(WRITE "${cust_sums}" "${utf8_bom}SHA256 (nhub-0.2.0-linux.tar.gz) = ${cust_hex}\r\n")
execute_process(COMMAND "${PROG}" verify "${cust_asset}" "${cust_sums}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "\"status\":\"verified\"")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli verify UTF-8 BOM + BSD SHA256SUMS failed (${rc}): ${out}")
endif()

execute_process(COMMAND "${PROG}" info nhub --registry RESULT_VARIABLE rc)
if(rc EQUAL 0)
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "Expected missing --registry value rejection")
endif()
execute_process(COMMAND "${PROG}" check nhub 0.1.1 --latest v0.2.0 --registry "${cust_dir}/missing.json" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "Expected missing --registry file rejection")
endif()

execute_process(COMMAND "${PROG}" status "${cust_reg}" "${cust_dir}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"total_installed\":"
   OR NOT out MATCHES "\"total_running\":"
   OR NOT out MATCHES "\"default_port\":9090"
   OR NOT out MATCHES "\"running\":")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli status --json extended fields failed (${rc}): ${out}")
endif()

execute_process(COMMAND "${PROG}" status --registry "${cust_reg}" --bin-dir "${cust_dir}" --json RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0
   OR NOT out MATCHES "\"id\":\"nhub\""
   OR NOT out MATCHES "\"daemon_ready\":false"
   OR NOT out MATCHES "\"studio_ready\":false")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli status --registry --bin-dir failed (${rc}): ${out}")
endif()

# Verify daemon_bin / studio_bin detection and non-daemon exclusion in nhub-cli status --json
set(cli_roles_dir "${CMAKE_CURRENT_BINARY_DIR}/nhub_cli_roles_bins")
file(REMOVE_RECURSE "${cli_roles_dir}")
file(MAKE_DIRECTORY "${cli_roles_dir}")
if(WIN32)
  file(WRITE "${cli_roles_dir}/nbased.exe" "stub")
  file(WRITE "${cli_roles_dir}/nbase-studio.exe" "stub")
  file(WRITE "${cli_roles_dir}/nflow-cli.exe" "stub")
else()
  file(WRITE "${cli_roles_dir}/nbased" "stub")
  file(WRITE "${cli_roles_dir}/nbase-studio" "stub")
  file(WRITE "${cli_roles_dir}/nflow-cli" "stub")
endif()
execute_process(COMMAND "${PROG}" status --registry "${SRC_DIR}/registry/apps.json" --bin-dir "${cli_roles_dir}" --json RESULT_VARIABLE rc_roles OUTPUT_VARIABLE out_roles)
file(REMOVE_RECURSE "${cli_roles_dir}")
if(NOT rc_roles EQUAL 0)
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "nhub-cli status daemon/studio roles failed (${rc_roles}): ${out_roles}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON r_nb_dready GET "${out_roles}" apps 0 daemon_ready)
  string(JSON r_nb_dbin GET "${out_roles}" apps 0 daemon_bin)
  string(JSON r_nb_sready GET "${out_roles}" apps 0 studio_ready)
  string(JSON r_nb_sbin GET "${out_roles}" apps 0 studio_bin)
  string(JSON r_nb_inst0 GET "${out_roles}" apps 0 installed_list 0)
  string(JSON r_nf_dready GET "${out_roles}" apps 1 daemon_ready)
  string(JSON r_nf_dbin GET "${out_roles}" apps 1 daemon_bin)
  string(JSON r_nf_miss0 GET "${out_roles}" apps 1 missing_list 0)
  if(NOT r_nb_dready OR NOT r_nb_sready OR r_nf_dready OR
     NOT r_nb_dbin MATCHES "^nbased(\\.exe)?$" OR
     NOT r_nb_sbin MATCHES "^nbase-studio(\\.exe)?$" OR
     NOT r_nb_inst0 MATCHES "^nbased(\\.exe)?$" OR
     NOT r_nf_miss0 MATCHES "^nflowd(\\.exe)?$" OR
     NOT r_nf_dbin STREQUAL "")
    file(REMOVE_RECURSE "${cust_dir}")
    message(FATAL_ERROR "Unexpected nhub-cli status role JSON: ${out_roles}")
  endif()
endif()

# Verify per-app isolated prefix auto-discovery when --bin-dir is omitted
if(NHUB_CLI_PY3 AND NOT WIN32)
  set(cli_pfx_home "${CMAKE_CURRENT_BINARY_DIR}/nhub_cli_pfx_home")
  file(REMOVE_RECURSE "${cli_pfx_home}")
  file(MAKE_DIRECTORY "${cli_pfx_home}/.local/share/nbase/bin" "${cli_pfx_home}/.local/share/nflow/bin")
  file(WRITE "${cli_pfx_home}/.local/share/nbase/bin/nbased" "stub")
  file(WRITE "${cli_pfx_home}/.local/share/nflow/bin/nflowd" "stub")
  file(WRITE "${cli_pfx_home}/.local/share/nflow/bin/nflow-studio" "stub")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "HOME=${cli_pfx_home}" "PATH=/nonexistent" "${PROG}" status --registry "${SRC_DIR}/registry/apps.json" --json
    RESULT_VARIABLE rc_cpfx
    OUTPUT_VARIABLE out_cpfx
    ERROR_VARIABLE err_cpfx
  )
  file(REMOVE_RECURSE "${cli_pfx_home}")
  if(NOT rc_cpfx EQUAL 0 OR NOT out_cpfx MATCHES "\"total_installed\":3")
    file(REMOVE_RECURSE "${cust_dir}")
    message(FATAL_ERROR "Expected per-app HOME prefix discovery in nhub-cli (${rc_cpfx}): ${out_cpfx} ${err_cpfx}")
  endif()

  # Verify PATH auto-discovery when --bin-dir is omitted and HOME has no per-app prefix
  set(cli_path_dir "${CMAKE_CURRENT_BINARY_DIR}/nhub_cli_path_bins")
  set(cli_empty_home "${CMAKE_CURRENT_BINARY_DIR}/nhub_cli_empty_home")
  file(REMOVE_RECURSE "${cli_path_dir}" "${cli_empty_home}")
  file(MAKE_DIRECTORY "${cli_path_dir}" "${cli_empty_home}")
  file(WRITE "${cli_path_dir}/nbased" "stub")
  file(WRITE "${cli_path_dir}/nflow-cli" "stub")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "HOME=${cli_empty_home}" "PATH=${cli_path_dir}" "${PROG}" status --registry "${SRC_DIR}/registry/apps.json" --json
    RESULT_VARIABLE rc_cpath
    OUTPUT_VARIABLE out_cpath
    ERROR_VARIABLE err_cpath
  )
  file(REMOVE_RECURSE "${cli_path_dir}" "${cli_empty_home}")
  if(NOT rc_cpath EQUAL 0 OR NOT out_cpath MATCHES "\"total_installed\":2" OR NOT out_cpath MATCHES "\"daemon_ready\":true")
    file(REMOVE_RECURSE "${cust_dir}")
    message(FATAL_ERROR "Expected PATH auto-discovery in nhub-cli (${rc_cpath}): ${out_cpath} ${err_cpath}")
  endif()
endif()

# Verify installed-prefix auto-discovery in nhub-cli status when --registry and --bin-dir are omitted
get_filename_component(CLI_PROG_NAME "${PROG}" NAME)
set(cli_inst_dir "${CMAKE_CURRENT_BINARY_DIR}/nhub_cli_inst_test")
file(REMOVE_RECURSE "${cli_inst_dir}")
file(MAKE_DIRECTORY "${cli_inst_dir}/bin" "${cli_inst_dir}/share/nhub" "${cli_inst_dir}/empty_cwd")
file(COPY "${PROG}" DESTINATION "${cli_inst_dir}/bin")
if(WIN32)
  file(WRITE "${cli_inst_dir}/bin/nbased.exe" "stub")
else()
  file(WRITE "${cli_inst_dir}/bin/nbased" "stub")
endif()
file(COPY_FILE "${SRC_DIR}/registry/apps.json" "${cli_inst_dir}/share/nhub/apps.json")
if(WIN32)
  execute_process(
    COMMAND "${cli_inst_dir}/bin/${CLI_PROG_NAME}" status --json
    WORKING_DIRECTORY "${cli_inst_dir}/empty_cwd"
    RESULT_VARIABLE rc_cinst
    OUTPUT_VARIABLE out_cinst
    ERROR_VARIABLE err_cinst
  )
else()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "HOME=${cli_inst_dir}/empty_cwd" "PATH=/nonexistent" "${cli_inst_dir}/bin/${CLI_PROG_NAME}" status --json
    WORKING_DIRECTORY "${cli_inst_dir}/empty_cwd"
    RESULT_VARIABLE rc_cinst
    OUTPUT_VARIABLE out_cinst
    ERROR_VARIABLE err_cinst
  )
endif()
file(REMOVE_RECURSE "${cli_inst_dir}")
if(NOT rc_cinst EQUAL 0 OR NOT out_cinst MATCHES "\"total_installed\":1" OR NOT out_cinst MATCHES "\"daemon_ready\":true" OR NOT out_cinst MATCHES "\"source\":")
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "Expected installed prefix auto-discovery in nhub-cli status (${rc_cinst}): ${out_cinst} ${err_cinst}")
endif()

execute_process(COMMAND "${PROG}" status --registry "${cust_reg}" --bin-dir RESULT_VARIABLE rc)
if(rc EQUAL 0)
  file(REMOVE_RECURSE "${cust_dir}")
  message(FATAL_ERROR "Expected missing --bin-dir value rejection in status")
endif()

find_program(NHUB_CLI_PY3 python3)
if(NHUB_CLI_PY3 AND NOT WIN32)
  set(cli_probe_reg "${CMAKE_CURRENT_BINARY_DIR}/nhub_cli_probe_apps.json")
  execute_process(
    COMMAND "${NHUB_CLI_PY3}" -c
      "import json,pathlib,socket,subprocess,sys; prog,reg=sys.argv[1],sys.argv[2]; s1=socket.socket(); s1.bind(('127.0.0.1',0)); s1.listen(1); p1=s1.getsockname()[1]; s2=socket.socket(); s2.bind(('127.0.0.1',0)); p2=s2.getsockname()[1]; s2.close(); pathlib.Path(reg).write_text(json.dumps({'organization':'N2FlowJS','apps':[{'id':'liveapp','repo':'N2FlowJS/nbase','default_port':p1},{'id':'downapp','repo':'N2FlowJS/nflow','default_port':p2}]})); r=subprocess.run([prog,'status','--registry',reg,'--bin-dir',str(pathlib.Path(reg).parent),'--json'],check=True,capture_output=True,text=True); s1.close(); sys.stdout.write(r.stdout)"
      "${PROG}" "${cli_probe_reg}"
    RESULT_VARIABLE rc_probe
    OUTPUT_VARIABLE out_probe
    ERROR_VARIABLE err_probe
  )
  file(REMOVE "${cli_probe_reg}")
  if(NOT rc_probe EQUAL 0)
    file(REMOVE_RECURSE "${cust_dir}")
    message(FATAL_ERROR "nhub-cli status live port probe failed (${rc_probe}): ${err_probe}")
  endif()
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
    string(JSON cli_tot_run GET "${out_probe}" total_running)
    string(JSON cli_live_run GET "${out_probe}" apps 0 running)
    string(JSON cli_down_run GET "${out_probe}" apps 1 running)
    if(NOT cli_tot_run EQUAL 1 OR NOT cli_live_run OR cli_down_run)
      file(REMOVE_RECURSE "${cust_dir}")
      message(FATAL_ERROR "Unexpected nhub-cli status port probe JSON: ${out_probe}")
    endif()
  endif()
endif()

file(REMOVE_RECURSE "${cust_dir}")

# release-assets plain, --json, and validation error checks
set(ra_json "${CMAKE_CURRENT_BINARY_DIR}/nhub_cli_release_assets.json")
set(ra_bad_json "${CMAKE_CURRENT_BINARY_DIR}/nhub_cli_release_assets_bad.json")
file(WRITE "${ra_json}"
  "{\"tag_name\":\"v4.0.0\",\"draft\":false,\"prerelease\":false,"
  "\"html_url\":\"https://github.com/N2FlowJS/nhub/releases/tag/v4.0.0\","
  "\"assets\":["
  "{\"name\":\"nhub-4.0.0-linux-x64.tar.gz\",\"size\":4096,\"browser_download_url\":\"https://github.com/N2FlowJS/nhub/releases/download/v4.0.0/nhub-4.0.0-linux-x64.tar.gz\"},"
  "{\"name\":\"SHA256SUMS.txt\",\"size\":120,\"browser_download_url\":\"https://github.com/N2FlowJS/nhub/releases/download/v4.0.0/SHA256SUMS.txt\"}"
  "]}\n")
file(WRITE "${ra_bad_json}"
  "{\"tag_name\":\"v4.0.0\",\"assets\":[{\"name\":\"bad.tar.gz\",\"size\":10,\"browser_download_url\":\"https://evil.example.com/bad.tar.gz\"}]}\n")

execute_process(COMMAND "${PROG}" release-assets "${ra_json}" RESULT_VARIABLE rc_ra OUTPUT_VARIABLE out_ra ERROR_VARIABLE err_ra)
if(NOT rc_ra EQUAL 0 OR NOT out_ra MATCHES "tag=v4\\.0\\.0" OR NOT out_ra MATCHES "assets=2" OR NOT out_ra MATCHES "nhub-4\\.0\\.0-linux-x64\\.tar\\.gz")
  file(REMOVE "${ra_json}" "${ra_bad_json}")
  message(FATAL_ERROR "nhub-cli release-assets plain failed (${rc_ra}): ${out_ra} ${err_ra}")
endif()

execute_process(COMMAND "${PROG}" release-assets "${ra_json}" --json RESULT_VARIABLE rc_raj OUTPUT_VARIABLE out_raj ERROR_VARIABLE err_raj)
if(NOT rc_raj EQUAL 0)
  file(REMOVE "${ra_json}" "${ra_bad_json}")
  message(FATAL_ERROR "nhub-cli release-assets --json failed (${rc_raj}): ${err_raj}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON ra_tag GET "${out_raj}" tag)
  string(JSON ra_cnt GET "${out_raj}" asset_count)
  string(JSON ra_n0 GET "${out_raj}" assets 0 name)
  string(JSON ra_s0 GET "${out_raj}" assets 0 size)
  string(JSON ra_u0 GET "${out_raj}" assets 0 download_url)
  if(NOT ra_tag STREQUAL "v4.0.0" OR NOT ra_cnt EQUAL 2 OR NOT ra_n0 STREQUAL "nhub-4.0.0-linux-x64.tar.gz" OR NOT ra_s0 EQUAL 4096 OR NOT ra_u0 STREQUAL "https://github.com/N2FlowJS/nhub/releases/download/v4.0.0/nhub-4.0.0-linux-x64.tar.gz")
    file(REMOVE "${ra_json}" "${ra_bad_json}")
    message(FATAL_ERROR "Unexpected release-assets --json: ${out_raj}")
  endif()
endif()

execute_process(COMMAND "${PROG}" release-assets "${ra_bad_json}" RESULT_VARIABLE rc_rabad)
if(rc_rabad EQUAL 0)
  file(REMOVE "${ra_json}" "${ra_bad_json}")
  message(FATAL_ERROR "Expected unsafe asset URL rejection in release-assets")
endif()
execute_process(COMMAND "${PROG}" release-assets "${ra_json}" --bad-flag RESULT_VARIABLE rc_rabf)
if(rc_rabf EQUAL 0)
  file(REMOVE "${ra_json}" "${ra_bad_json}")
  message(FATAL_ERROR "Expected unknown trailing flag rejection in release-assets")
endif()
file(REMOVE "${ra_json}" "${ra_bad_json}")

# Offline AV-safe nhub-cli install test (valid archive + SHA-256 verification + tampered checksum rejection)
set(inst_root "${CMAKE_CURRENT_BINARY_DIR}/nhub_cli_install_test")
file(REMOVE_RECURSE "${inst_root}")
file(MAKE_DIRECTORY "${inst_root}/stage/nbase-1.0.0/bin" "${inst_root}/prefix")
if(WIN32)
  set(inst_asset_name "nbase-1.0.0-win64.zip")
  file(WRITE "${inst_root}/stage/bin/nbased.exe" "stub-win-nbased")
  file(WRITE "${inst_root}/stage/bin/nbase-cli.exe" "stub-win-cli")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${inst_root}/${inst_asset_name}" --format=zip bin
    WORKING_DIRECTORY "${inst_root}/stage"
    RESULT_VARIABLE rc_tar
  )
else()
  set(inst_asset_name "nbase-1.0.0-Linux-x86_64.tar.gz")
  file(WRITE "${inst_root}/stage/nbase-1.0.0/bin/nbased" "stub-lin-nbased")
  file(WRITE "${inst_root}/stage/nbase-1.0.0/bin/nbase-cli" "stub-lin-cli")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar cfz "${inst_root}/${inst_asset_name}" nbase-1.0.0
    WORKING_DIRECTORY "${inst_root}/stage"
    RESULT_VARIABLE rc_tar
  )
endif()
if(NOT rc_tar EQUAL 0)
  file(REMOVE_RECURSE "${inst_root}")
  message(FATAL_ERROR "Failed to build test archive for nhub-cli install (${rc_tar})")
endif()
file(SHA256 "${inst_root}/${inst_asset_name}" inst_hex)
file(SIZE "${inst_root}/${inst_asset_name}" inst_size)
file(WRITE "${inst_root}/SHA256SUMS.txt" "${inst_hex}  ${inst_asset_name}\n")
file(WRITE "${inst_root}/SHA256SUMS_bad.txt" "0000000000000000000000000000000000000000000000000000000000000000  ${inst_asset_name}\n")
file(WRITE "${inst_root}/release.json"
  "{\"tag_name\":\"v1.0.0\",\"draft\":false,\"prerelease\":false,"
  "\"html_url\":\"https://github.com/N2FlowJS/nbase/releases/tag/v1.0.0\","
  "\"assets\":["
  "{\"name\":\"${inst_asset_name}\",\"size\":${inst_size},\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v1.0.0/${inst_asset_name}\"},"
  "{\"name\":\"SHA256SUMS.txt\",\"size\":96,\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v1.0.0/SHA256SUMS.txt\"}"
  "]}\n")

execute_process(
  COMMAND "${PROG}" install nbase
    --registry "${SRC_DIR}/registry/apps.json"
    --dir "${inst_root}/prefix"
    --release-json "${inst_root}/release.json"
    --checksums "${inst_root}/SHA256SUMS.txt"
    --archive "${inst_root}/${inst_asset_name}"
    --json
  RESULT_VARIABLE rc_inst
  OUTPUT_VARIABLE out_inst
  ERROR_VARIABLE err_inst
)
if(NOT rc_inst EQUAL 0 OR NOT out_inst MATCHES "\"status\":\"installed\"" OR NOT out_inst MATCHES "\"installed_bins\":2")
  file(REMOVE_RECURSE "${inst_root}")
  message(FATAL_ERROR "nhub-cli install offline test failed (${rc_inst}): ${out_inst} ${err_inst}")
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
  string(JSON inst_st GET "${out_inst}" status)
  string(JSON inst_tag GET "${out_inst}" tag)
  string(JSON inst_sha GET "${out_inst}" sha256)
  string(JSON inst_bins GET "${out_inst}" installed_bins)
  if(NOT inst_st STREQUAL "installed" OR NOT inst_tag STREQUAL "v1.0.0" OR NOT inst_sha STREQUAL "${inst_hex}" OR NOT inst_bins EQUAL 2)
    file(REMOVE_RECURSE "${inst_root}")
    message(FATAL_ERROR "Unexpected nhub-cli install --json output: ${out_inst}")
  endif()
endif()

# Tampered SHA256SUMS must fail before extraction
execute_process(
  COMMAND "${PROG}" install nbase
    --registry "${SRC_DIR}/registry/apps.json"
    --dir "${inst_root}/prefix_bad"
    --release-json "${inst_root}/release.json"
    --checksums "${inst_root}/SHA256SUMS_bad.txt"
    --archive "${inst_root}/${inst_asset_name}"
    --json
  RESULT_VARIABLE rc_inst_bad
  OUTPUT_VARIABLE out_inst_bad
)
if(rc_inst_bad EQUAL 0 OR NOT out_inst_bad MATCHES "\"status\":\"error\"" OR NOT out_inst_bad MATCHES "SHA-256")
  file(REMOVE_RECURSE "${inst_root}")
  message(FATAL_ERROR "nhub-cli install should reject SHA-256 mismatch (${rc_inst_bad}): ${out_inst_bad}")
endif()
file(REMOVE_RECURSE "${inst_root}")

# Offline AV-safe nhub-cli self-update tests (--check, up-to-date skip, full verified replacement, tampered checksum preservation)
set(su_root "${CMAKE_CURRENT_BINARY_DIR}/nhub_cli_self_update_test")
file(REMOVE_RECURSE "${su_root}")
file(MAKE_DIRECTORY "${su_root}/stage/nhub-9.9.9/bin" "${su_root}/prefix/bin")
if(WIN32)
  set(su_asset_name "nhub-9.9.9-windows-x64.zip")
  file(WRITE "${su_root}/prefix/bin/nhub-cli.exe" "old-nhub-cli")
  file(WRITE "${su_root}/stage/nhub-9.9.9/bin/nhub-cli.exe" "new-nhub-cli-9.9.9")
  file(WRITE "${su_root}/stage/nhub-9.9.9/bin/nhub-studio.exe" "new-nhub-studio-9.9.9")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${su_root}/${su_asset_name}" --format=zip nhub-9.9.9
    WORKING_DIRECTORY "${su_root}/stage"
    RESULT_VARIABLE rc_su_tar
  )
else()
  set(su_asset_name "nhub-9.9.9-Linux-x86_64.tar.gz")
  file(WRITE "${su_root}/prefix/bin/nhub-cli" "old-nhub-cli")
  file(WRITE "${su_root}/stage/nhub-9.9.9/bin/nhub-cli" "new-nhub-cli-9.9.9")
  file(WRITE "${su_root}/stage/nhub-9.9.9/bin/nhub-studio" "new-nhub-studio-9.9.9")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar cfz "${su_root}/${su_asset_name}" nhub-9.9.9
    WORKING_DIRECTORY "${su_root}/stage"
    RESULT_VARIABLE rc_su_tar
  )
endif()
if(NOT rc_su_tar EQUAL 0)
  file(REMOVE_RECURSE "${su_root}")
  message(FATAL_ERROR "Failed to build self-update archive (${rc_su_tar})")
endif()
file(SHA256 "${su_root}/${su_asset_name}" su_hex)
file(SIZE "${su_root}/${su_asset_name}" su_size)
file(WRITE "${su_root}/SHA256SUMS.txt" "${su_hex}  ${su_asset_name}\n")
file(WRITE "${su_root}/SHA256SUMS_bad.txt" "0000000000000000000000000000000000000000000000000000000000000000  ${su_asset_name}\n")
file(WRITE "${su_root}/release.json"
  "{\"tag_name\":\"v9.9.9\",\"draft\":false,\"prerelease\":false,"
  "\"html_url\":\"https://github.com/N2FlowJS/nhub/releases/tag/v9.9.9\","
  "\"assets\":["
  "{\"name\":\"${su_asset_name}\",\"size\":${su_size},\"browser_download_url\":\"https://github.com/N2FlowJS/nhub/releases/download/v9.9.9/${su_asset_name}\"},"
  "{\"name\":\"SHA256SUMS.txt\",\"size\":96,\"browser_download_url\":\"https://github.com/N2FlowJS/nhub/releases/download/v9.9.9/SHA256SUMS.txt\"}"
  "]}\n")

# 1. --check detects update without touching files
execute_process(
  COMMAND "${PROG}" self-update --check
    --current-version 0.1.2
    --dir "${su_root}/prefix"
    --release-json "${su_root}/release.json"
    --json
  RESULT_VARIABLE rc_su_chk
  OUTPUT_VARIABLE out_su_chk
)
if(NOT rc_su_chk EQUAL 0 OR NOT out_su_chk MATCHES "\"status\":\"update_available\"" OR NOT out_su_chk MATCHES "\"updated\":false")
  file(REMOVE_RECURSE "${su_root}")
  message(FATAL_ERROR "nhub-cli self-update --check failed (${rc_su_chk}): ${out_su_chk}")
endif()

# 2. Already on latest skips download/extract cleanly
execute_process(
  COMMAND "${PROG}" self-update
    --current-version 9.9.9
    --dir "${su_root}/prefix"
    --release-json "${su_root}/release.json"
    --json
  RESULT_VARIABLE rc_su_cur
  OUTPUT_VARIABLE out_su_cur
)
if(NOT rc_su_cur EQUAL 0 OR NOT out_su_cur MATCHES "\"status\":\"up_to_date\"" OR NOT out_su_cur MATCHES "\"updated\":false")
  file(REMOVE_RECURSE "${su_root}")
  message(FATAL_ERROR "nhub-cli self-update up-to-date check failed (${rc_su_cur}): ${out_su_cur}")
endif()

# 3. Bad SHA-256 fails without overwriting existing nhub-cli
execute_process(
  COMMAND "${PROG}" self-update
    --current-version 0.1.2
    --dir "${su_root}/prefix"
    --release-json "${su_root}/release.json"
    --checksums "${su_root}/SHA256SUMS_bad.txt"
    --archive "${su_root}/${su_asset_name}"
    --json
  RESULT_VARIABLE rc_su_bad
  OUTPUT_VARIABLE out_su_bad
)
if(rc_su_bad EQUAL 0 OR NOT out_su_bad MATCHES "\"status\":\"error\"" OR NOT out_su_bad MATCHES "SHA-256")
  file(REMOVE_RECURSE "${su_root}")
  message(FATAL_ERROR "nhub-cli self-update should reject tampered SHA-256 (${rc_su_bad}): ${out_su_bad}")
endif()

# 4. Valid SHA-256 replaces old binary and installs both nhub-cli & nhub-studio
execute_process(
  COMMAND "${PROG}" self-update
    --current-version 0.1.2
    --dir "${su_root}/prefix"
    --release-json "${su_root}/release.json"
    --checksums "${su_root}/SHA256SUMS.txt"
    --archive "${su_root}/${su_asset_name}"
    --json
  RESULT_VARIABLE rc_su_ok
  OUTPUT_VARIABLE out_su_ok
)
if(NOT rc_su_ok EQUAL 0 OR NOT out_su_ok MATCHES "\"status\":\"updated\"" OR NOT out_su_ok MATCHES "\"restart_required\":true" OR NOT out_su_ok MATCHES "\"installed_bins\":2")
  file(REMOVE_RECURSE "${su_root}")
  message(FATAL_ERROR "nhub-cli self-update failed (${rc_su_ok}): ${out_su_ok}")
endif()
if(WIN32)
  file(READ "${su_root}/prefix/bin/nhub-cli.exe" su_new_content)
else()
  file(READ "${su_root}/prefix/bin/nhub-cli" su_new_content)
endif()
if(NOT su_new_content STREQUAL "new-nhub-cli-9.9.9")
  file(REMOVE_RECURSE "${su_root}")
  message(FATAL_ERROR "nhub-cli self-update did not replace binary content: got '${su_new_content}'")
endif()

# 5. Archive missing expected binaries in bin/ fails safely AND restores prior binaries
file(MAKE_DIRECTORY "${su_root}/empty_pkg/docs")
file(WRITE "${su_root}/empty_pkg/docs/README.txt" "no binaries inside")
if(WIN32)
  set(bad_pkg_name "nhub-0.9.9-Windows-x64.zip")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${su_root}/${bad_pkg_name}" --format=zip docs WORKING_DIRECTORY "${su_root}/empty_pkg" RESULT_VARIABLE rc_btar)
else()
  set(bad_pkg_name "nhub-0.9.9-Linux-x86_64.tar.gz")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E tar czf "${su_root}/${bad_pkg_name}" docs WORKING_DIRECTORY "${su_root}/empty_pkg" RESULT_VARIABLE rc_btar)
endif()
if(NOT rc_btar EQUAL 0)
  file(REMOVE_RECURSE "${su_root}")
  message(FATAL_ERROR "failed to create missing-bin archive")
endif()
file(SHA256 "${su_root}/${bad_pkg_name}" bad_pkg_sha)
file(SIZE "${su_root}/${bad_pkg_name}" bad_pkg_size)
file(WRITE "${su_root}/release_nobin.json" "{\"tag_name\":\"v0.9.9\",\"assets\":[{\"name\":\"${bad_pkg_name}\",\"size\":${bad_pkg_size},\"browser_download_url\":\"https://github.com/N2FlowJS/nhub/releases/download/v0.9.9/${bad_pkg_name}\"}]}")
file(WRITE "${su_root}/SHA256SUMS_nobin.txt" "${bad_pkg_sha}  ${bad_pkg_name}\n")
execute_process(
  COMMAND "${PROG}" self-update
    --current-version 0.1.2
    --dir "${su_root}/prefix"
    --release-json "${su_root}/release_nobin.json"
    --checksums "${su_root}/SHA256SUMS_nobin.txt"
    --archive "${su_root}/${bad_pkg_name}"
    --json
  RESULT_VARIABLE rc_nobin
  OUTPUT_VARIABLE out_nobin
)
if(rc_nobin EQUAL 0 OR NOT out_nobin MATCHES "\"status\":\"error\"" OR NOT out_nobin MATCHES "missing expected binaries")
  file(REMOVE_RECURSE "${su_root}")
  message(FATAL_ERROR "nhub-cli self-update should fail when archive lacks bin/ executables (${rc_nobin}): ${out_nobin}")
endif()
if(WIN32)
  file(READ "${su_root}/prefix/bin/nhub-cli.exe" restored_content)
else()
  file(READ "${su_root}/prefix/bin/nhub-cli" restored_content)
endif()
if(NOT restored_content STREQUAL "new-nhub-cli-9.9.9")
  file(REMOVE_RECURSE "${su_root}")
  message(FATAL_ERROR "nhub-cli failed to restore backed-up binary on missing-bin archive: got '${restored_content}'")
endif()
file(REMOVE_RECURSE "${su_root}")

file(REMOVE "${sample_file}" "${sums_file}")
