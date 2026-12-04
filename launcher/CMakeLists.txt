# gdl-launcher (docs/launcher.md): settings, game files and Play, in one
# executable with its fonts built in. Next to the build's boot/ folder, so
# it finds boot/gdlboot.exe.
set(GDL_LAUNCHER_FONTS
  "font_regular=${CMAKE_CURRENT_SOURCE_DIR}/fonts/Lato-Regular.ttf"
  "font_bold=${CMAKE_CURRENT_SOURCE_DIR}/fonts/Lato-Bold.ttf"
  "font_display=${CMAKE_CURRENT_SOURCE_DIR}/fonts/NewRocker-Regular.ttf"
  "hd_choices_shipped=${CMAKE_CURRENT_SOURCE_DIR}/hd-textures-choices.txt")
set(GDL_LAUNCHER_FONTS_C "${CMAKE_CURRENT_BINARY_DIR}/launcher_fonts.c")
add_custom_command(OUTPUT "${GDL_LAUNCHER_FONTS_C}"
  COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/scripts/embed_files.py"
          "${GDL_LAUNCHER_FONTS_C}" ${GDL_LAUNCHER_FONTS}
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/scripts/embed_files.py" fonts/Lato-Regular.ttf fonts/Lato-Bold.ttf
          fonts/NewRocker-Regular.ttf hd-textures-choices.txt
  COMMENT "Embedding the launcher's fonts"
  VERBATIM)

add_executable(gdl_launcher WIN32
  launcher.c launcher_core.c launcher_gui.c lc_update.c lc_zip.c ui_draw.c ui_font.c ui_icon.c ui_report.c ui_scene.c
  texpack_build.c texpack_review.c
  "${PROJECT_SOURCE_DIR}/src/platform/sdl/config.c"
  "${PROJECT_SOURCE_DIR}/src/platform/sdl/disc_find.c"
  "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi/xiso.c"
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

# The launcher finds disc/Default.xbe off Windows too (gdl_disc_find.h),
# in the folder the top-level CMakeLists.txt makes for platform_disc_find.
add_test(NAME launcher_disc_find COMMAND gdl_launcher --cli paths)
set_tests_properties(launcher_disc_find PROPERTIES
  ENVIRONMENT "GDL_DISC_DIR=${PROJECT_BINARY_DIR}/test_disc_find/disc"
  PASS_REGULAR_EXPRESSION "test_disc_find/disc \\(found\\)")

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
