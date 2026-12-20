# gdl-launcher (docs/launcher.md): settings, game files and Play, in one
# executable with its fonts, HD texture picks and carried upscaler models
# built in. Next to the build's boot/ folder, so it finds boot/gdlboot.exe.
set(GDL_LAUNCHER_FONTS
  "font_regular=${CMAKE_CURRENT_SOURCE_DIR}/fonts/Lato-Regular.ttf"
  "font_bold=${CMAKE_CURRENT_SOURCE_DIR}/fonts/Lato-Bold.ttf"
  "font_display=${CMAKE_CURRENT_SOURCE_DIR}/fonts/NewRocker-Regular.ttf"
  "hd_choices_shipped=${CMAKE_CURRENT_SOURCE_DIR}/hd-textures-choices.txt"
  "model_pbrify_span_param=${CMAKE_CURRENT_SOURCE_DIR}/models/pbrify-span-4x.param"
  "model_pbrify_span_bin=${CMAKE_CURRENT_SOURCE_DIR}/models/pbrify-span-4x.weights")
set(GDL_LAUNCHER_FONTS_C "${CMAKE_CURRENT_BINARY_DIR}/launcher_fonts.c")
add_custom_command(OUTPUT "${GDL_LAUNCHER_FONTS_C}"
  COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/scripts/embed_files.py"
          "${GDL_LAUNCHER_FONTS_C}" ${GDL_LAUNCHER_FONTS}
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/scripts/embed_files.py" fonts/Lato-Regular.ttf fonts/Lato-Bold.ttf
          fonts/NewRocker-Regular.ttf hd-textures-choices.txt models/pbrify-span-4x.param models/pbrify-span-4x.weights
  COMMENT "Embedding the launcher's fonts, picks and models"
  VERBATIM)

add_executable(gdl_launcher WIN32
  launcher.c launcher_core.c launcher_gui.c lc_links.c lc_update.c lc_zip.c ui_draw.c ui_font.c ui_icon.c ui_notes.c ui_report.c
  ui_saves.c saves_sync.c ui_scene.c
  texpack_build.c texpack_review.c
  "${PROJECT_SOURCE_DIR}/src/platform/sdl/config.c"
  "${PROJECT_SOURCE_DIR}/src/platform/portable.c"
  "${PROJECT_SOURCE_DIR}/src/platform/sdl/disc_find.c"
  "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/xiso.c"
  "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/charrec.c"
  "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/savebundle.c"
  "${PROJECT_SOURCE_DIR}/src/texpack/texpack.c"
  "${PROJECT_SOURCE_DIR}/src/texpack/texpack_disc.c"
  "${PROJECT_SOURCE_DIR}/src/texpack/third_party/bc7enc.c"
  "${GDL_LAUNCHER_FONTS_C}")
set_target_properties(gdl_launcher PROPERTIES OUTPUT_NAME gdl-launcher
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_BINARY_DIR}")
target_include_directories(gdl_launcher PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include"
  "${PROJECT_SOURCE_DIR}/src/texpack" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
target_compile_definitions(gdl_launcher PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
target_link_libraries(gdl_launcher PRIVATE SDL2::SDL2 gdl_report gdl_update)
if(WIN32)
  # The icon (made by `gdl-launcher --cli icon launcher/app.ico`).
  target_sources(gdl_launcher PRIVATE app.rc)
endif()
if(MSVC)
  # No console window, but a normal main().
  target_link_options(gdl_launcher PRIVATE /ENTRY:mainCRTStartup)
  target_compile_options(gdl_launcher PRIVATE /W3)
else()
  target_link_libraries(gdl_launcher PRIVATE m)
endif()

# Every page renders headless (no SDL video), so a broken page fails here.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/shots")
add_test(NAME launcher_screenshots
  COMMAND gdl_launcher --cli screenshot all "${CMAKE_CURRENT_BINARY_DIR}/shots" 1 10)

# The Saves pages say what they should: each page's words, read back from
# GDL_UI_TEXTLOG (tools/scripts/ui_pages_check.py; docs/screen-tour.md).
add_test(NAME launcher_saves_words
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/scripts/ui_pages_check.py"
          --launcher $<TARGET_FILE:gdl_launcher> --work "${CMAKE_CURRENT_BINARY_DIR}/saves-words")

# The launcher finds disc/Default.xbe off Windows too (gdl_disc_find.h),
# in the folder the top-level CMakeLists.txt makes for platform_disc_find.
add_test(NAME launcher_disc_find COMMAND gdl_launcher --cli paths)
set_tests_properties(launcher_disc_find PROPERTIES
  ENVIRONMENT "GDL_DISC_DIR=${PROJECT_BINARY_DIR}/test_disc_find/disc"
  PASS_REGULAR_EXPRESSION "test_disc_find/disc \\(found\\)")

# A disc folder holding only VIDEO_TS gets its own plain answer.
add_test(NAME launcher_disc_video_ts COMMAND gdl_launcher --cli paths)
set_tests_properties(launcher_disc_video_ts PROPERTIES
  ENVIRONMENT "GDL_DISC_DIR=${PROJECT_BINARY_DIR}/test_disc_find/video/disc;GDL_DISC_IMAGE=${PROJECT_BINARY_DIR}/test_disc_find/video/gdl.iso"
  PASS_REGULAR_EXPRESSION "only VIDEO_TS")

# Portable mode (include/gdl_portable.h): portable.txt in the game's folder
# (GDL_GAME_DIR stands in for it) puts gdl.ini in user-data/ beside it.
# Only the reading side: switching copies from the real per-user folder.
# GDL_HEADLESS=0: a headless run never reads gdl.ini, so prints none.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test_portable/game/portable.txt" "test\n")
add_test(NAME launcher_portable COMMAND gdl_launcher --cli paths)
set_tests_properties(launcher_portable PROPERTIES
  ENVIRONMENT "GDL_HEADLESS=0;GDL_GAME_DIR=${CMAKE_CURRENT_BINARY_DIR}/test_portable/game;GDL_USER_DIR="
  PASS_REGULAR_EXPRESSION "test_portable/game/user-data/gdl.ini[\r\n]+portable  on")
# GDL_USER_DIR wins over portable.txt.
add_test(NAME launcher_portable_env COMMAND gdl_launcher --cli paths)
set_tests_properties(launcher_portable_env PROPERTIES
  ENVIRONMENT "GDL_HEADLESS=0;GDL_GAME_DIR=${CMAKE_CURRENT_BINARY_DIR}/test_portable/game;GDL_USER_DIR=${CMAKE_CURRENT_BINARY_DIR}/test_portable/own"
  PASS_REGULAR_EXPRESSION "test_portable/own/gdl.ini[\r\n]+portable  off \\(GDL_USER_DIR is set\\)")

# Invite links (lc_links.c): the room of a right link, nothing from a wrong one.
add_test(NAME launcher_invite COMMAND gdl_launcher --cli invite "legacy-unbound://join/k7qx2m/")
set_tests_properties(launcher_invite PROPERTIES PASS_REGULAR_EXPRESSION "invite    room K7QX2M")
add_test(NAME launcher_invite_bad COMMAND gdl_launcher --cli invite "legacy-unbound://join/K7QX2M&GDL_NET=off")
set_tests_properties(launcher_invite_bad PROPERTIES PASS_REGULAR_EXPRESSION "invite    not an invite link")

# A gdl.iso that isn't an Xbox disc image is refused at Play, before the
# game starts (lc_image_ok).
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test_bad_iso/gdl.iso" "not an Xbox disc image\n")
add_test(NAME launcher_bad_iso COMMAND gdl_launcher --cli play)
set_tests_properties(launcher_bad_iso PROPERTIES
  ENVIRONMENT "GDL_DISC_DIR=${CMAKE_CURRENT_BINARY_DIR}/test_bad_iso/disc;GDL_DISC_IMAGE=${CMAKE_CURRENT_BINARY_DIR}/test_bad_iso/gdl.iso;GDL_USER_DIR=${CMAKE_CURRENT_BINARY_DIR}/test_bad_iso/user"
  PASS_REGULAR_EXPRESSION "isn't an Xbox disc image")

# The release's Windows zip reader (lc_zip.c): tools/release.py's zip
# unpacks; a path out, a file off the list, a compressed or damaged entry
# are refused (tools/scripts/test_lc_zip.py).
add_executable(test_lc_zip tests/test_lc_zip.c lc_zip.c)
target_include_directories(test_lc_zip PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(MSVC)
  target_compile_definitions(test_lc_zip PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME launcher_zip
  COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/scripts/test_lc_zip.py"
          --exe "$<TARGET_FILE:test_lc_zip>" --work "${CMAKE_CURRENT_BINARY_DIR}/test_lc_zip_work")
set_tests_properties(launcher_zip PROPERTIES PASS_REGULAR_EXPRESSION "test_lc_zip: PASS"
  FAIL_REGULAR_EXPRESSION "test_lc_zip: FAIL")

# "Report a problem"'s text box (ui_report.c, docs/report.md): the hint
# steady while it is empty, the cursor blinking after text, and text input
# off from the platform's start to the page's first OK or tap.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_report_box tests/test_report_box.c ui_report.c ui_draw.c ui_font.c "${GDL_LAUNCHER_FONTS_C}")
  # One build of the embedded fonts, not two at once.
  add_dependencies(test_report_box gdl_launcher)
  target_include_directories(test_report_box PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_report_box PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_report_box PRIVATE gdl_platform gdl_report)
  if(NOT MSVC)
    target_link_libraries(test_report_box PRIVATE m)
  endif()
  add_test(NAME report_box COMMAND test_report_box)
  set_tests_properties(report_box PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
    PASS_REGULAR_EXPRESSION "report_box: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

# The update end to end against a localhost mock feed: a bad hash refused,
# the release's files swapped in, saves and settings untouched
# (tools/scripts/update_e2e.py, docs/updater.md).
if(WIN32)
  add_test(NAME launcher_update_e2e
    COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/scripts/update_e2e.py"
            --launcher "$<TARGET_FILE:gdl_launcher>" --work "${CMAKE_CURRENT_BINARY_DIR}/update_e2e"
            --switch-apply "$<TARGET_FILE:test_update>")
  set_tests_properties(launcher_update_e2e PROPERTIES PASS_REGULAR_EXPRESSION "update_e2e: PASS"
    FAIL_REGULAR_EXPRESSION "update_e2e: FAIL")
endif()

# Cross-save against a local report service (server/report, built with Go
# when there is one): a one-off code and a sync key across three made-up
# devices, through gdl-launcher --cli saves (tools/scripts/sync_e2e.py,
# docs/cross-save.md), with a backup of every set replaced written first.
# WinHTTP on Windows, libcurl on the Mac and Linux. The same steps against
# tools/scripts/mock_report_server.py run everywhere, Go or not (the Mac
# has none); where Go is, both run, so the mock can't drift from sync.go.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_test(NAME launcher_sync_e2e_mock
    COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/scripts/sync_e2e.py" --mock
            --launcher "$<TARGET_FILE:gdl_launcher>")
  set_tests_properties(launcher_sync_e2e_mock PROPERTIES PASS_REGULAR_EXPRESSION "sync_e2e: PASS"
    FAIL_REGULAR_EXPRESSION "sync_e2e: FAIL" TIMEOUT 120)
endif()
find_program(GDL_GO_EXE go HINTS "C:/Program Files/Go/bin" /usr/local/go/bin /opt/homebrew/bin /usr/lib/go/bin)
if(GDL_GO_EXE AND NOT NINTENDO_SWITCH AND NOT ANDROID)
  get_filename_component(GDL_GO_BIN "${GDL_GO_EXE}" DIRECTORY)
  add_test(NAME launcher_sync_e2e
    COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/scripts/sync_e2e.py"
            --launcher "$<TARGET_FILE:gdl_launcher>" --server "${PROJECT_SOURCE_DIR}/server/report"
            --go "${GDL_GO_EXE}")
  set_tests_properties(launcher_sync_e2e PROPERTIES PASS_REGULAR_EXPRESSION "sync_e2e: PASS"
    FAIL_REGULAR_EXPRESSION "sync_e2e: FAIL" TIMEOUT 300)
endif()
