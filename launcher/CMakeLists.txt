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
  launcher.c launcher_core.c launcher_gui.c lc_copy.c lc_links.c lc_update.c lc_zip.c ui_draw.c ui_font.c ui_icon.c ui_notes.c ui_report.c
  ui_saves.c saves_sync.c ui_scene.c ui_disc.c lc_pick.c lc_window.c
  texpack_build.c texpack_review.c
  "${PROJECT_SOURCE_DIR}/src/platform/sdl/config.c"
  "${PROJECT_SOURCE_DIR}/src/platform/portable.c"
  "${PROJECT_SOURCE_DIR}/src/platform/own_path.c"
  "${PROJECT_SOURCE_DIR}/src/platform/sdl/disc_find.c"
  "${PROJECT_SOURCE_DIR}/src/platform/sdl/disc_pick.c"
  "${PROJECT_SOURCE_DIR}/src/platform/sdl/gamescope.c"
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
  target_link_libraries(gdl_launcher PRIVATE comdlg32) # lc_pick.c
endif()
if(MSVC)
  # No console window, but a normal main().
  target_link_options(gdl_launcher PRIVATE /ENTRY:mainCRTStartup)
  target_compile_options(gdl_launcher PRIVATE /W3)
else()
  target_link_libraries(gdl_launcher PRIVATE m)
endif()

# The HD texture picks (texpack_review.c, docs/hd-textures.md) survive a
# held file, a full disk and a file edited by hand, and the build uses the
# model the review shows.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_hd_picks tests/test_hd_picks.c "${PROJECT_SOURCE_DIR}/src/texpack/texpack.c"
    "${PROJECT_SOURCE_DIR}/src/texpack/third_party/bc7enc.c")
  target_include_directories(test_hd_picks PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src/texpack")
  target_compile_definitions(test_hd_picks PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_hd_picks PRIVATE SDL2::SDL2)
  if(NOT MSVC)
    target_link_libraries(test_hd_picks PRIVATE m)
  endif()
  add_test(NAME launcher_hd_picks COMMAND test_hd_picks "${CMAKE_CURRENT_BINARY_DIR}/test_hd_picks_work")
  set_tests_properties(launcher_hd_picks PROPERTIES PASS_REGULAR_EXPRESSION "hd_picks: ok"
    FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

# Every page renders headless (no SDL video), so a broken page fails here.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/shots")
add_test(NAME launcher_screenshots
  COMMAND gdl_launcher --cli screenshot all "${CMAKE_CURRENT_BINARY_DIR}/shots" 1 10)

# The size the window opens at, from the screen's free part: 1080p, 1440p
# and 4K, 1080p at 125%, 200% and on a small screen (docs/launcher.md).
foreach(room "1920x1032=1200x750" "2560x1392=1680x1050" "3840x2112=2640x1650" "1536x816=960x600"
             "960x492=787x492" "800x480=768x480")
  string(REGEX MATCHALL "[0-9]+" room "${room}")
  list(GET room 0 room_w)
  list(GET room 1 room_h)
  list(GET room 2 want_w)
  list(GET room 3 want_h)
  add_test(NAME launcher_window_${room_w}x${room_h} COMMAND gdl_launcher --cli window ${room_w} ${room_h})
  set_tests_properties(launcher_window_${room_w}x${room_h} PROPERTIES
    PASS_REGULAR_EXPRESSION "^${want_w} x ${want_h}[\r\n]")
endforeach()

# Text cut to fit (ui_font.c), also when it is longer than the page's
# buffer, and the gaps between a heading's words in the notes (ui_notes.c).
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_text_cut tests/test_text_cut.c ui_draw.c ui_font.c ui_notes.c "${GDL_LAUNCHER_FONTS_C}")
  add_dependencies(test_text_cut gdl_launcher) # as test_report_box
  target_include_directories(test_text_cut PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_text_cut PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_text_cut PRIVATE gdl_update)
  if(NOT MSVC)
    target_link_libraries(test_text_cut PRIVATE m)
  endif()
  add_test(NAME launcher_text_cut COMMAND test_text_cut)
  set_tests_properties(launcher_text_cut PROPERTIES
    PASS_REGULAR_EXPRESSION "text_cut: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

# The Saves pages say what they should: each page's words, read back from
# GDL_UI_TEXTLOG (tools/scripts/ui_pages_check.py; docs/screen-tour.md).
add_test(NAME launcher_saves_words
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/scripts/ui_pages_check.py"
          --launcher $<TARGET_FILE:gdl_launcher> --work "${CMAKE_CURRENT_BINARY_DIR}/saves-words")

# ... and take a press or a click only once the page it answers is drawn, so
# a double click on a file can't replace the saves unseen. The files, the
# service and the request's thread are stand-ins in the test.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_saves_first_press tests/test_saves_first_press.c ui_draw.c ui_font.c
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/savebundle.c" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/charrec.c"
    "${GDL_LAUNCHER_FONTS_C}")
  # One build of the embedded fonts, not two at once.
  add_dependencies(test_saves_first_press gdl_launcher)
  target_include_directories(test_saves_first_press PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_SOURCE_DIR}/include" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
  target_compile_definitions(test_saves_first_press PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_saves_first_press PRIVATE SDL2::SDL2)
  if(NOT MSVC)
    target_link_libraries(test_saves_first_press PRIVATE m)
  endif()
  add_test(NAME launcher_saves_first_press COMMAND test_saves_first_press)
  set_tests_properties(launcher_saves_first_press PROPERTIES
    PASS_REGULAR_EXPRESSION "saves_first_press: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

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

# The Controls page's keys (launcher_gui.c, docs/pc-settings.md), on a French
# keyboard: a pressed key is saved by its position, as the game reads it, and
# shown as the keyboard marks it, and "Press a key" fits its field. The test
# holds the window's code itself; the rest is the launcher's own sources.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  get_target_property(GDL_KEY_NAMES_SOURCES gdl_launcher SOURCES)
  list(FILTER GDL_KEY_NAMES_SOURCES EXCLUDE REGEX "^launcher(_gui)?\\.c$|\\.rc$")
  add_executable(test_key_names tests/test_key_names.c ${GDL_KEY_NAMES_SOURCES})
  add_dependencies(test_key_names gdl_launcher)
  target_include_directories(test_key_names PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src/texpack" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
  target_compile_definitions(test_key_names PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_key_names PRIVATE SDL2::SDL2 gdl_report gdl_update)
  if(WIN32)
    target_link_libraries(test_key_names PRIVATE comdlg32) # lc_pick.c
  endif()
  if(NOT MSVC)
    target_link_libraries(test_key_names PRIVATE m)
  endif()
  add_test(NAME launcher_key_names COMMAND test_key_names)
  set_tests_properties(launcher_key_names PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
    PASS_REGULAR_EXPRESSION "key_names: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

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

# Switched on again after a copy that failed: nothing half-copied is kept or
# taken for a folder already in use, so every save comes across. Its own
# per-user folder: SDL_GetPrefPath is the test's.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  # config.c's folders, on a tree where it finds them through this file.
  file(GLOB GDL_OWN_PATH_C "${PROJECT_SOURCE_DIR}/src/platform/own_path.c")
  add_executable(test_portable_retry tests/test_portable_retry.c launcher_core.c lc_copy.c ${GDL_OWN_PATH_C}
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/savebundle.c" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/charrec.c"
    "${PROJECT_SOURCE_DIR}/src/platform/sdl/config.c" "${PROJECT_SOURCE_DIR}/src/platform/portable.c"
    "${PROJECT_SOURCE_DIR}/src/platform/sdl/disc_find.c" "${PROJECT_SOURCE_DIR}/src/platform/sdl/disc_pick.c"
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/xiso.c")
  target_include_directories(test_portable_retry PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
  target_compile_definitions(test_portable_retry PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS
    SDL_GetPrefPath=test_GetPrefPath)
  target_link_libraries(test_portable_retry PRIVATE SDL2::SDL2)
  if(NOT MSVC)
    target_link_libraries(test_portable_retry PRIVATE m)
  endif()
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test_portable_retry_data")
  add_test(NAME launcher_portable_retry
    COMMAND test_portable_retry "${CMAKE_CURRENT_BINARY_DIR}/test_portable_retry_data")
  set_tests_properties(launcher_portable_retry PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=0;GDL_USER_DIR=;GDL_CONFIG="
    PASS_REGULAR_EXPRESSION "portable_retry: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

# The switch's copy (lc_copy.c) stopped at every step, by an error and by
# the app closing: the new folder is as it was, and the next try whole.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_lc_copy tests/test_lc_copy.c lc_copy.c)
  target_include_directories(test_lc_copy PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  if(MSVC)
    target_compile_definitions(test_lc_copy PRIVATE _CRT_SECURE_NO_WARNINGS)
  endif()
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test_lc_copy_data")
  add_test(NAME launcher_copy COMMAND test_lc_copy "${CMAKE_CURRENT_BINARY_DIR}/test_lc_copy_data")
  set_tests_properties(launcher_copy PROPERTIES PASS_REGULAR_EXPRESSION "lc_copy: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()
# The switch itself, where the per-user folder can be redirected: a full
# disk, a save that can't be read, saves on both sides, killed half way.
if(UNIX AND NOT APPLE AND NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_test(NAME launcher_portable_e2e
    COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/scripts/portable_e2e.py" --launcher "$<TARGET_FILE:gdl_launcher>")
  set_tests_properties(launcher_portable_e2e PROPERTIES PASS_REGULAR_EXPRESSION "portable_e2e: PASS"
    FAIL_REGULAR_EXPRESSION "portable_e2e: FAIL" TIMEOUT 120)
endif()

# Invite links (lc_links.c): the room of a right link, nothing from a wrong one.
add_test(NAME launcher_invite COMMAND gdl_launcher --cli invite "legacy-unbound://join/k7qx2m/")
set_tests_properties(launcher_invite PROPERTIES PASS_REGULAR_EXPRESSION "invite    room K7QX2M")
add_test(NAME launcher_invite_bad COMMAND gdl_launcher --cli invite "legacy-unbound://join/K7QX2M&GDL_NET=off")
set_tests_properties(launcher_invite_bad PROPERTIES PASS_REGULAR_EXPRESSION "invite    not an invite link")
# Which launcher takes the links when its window opens: a release, never a
# dev build. On a Mac the app's Info.plist claims them instead.
if(NOT NINTENDO_SWITCH AND NOT ANDROID AND NOT APPLE)
  add_executable(test_links_dev tests/test_links_dev.c)
  target_include_directories(test_links_dev PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_links_dev PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_links_dev PRIVATE gdl_update)
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test_links_dev_data")
  add_test(NAME launcher_links_dev COMMAND test_links_dev "${CMAKE_CURRENT_BINARY_DIR}/test_links_dev_data")
  set_tests_properties(launcher_links_dev PROPERTIES
    PASS_REGULAR_EXPRESSION "links_dev: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

# A gdl.iso that isn't an Xbox disc image is refused at Play, before the
# game starts (lc_image_ok).
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test_bad_iso/gdl.iso" "not an Xbox disc image\n")
add_test(NAME launcher_bad_iso COMMAND gdl_launcher --cli play)
set_tests_properties(launcher_bad_iso PROPERTIES
  ENVIRONMENT "GDL_DISC_DIR=${CMAKE_CURRENT_BINARY_DIR}/test_bad_iso/disc;GDL_DISC_IMAGE=${CMAKE_CURRENT_BINARY_DIR}/test_bad_iso/gdl.iso;GDL_USER_DIR=${CMAKE_CURRENT_BINARY_DIR}/test_bad_iso/user"
  PASS_REGULAR_EXPRESSION "isn't an Xbox disc image")

# The launcher's look for the game files (launcher_core.h): when it is done
# again, a pick kept as a whole path, and what is said of one that can't be
# opened. The test writes its own small stand-in image; no game file.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/disc_look_work/sub")
add_executable(test_disc_look tests/test_disc_look.c launcher_core.c lc_copy.c
  "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/savebundle.c" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/charrec.c"
  "${PROJECT_SOURCE_DIR}/src/platform/sdl/disc_find.c"
  "${PROJECT_SOURCE_DIR}/src/platform/sdl/disc_pick.c"
  "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/xiso.c")
target_include_directories(test_disc_look PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include"
  "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
target_compile_definitions(test_disc_look PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
target_link_libraries(test_disc_look PRIVATE gdl_platform SDL2::SDL2)
add_test(NAME launcher_disc_look COMMAND test_disc_look "${CMAKE_CURRENT_BINARY_DIR}/disc_look_work")
set_tests_properties(launcher_disc_look PROPERTIES
  ENVIRONMENT "GDL_CONFIG=${CMAKE_CURRENT_BINARY_DIR}/disc_look_work/gdl.ini"
  PASS_REGULAR_EXPRESSION "test_disc_look: PASS" FAIL_REGULAR_EXPRESSION "FAIL")

# The Game files page (ui_disc.c): a crowded folder's list is whole or says
# it is full, and a double click counts once.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_disc_list tests/test_disc_list.c ui_disc.c ui_draw.c ui_font.c "${GDL_LAUNCHER_FONTS_C}")
  # One build of the embedded fonts, not two at once.
  add_dependencies(test_disc_list gdl_launcher)
  target_include_directories(test_disc_list PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_disc_list PRIVATE _CRT_SECURE_NO_WARNINGS)
  if(NOT MSVC)
    target_link_libraries(test_disc_list PRIVATE m)
  endif()
  add_test(NAME launcher_disc_list COMMAND test_disc_list "${CMAKE_CURRENT_BINARY_DIR}")
  set_tests_properties(launcher_disc_list PROPERTIES
    PASS_REGULAR_EXPRESSION "disc_list: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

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

# The rasterizer every page is drawn with (ui_draw.c).
add_executable(test_ui_draw tests/test_ui_draw.c ui_draw.c)
target_include_directories(test_ui_draw PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(MSVC)
  target_compile_definitions(test_ui_draw PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_link_libraries(test_ui_draw PRIVATE m)
endif()
add_test(NAME ui_draw COMMAND test_ui_draw)
set_tests_properties(ui_draw PROPERTIES PASS_REGULAR_EXPRESSION "ui_draw: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")

# The online start screen's pages (ui_net.c, which the test includes): the
# empty list of games, a lobby card's words inside the card, and the reason
# of a failed update.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_online_pages tests/test_online_pages.c ui_draw.c ui_font.c ui_notes.c "${GDL_LAUNCHER_FONTS_C}")
  add_dependencies(test_online_pages gdl_launcher) # as test_report_box
  target_include_directories(test_online_pages PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_online_pages PRIVATE _CRT_SECURE_NO_WARNINGS)
  if(NOT MSVC)
    target_link_libraries(test_online_pages PRIVATE m)
  endif()
  target_link_libraries(test_online_pages PRIVATE gdl_report) # the invite panel's QR code
  add_test(NAME launcher_online_pages COMMAND test_online_pages)
  set_tests_properties(launcher_online_pages PROPERTIES
    PASS_REGULAR_EXPRESSION "online_pages: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

# The HD texture pack builder (texpack_build.c, docs/hd-textures.md) with a
# full disk, unfinished pictures and damaged packs: made-up textures, and the
# test itself in the upscaler's place.
add_executable(test_texpack_whole tests/test_texpack_whole.c texpack_build.c
  "${PROJECT_SOURCE_DIR}/src/texpack/texpack.c" "${PROJECT_SOURCE_DIR}/src/texpack/third_party/bc7enc.c"
  "${GDL_LAUNCHER_FONTS_C}")
# One build of the embedded files, not two at once.
add_dependencies(test_texpack_whole gdl_launcher)
target_include_directories(test_texpack_whole PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include"
  "${PROJECT_SOURCE_DIR}/src/texpack")
target_compile_definitions(test_texpack_whole PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
target_link_libraries(test_texpack_whole PRIVATE SDL2::SDL2)
if(NOT MSVC)
  target_link_libraries(test_texpack_whole PRIVATE m)
endif()
add_test(NAME launcher_texpack_whole COMMAND test_texpack_whole "${CMAKE_CURRENT_BINARY_DIR}/test_texpack_whole_data")
set_tests_properties(launcher_texpack_whole PROPERTIES TIMEOUT 120)

# "Report a problem"'s text box (ui_report.c, docs/report.md): the hint
# steady while it is empty, the cursor blinking after text, and text input
# off from the platform's start to the page's first OK or tap.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  # "Report a problem"'s steps (ui_report.c, docs/report.md): a double click
  # goes one page on, the browser is offered where there is one, and
  # GDL_LOG's file goes as gdl.log.
  add_executable(test_report_steps tests/test_report_steps.c ui_report.c ui_draw.c ui_font.c "${GDL_LAUNCHER_FONTS_C}")
  # One build of the embedded fonts, not two at once.
  add_dependencies(test_report_steps gdl_launcher)
  target_include_directories(test_report_steps PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_report_steps PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_report_steps PRIVATE SDL2::SDL2 gdl_report)
  if(NOT MSVC)
    target_link_libraries(test_report_steps PRIVATE m)
  endif()
  add_test(NAME launcher_report_steps
    COMMAND test_report_steps "${CMAKE_CURRENT_BINARY_DIR}/report_steps_files")
  set_tests_properties(launcher_report_steps PROPERTIES
    PASS_REGULAR_EXPRESSION "report_steps: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")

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

  # A problem report leaves the sync key in gdl.ini out, however its line is
  # written, and takes the other settings (src/report/report.c,
  # docs/report.md): read back from the .lur it keeps on disk.
  add_executable(test_report_private tests/test_report_private.c)
  target_compile_definitions(test_report_private PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_report_private PRIVATE gdl_report)
  if(NOT MSVC)
    target_link_libraries(test_report_private PRIVATE m)
  endif()
  add_test(NAME launcher_report_private
    COMMAND test_report_private "${CMAKE_CURRENT_BINARY_DIR}/report_private_files")
  set_tests_properties(launcher_report_private PROPERTIES
    PASS_REGULAR_EXPRESSION "report_private: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")

  # The online host's Invite friends panel (ui_net.c, docs/online.md): its
  # QR code, read back from the picture, is the link's, and each platform is
  # offered what it can do.
  add_executable(test_net_invite tests/test_net_invite.c ui_net.c ui_notes.c ui_scene.c ui_draw.c ui_font.c
    "${GDL_LAUNCHER_FONTS_C}")
  add_dependencies(test_net_invite gdl_launcher)
  target_include_directories(test_net_invite PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_net_invite PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_net_invite PRIVATE gdl_report)
  if(NOT MSVC)
    target_link_libraries(test_net_invite PRIVATE m)
  endif()
  add_test(NAME net_invite COMMAND test_net_invite)
  set_tests_properties(net_invite PROPERTIES
    ENVIRONMENT "GDL_UI_TEXTLOG=${CMAKE_CURRENT_BINARY_DIR}/net_invite-words.txt"
    PASS_REGULAR_EXPRESSION "net_invite: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

# The Game files page before there are any game files (ui_disc.c): Back asks
# before it closes the game; its words, read back from GDL_UI_TEXTLOG.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_disc_page tests/test_disc_page.c ui_disc.c ui_draw.c ui_font.c "${GDL_LAUNCHER_FONTS_C}"
    "${PROJECT_SOURCE_DIR}/src/platform/sdl/disc_find.c" "${PROJECT_SOURCE_DIR}/src/platform/sdl/disc_pick.c"
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/xiso.c")
  add_dependencies(test_disc_page gdl_launcher) # as test_report_box
  target_include_directories(test_disc_page PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_disc_page PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_disc_page PRIVATE gdl_platform)
  if(NOT MSVC)
    target_link_libraries(test_disc_page PRIVATE m)
  endif()
  add_test(NAME disc_page COMMAND test_disc_page)
  set_tests_properties(disc_page PROPERTIES
    ENVIRONMENT "GDL_UI_TEXTLOG=${CMAKE_CURRENT_BINARY_DIR}/disc_page_text.txt"
    PASS_REGULAR_EXPRESSION "disc_page: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")

  # The HD textures' walk of the player's disc (texpack_disc.c), on a disc
  # made up by the test and damaged.
  add_executable(test_texpack_disc_damaged "${PROJECT_SOURCE_DIR}/src/texpack/tests/test_texpack_disc_damaged.c"
    "${PROJECT_SOURCE_DIR}/src/texpack/texpack_disc.c" "${PROJECT_SOURCE_DIR}/src/texpack/texpack.c"
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/xiso.c")
  target_include_directories(test_texpack_disc_damaged PRIVATE "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src/texpack" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
  target_compile_definitions(test_texpack_disc_damaged PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_texpack_disc_damaged PRIVATE gdl_platform)
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test_texpack_disc_damaged_work")
  add_test(NAME texpack_disc_damaged COMMAND test_texpack_disc_damaged
    "${CMAKE_CURRENT_BINARY_DIR}/test_texpack_disc_damaged_work")
  set_tests_properties(texpack_disc_damaged PROPERTIES TIMEOUT 60)
endif()

# An update cut off at each of its moves, and what the next start makes of it
# (docs/updater.md). On Windows MoveFileExA and Sleep are the test's own.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_update_cut_off tests/test_update_cut_off.c lc_update.c)
  target_include_directories(test_update_cut_off PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_update_cut_off PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_update_cut_off PRIVATE gdl_update)
  if(WIN32)
    target_compile_definitions(test_update_cut_off PRIVATE MoveFileExA=test_MoveFileExA Sleep=test_Sleep)
  endif()
  if(MSVC)
    # windows.h says they come from a DLL.
    target_link_options(test_update_cut_off PRIVATE /IGNORE:4217)
  else()
    target_link_libraries(test_update_cut_off PRIVATE m)
  endif()
  add_test(NAME launcher_update_cut_off
    COMMAND test_update_cut_off "${CMAKE_CURRENT_BINARY_DIR}/update_cut_off")
  set_tests_properties(launcher_update_cut_off PROPERTIES PASS_REGULAR_EXPRESSION "update_cut_off: ok"
    FAIL_REGULAR_EXPRESSION "CHECK failed")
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

# Joining sync with a key typed by hand (saves_sync.c): a mistyped one is
# refused, with nothing sent and nothing kept, and stays in its boxes on the
# Saves pages (ui_saves.c). The service is in memory.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_sync_join tests/test_sync_join.c saves_sync.c ui_draw.c ui_font.c
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/savebundle.c" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/charrec.c"
    "${GDL_LAUNCHER_FONTS_C}")
  # One build of the embedded fonts, not two at once.
  add_dependencies(test_sync_join gdl_launcher)
  target_include_directories(test_sync_join PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
  target_compile_definitions(test_sync_join PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_sync_join PRIVATE SDL2::SDL2 gdl_report gdl_update)
  if(NOT MSVC)
    target_link_libraries(test_sync_join PRIVATE m)
  endif()
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test_sync_join_data")
  add_test(NAME launcher_sync_join COMMAND test_sync_join "${CMAKE_CURRENT_BINARY_DIR}/test_sync_join_data")
  set_tests_properties(launcher_sync_join PROPERTIES
    PASS_REGULAR_EXPRESSION "sync_join: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
endif()

# A sync key's steps (saves_sync.c) against a made-up service in memory:
# devices losing or damaging their saves, answers that aren't the
# service's, a damaged sync-state.txt, the app closed half way, then a few
# thousand of those in any order. No saves replaced without a backup, none
# sent over better ones.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(test_sync_safety tests/test_sync_safety.c saves_sync.c "${PROJECT_SOURCE_DIR}/src/report/sync_net.c"
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/charrec.c"
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/savebundle.c")
  target_include_directories(test_sync_safety PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_sync_safety PRIVATE _CRT_SECURE_NO_WARNINGS)
  if(NOT MSVC)
    target_link_libraries(test_sync_safety PRIVATE m)
  endif()
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test_sync_safety_data")
  add_test(NAME launcher_sync_safety COMMAND test_sync_safety "${CMAKE_CURRENT_BINARY_DIR}/test_sync_safety_data")
  set_tests_properties(launcher_sync_safety PROPERTIES PASS_REGULAR_EXPRESSION "saves_sync: ok"
    FAIL_REGULAR_EXPRESSION "CHECK failed" TIMEOUT 300)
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

  # Sync that is off stays off (saves_sync.c, ui_saves.c): turning it on
  # cancelled, or a gdl.ini that can't be written, leaves no saves on the
  # server. And a save made during an upload goes up next. The service is in
  # memory.
  add_executable(test_sync_stays_off tests/test_sync_stays_off.c saves_sync.c ui_draw.c ui_font.c
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/savebundle.c" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/charrec.c"
    "${GDL_LAUNCHER_FONTS_C}")
  # One build of the embedded fonts, not two at once.
  add_dependencies(test_sync_stays_off gdl_launcher)
  target_include_directories(test_sync_stays_off PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
  target_compile_definitions(test_sync_stays_off PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_sync_stays_off PRIVATE SDL2::SDL2 gdl_report gdl_update)
  if(NOT MSVC)
    target_link_libraries(test_sync_stays_off PRIVATE m)
  endif()
  add_test(NAME launcher_sync_stays_off
    COMMAND test_sync_stays_off "${CMAKE_CURRENT_BINARY_DIR}/test_sync_stays_off_data")
  set_tests_properties(launcher_sync_stays_off PROPERTIES
    PASS_REGULAR_EXPRESSION "sync_stays_off: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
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

# Unit tests of the launcher's own code: tests/test_<name>.c with the sources
# it covers, as they ship. What is outside them (the server, the registry,
# the game, the player's folders, the clock) is replaced in the test, which
# writes only to a scratch folder of its own; tests/lc_test.h has what they
# share. A source a test needs to see inside is included in it, not listed.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  # The embedded fonts, compiled once for all of them.
  add_library(launcher_test_fonts OBJECT "${GDL_LAUNCHER_FONTS_C}")
  add_dependencies(launcher_test_fonts gdl_launcher)

  # launcher_test(<name> [FONTS] [SOURCES ...] [LIBS ...] [DEFINES ...] [ENV ...])
  function(launcher_test name)
    cmake_parse_arguments(PARSE_ARGV 1 T "FONTS" "" "SOURCES;LIBS;DEFINES;ENV")
    set(target "test_${name}")
    add_executable(${target} "tests/test_${name}.c" ${T_SOURCES})
    if(T_FONTS)
      target_sources(${target} PRIVATE $<TARGET_OBJECTS:launcher_test_fonts>)
    endif()
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include"
      "${PROJECT_SOURCE_DIR}/src/texpack" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
    target_compile_definitions(${target} PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS ${T_DEFINES})
    target_link_libraries(${target} PRIVATE ${T_LIBS})
    if(NOT MSVC)
      target_link_libraries(${target} PRIVATE m)
    endif()
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${target}_data")
    string(REGEX REPLACE "^launcher_" "" short "${name}")
    add_test(NAME launcher_${short} COMMAND ${target} "${CMAKE_CURRENT_BINARY_DIR}/${target}_data")
    set_tests_properties(launcher_${short} PROPERTIES TIMEOUT 120
      ENVIRONMENT "GDL_HEADLESS=1;SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy;GDL_NO_LINKS=1;${T_ENV}"
      PASS_REGULAR_EXPRESSION "${name}: ok" FAIL_REGULAR_EXPRESSION "CHECK failed")
  endfunction()

  set(sdl "${PROJECT_SOURCE_DIR}/src/platform/sdl")
  set(xapi "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
  # config.c's folders, on a tree where it finds them through this file.
  file(GLOB own_path "${PROJECT_SOURCE_DIR}/src/platform/own_path.c")

  # Updates (docs/updater.md): what is offered, what is refused, and an
  # install that keeps the player's files whatever goes wrong.
  launcher_test(lc_update SOURCES lc_update.c lc_zip.c LIBS gdl_update)

  # The disc found under any name, the player's pick, Play's refusals and
  # portable mode. SDL's folders and clock are the test's own; GDL_HEADLESS=0
  # because a headless run never reads gdl.ini.
  launcher_test(launcher_core
    SOURCES launcher_core.c lc_copy.c "${xapi}/savebundle.c" "${xapi}/charrec.c" "${sdl}/config.c"
            "${sdl}/../portable.c" "${sdl}/disc_find.c" "${sdl}/disc_pick.c"
            "${xapi}/xiso.c" ${own_path}
    LIBS SDL2::SDL2
    DEFINES SDL_GetBasePath=test_GetBasePath SDL_GetPrefPath=test_GetPrefPath SDL_GetTicks=test_GetTicks
            _NSGetExecutablePath=test_NSGetExecutablePath
    ENV GDL_HEADLESS=0)
  # Which launcher opens invite links, and the room a link starts.
  launcher_test(lc_links LIBS gdl_update)
  # The window's pages, menus and dialogs, by click and key.
  launcher_test(launcher_gui FONTS
    SOURCES ui_draw.c ui_font.c ui_notes.c lc_window.c "${sdl}/config.c" "${sdl}/../portable.c" "${sdl}/disc_find.c"
            "${sdl}/disc_pick.c" "${sdl}/gamescope.c" "${xapi}/xiso.c" ${own_path}
    LIBS gdl_report gdl_update SDL2::SDL2
    ENV GDL_HEADLESS=0)
  # Choosing the disc (ui_disc.c), and "Report a problem" past its text box.
  launcher_test(ui_disc FONTS
    SOURCES ui_disc.c ui_draw.c ui_font.c "${sdl}/disc_find.c" "${sdl}/disc_pick.c" "${xapi}/xiso.c"
    LIBS SDL2::SDL2)
  launcher_test(report_page FONTS SOURCES ui_draw.c ui_font.c LIBS gdl_report gdl_update SDL2::SDL2)
  # Cross-save (docs/cross-save.md): the steps over HTTP, and the Saves pages.
  launcher_test(saves_sync SOURCES saves_sync.c "${xapi}/charrec.c" LIBS gdl_report gdl_update) # has savebundle.c
  launcher_test(ui_saves FONTS
    SOURCES saves_sync.c ui_draw.c ui_font.c "${xapi}/savebundle.c" "${xapi}/charrec.c"
    LIBS gdl_report gdl_update SDL2::SDL2)
  # The online start screen's pages, release notes, and text that fits.
  launcher_test(ui_net FONTS SOURCES ui_draw.c ui_font.c "${xapi}/net_wire.c" LIBS gdl_report SDL2::SDL2) # has ui_notes.c
  launcher_test(ui_text FONTS SOURCES ui_notes.c ui_draw.c ui_font.c LIBS gdl_update SDL2::SDL2)
  # The HD texture review's picks (docs/hd-textures.md).
  launcher_test(texpack_review
    SOURCES "${PROJECT_SOURCE_DIR}/src/texpack/texpack.c" "${PROJECT_SOURCE_DIR}/src/texpack/third_party/bc7enc.c"
    LIBS SDL2::SDL2)
endif()
