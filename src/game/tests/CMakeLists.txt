# Tests of the game layer (src/game) that need none of the decomp's headers.
# src/game itself is configured only where the decomp's C is built; these run
# in every desktop build, the 32-bit Windows reference build included, so they
# sit in a folder of their own (added by the top-level CMakeLists.txt). Each
# is one executable that includes or compiles the file it tests and stands in
# for what that file calls. fake/ holds small stand-ins for the decomp's
# headers, in a folder of its own where two tests need a different one.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  # Rollback (rollback.c, docs/rollback.md) under a toy game: whatever the
  # pads' lateness, the game ends up as with every pad known at once.
  add_executable(test_rollback test_rollback.c)
  gdl_target_defaults(test_rollback)
  target_include_directories(test_rollback PRIVATE "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_rollback PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  add_test(NAME game_rollback COMMAND test_rollback)

  # The pictures after a go-back (rollback_smooth.c). fake/ holds the few
  # fields of the game's structs it reads.
  add_executable(test_rollback_smooth test_rollback_smooth.c)
  gdl_target_defaults(test_rollback_smooth)
  target_include_directories(test_rollback_smooth BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/fake")
  target_include_directories(test_rollback_smooth PRIVATE "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_rollback_smooth PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  if(NOT MSVC)
    target_link_libraries(test_rollback_smooth PRIVATE m)
  endif()
  add_test(NAME game_rollback_smooth COMMAND test_rollback_smooth)

  # Rollback's snapshots (netstate.c, netstate_track.c, docs/netstate.md):
  # going back to a saved frame gives back every byte of the game and nothing
  # else, a slot that can't refuses, and a page first written after the base is
  # found. On a toy game's memory, once for each kind of slot.
  add_executable(test_netstate test_netstate.c ../netstate.c ../netstate_track.c)
  gdl_target_defaults(test_netstate)
  target_include_directories(test_netstate PRIVATE "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_netstate PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  if(WIN32)
    target_link_libraries(test_netstate PRIVATE dbghelp)
  endif()
  if(NOT MSVC)
    # The game's own build shows these two's warnings.
    set_source_files_properties(../netstate.c ../netstate_track.c PROPERTIES COMPILE_OPTIONS "-w")
  endif()
  add_test(NAME game_netstate_dirty COMMAND test_netstate dirty)
  add_test(NAME game_netstate_undo COMMAND test_netstate undo)
  # They take a quarter of a second; a copy that never ends is one way to break.
  set_tests_properties(game_netstate_dirty game_netstate_undo PROPERTIES TIMEOUT 60)

  # Where a run's files go (run_dir.c): the folder for each way of running,
  # that the clean-up at start removes old crash and desync reports and
  # nothing else in the player's folder, and the crashed run's log kept.
  add_executable(test_run_dir test_run_dir.c)
  gdl_target_defaults(test_run_dir)
  target_include_directories(test_run_dir PRIVATE "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_run_dir PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    # run_dir.c, which the test includes, skips names too long to copy; gcc
    # doesn't see that.
    target_compile_options(test_run_dir PRIVATE -Wno-format-truncation)
  endif()
  add_test(NAME game_run_dir COMMAND test_run_dir "${CMAKE_CURRENT_BINARY_DIR}/run_dir_data")

  # The game's two big blocks (src/platform/big_alloc.c): empty, apart, and
  # there all the same when something else has their fixed address.
  add_executable(test_big_alloc test_big_alloc.c)
  gdl_target_defaults(test_big_alloc)
  target_include_directories(test_big_alloc PRIVATE "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_big_alloc PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  add_test(NAME game_big_alloc COMMAND test_big_alloc)

  # The start screen and lobby as a player uses them (net_screen.c, included
  # by the test): room codes typed, pasted and picked with the pad, the
  # lobby's settings, removing a player, copying the invite, the pages that
  # wait for a press or a time, Find a game, a report's and a save code's
  # typing, the game files page and cross-save at start and exit.
  add_executable(test_start_screen test_start_screen.c
    "${PROJECT_SOURCE_DIR}/launcher/ui_draw.c" "${PROJECT_SOURCE_DIR}/launcher/ui_net.c"
    "${PROJECT_SOURCE_DIR}/launcher/ui_notes.c" "${PROJECT_SOURCE_DIR}/launcher/ui_report.c"
    "${PROJECT_SOURCE_DIR}/launcher/ui_scene.c")
  gdl_target_defaults(test_start_screen)
  target_include_directories(test_start_screen PRIVATE "${PROJECT_SOURCE_DIR}/launcher"
    "${PROJECT_SOURCE_DIR}/src/platform/gl" "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_start_screen PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_start_screen PRIVATE gdl_platform gdl_report)
  if(NOT MSVC)
    target_link_libraries(test_start_screen PRIVATE m)
  endif()
  add_test(NAME start_screen COMMAND test_start_screen)
  set_tests_properties(start_screen PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")

  # Back to the start screen after an online game (net_title.c, included by
  # the test, which stands in for the program that is started again): what
  # the next run is told, what it must not carry over, and a run that ends.
  add_executable(test_title_restart test_title_restart.c)
  gdl_target_defaults(test_title_restart)
  target_include_directories(test_title_restart PRIVATE "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_title_restart PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  add_test(NAME title_restart COMMAND test_title_restart)

  # Quick chat's lines over the game (quick_chat.c, on stand-ins for the
  # decomp's font and player headers in fake/quick_chat): whose name and
  # phrase, in what order and place, how long each stays and how it fades.
  add_executable(test_quick_chat test_quick_chat.c ../quick_chat.c)
  gdl_target_defaults(test_quick_chat)
  target_include_directories(test_quick_chat BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/fake/quick_chat"
    "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_quick_chat PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  add_test(NAME quick_chat COMMAND test_quick_chat)

  # Options > Controls > Buttons as a player uses it (buttons_menu.c, on
  # stand-ins for the decomp's menu headers in fake/): every line reached and
  # right, a control changed and kept, Pictures, Reset and a LAN game.
  add_executable(test_buttons_menu test_buttons_menu.c)
  gdl_target_defaults(test_buttons_menu)
  target_include_directories(test_buttons_menu BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/fake")
  target_compile_definitions(test_buttons_menu PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(test_buttons_menu PRIVATE gdl_xdk_xapi)
  add_test(NAME game_buttons_menu COMMAND test_buttons_menu)
  set_tests_properties(game_buttons_menu PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;SDL_VIDEODRIVER=dummy")

  # Options > Graphics (gfx_menu.c, menu_fit.c): the entry in the three Options
  # menus, each line's words in the scroll, and which setting a press steps.
  add_executable(test_gfx_menu test_gfx_menu.c ../gfx_menu.c ../gfx_restart.c ../menu_fit.c)
  gdl_target_defaults(test_gfx_menu)
  target_include_directories(test_gfx_menu BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/fake/gfx_menu")
  target_include_directories(test_gfx_menu PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.." "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(test_gfx_menu PRIVATE _CRT_SECURE_NO_WARNINGS)
  add_test(NAME gfx_menu COMMAND test_gfx_menu)
endif()
