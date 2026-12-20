# Problem reports (docs/report.md): what goes in, redaction, the .lur
# bundle, the proof of work and the upload over the updater's HTTP, and a
# QR code of the issue form's link. The game builds and the launcher link
# it.
add_library(gdl_report STATIC report.c report_gz.c report_inputs.c report_net.c report_qr.c sync_net.c third_party/qrcodegen.c)
target_include_directories(gdl_report PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_include_directories(gdl_report PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
target_link_libraries(gdl_report PUBLIC gdl_update)
if(MSVC)
  target_compile_definitions(gdl_report PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_options(gdl_report PRIVATE /W3)
else()
  target_compile_options(gdl_report PRIVATE -Wall -Wextra)
  set_source_files_properties(third_party/qrcodegen.c PROPERTIES COMPILE_OPTIONS "-w")
endif()

# Collection, redaction, packing (checked again by Python's gzip and
# json), the issue link and the proof of work; no network.
if(NOT NINTENDO_SWITCH)
  add_executable(test_report tests/test_report.c)
  target_link_libraries(test_report PRIVATE gdl_report)
  if(MSVC)
    target_compile_definitions(test_report PRIVATE _CRT_SECURE_NO_WARNINGS)
  endif()
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test_report_data")
  add_test(NAME report_core COMMAND test_report "${CMAKE_CURRENT_BINARY_DIR}/test_report_data")
  add_test(NAME report_bundle_py
    COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/scripts/check_lur.py"
            "${CMAKE_CURRENT_BINARY_DIR}/test_report_data/sample.lur")
  set_tests_properties(report_bundle_py PROPERTIES DEPENDS report_core PASS_REGULAR_EXPRESSION "check_lur: PASS")
  # A desync dump's inputs block back out (tools/scripts/desync_replay.py
  # extract): base64, gzip, crc32 and a log whose only event is START.
  add_test(NAME report_inputs_py
    COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/scripts/desync_replay.py" extract
            "${CMAKE_CURRENT_BINARY_DIR}/test_report_data/desync-3001-host.txt")
  set_tests_properties(report_inputs_py PROPERTIES DEPENDS report_core
                       PASS_REGULAR_EXPRESSION "inputs: frames 0-3000, 3021 bytes")

  # Cross-save's codes, sync state and decision (gdl_sync.h); no network.
  add_executable(test_sync tests/test_sync.c)
  target_link_libraries(test_sync PRIVATE gdl_report)
  if(MSVC)
    target_compile_definitions(test_sync PRIVATE _CRT_SECURE_NO_WARNINGS)
  endif()
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test_sync_data")
  add_test(NAME report_sync COMMAND test_sync "${CMAKE_CURRENT_BINARY_DIR}/test_sync_data")
endif()
