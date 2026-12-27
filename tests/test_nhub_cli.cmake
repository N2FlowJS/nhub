if(NOT DEFINED PROG)
  message(FATAL_ERROR "PROG not defined")
endif()

execute_process(COMMAND "${PROG}" --version RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "nhub-cli 0\\.1\\.0")
  message(FATAL_ERROR "nhub-cli --version failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" list RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "N2FlowJS/nbase" OR NOT out MATCHES "N2FlowJS/nflow")
  message(FATAL_ERROR "nhub-cli list failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" info nbase RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "default_port=1307")
  message(FATAL_ERROR "nhub-cli info nbase failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" cmp 1.35.51 v1.35.52 RESULT_VARIABLE rc OUTPUT_VARIABLE out)
string(STRIP "${out}" out_stripped)
if(NOT rc EQUAL 0 OR NOT out_stripped STREQUAL "-1")
  message(FATAL_ERROR "nhub-cli cmp failed: ${rc} '${out_stripped}'")
endif()

execute_process(COMMAND "${PROG}" release-urls nflow v2.4.34 nflow-v2.4.34.zip RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "https://github.com/N2FlowJS/nflow/releases/download/v2.4.34/SHA256SUMS.txt")
  message(FATAL_ERROR "nhub-cli release-urls failed: ${rc} ${out}")
endif()

set(sample_file "${CMAKE_CURRENT_BINARY_DIR}/nhub_smoke_sample.txt")
set(sums_file "${CMAKE_CURRENT_BINARY_DIR}/SHA256SUMS.txt")
file(WRITE "${sample_file}" "abc")
file(WRITE "${sums_file}" "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  nhub_smoke_sample.txt\n")

execute_process(COMMAND "${PROG}" sha256 "${sample_file}" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "^ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
  message(FATAL_ERROR "nhub-cli sha256 failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" verify "${sample_file}" "${sums_file}" RESULT_VARIABLE rc OUTPUT_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT out MATCHES "OK:")
  message(FATAL_ERROR "nhub-cli verify SHA256SUMS.txt failed: ${rc} ${out}")
endif()

execute_process(COMMAND "${PROG}" verify "${sample_file}" "0000000000000000000000000000000000000000000000000000000000000000" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  message(FATAL_ERROR "nhub-cli verify should fail on mismatched hash")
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

file(REMOVE "${sample_file}" "${sums_file}")
