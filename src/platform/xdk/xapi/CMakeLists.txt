# xapi: pads, files, saves, timers and the rest of XAPI (docs/xapi.md).
add_library(gdl_xdk_xapi STATIC
  file.c
  hostfs.c
  net.c
  net_chat.c
  net_log.c
  net_sim.c
  net_who.c
  net_wire.c
  os.c
  pad.c
  bindings.c
  charrec.c
  save.c
  savebundle.c
  savestore.c
  timer.c
  xiso.c)
gdl_target_defaults(gdl_xdk_xapi)
# Plain C library calls; MSVC's _s variants aren't portable.
target_compile_definitions(gdl_xdk_xapi PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(gdl_xdk_xapi PUBLIC gdl_platform)
if(GDL_ANDROID)
  # bionic's funopen for a picked disc image's descriptor (xiso.c), before
  # any header (port_compat.h is included first).
  set_source_files_properties(xiso.c PROPERTIES COMPILE_DEFINITIONS _BSD_SOURCE)
endif()
# LAN play (net.c): the build both ends must share, from the port's and the
# decomp's commits when this was configured.
find_package(Git QUIET)
# -DGDL_NET_BUILD=<port>/<decomp> when this git can't read the checkout:
# WSL's git on a Windows worktree, whose .git names a Windows path
# (tools/scripts/linux_sysroot.py passes it). A build that says "unknown"
# can't join or host a session with any other build.
set(GDL_NET_BUILD "" CACHE STRING "LAN build id <port rev>/<decomp rev>; empty: from git")
if(GDL_NET_BUILD)
  set(GDL_NET_BUILD_ID "${GDL_NET_BUILD}")
else()
  set(GDL_NET_BUILD_ID "unknown")
endif()
if(GIT_FOUND AND NOT GDL_NET_BUILD)
  execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=10 HEAD
                  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" OUTPUT_VARIABLE gdl_port_rev
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=10 HEAD
                  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/decomp" OUTPUT_VARIABLE gdl_decomp_rev
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(gdl_port_rev AND gdl_decomp_rev)
    set(GDL_NET_BUILD_ID "${gdl_port_rev}/${gdl_decomp_rev}")
  endif()
  # Configure again when either checkout moves to another commit, or a
  # build folder that is reused keeps the id of its first configure: Gradle
  # reruns CMake only when its arguments change, and a desktop folder only
  # on a CMakeLists change. logs/HEAD grows at every commit, checkout and
  # reset; HEAD and the branch's loose ref are there for a checkout
  # without reflogs.
  foreach(gdl_dir "${PROJECT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/decomp")
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --symbolic-full-name HEAD
                    WORKING_DIRECTORY "${gdl_dir}" OUTPUT_VARIABLE gdl_ref
                    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    set(gdl_git_files HEAD logs/HEAD)
    if(gdl_ref MATCHES "^refs/")
      list(APPEND gdl_git_files "${gdl_ref}")
    endif()
    foreach(gdl_f IN LISTS gdl_git_files)
      execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --git-path "${gdl_f}"
                      WORKING_DIRECTORY "${gdl_dir}" OUTPUT_VARIABLE gdl_path
                      OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
      if(gdl_path)
        get_filename_component(gdl_path "${gdl_path}" ABSOLUTE BASE_DIR "${gdl_dir}")
        if(EXISTS "${gdl_path}")
          set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${gdl_path}")
        endif()
      endif()
    endforeach()
  endforeach()
endif()
if(GDL_NET_BUILD_ID STREQUAL "unknown")
  message(WARNING "gdl: no build id (git couldn't read this checkout): netplay only with other "
                  "\"unknown\" builds; pass -DGDL_NET_BUILD=<port rev>/<decomp rev>")
endif()
set_source_files_properties(net.c PROPERTIES COMPILE_DEFINITIONS "GDL_NET_BUILD=\"${GDL_NET_BUILD_ID}\"")
if(WIN32)
  target_link_libraries(gdl_xdk_xapi PUBLIC ws2_32)
endif()

# Headless unit tests, one executable each, run by ctest (and so ci.py).
function(gdl_xapi_test name)
  add_executable(xapi_${name} tests/test_${name}.c)
  gdl_target_defaults(xapi_${name})
  target_compile_definitions(xapi_${name} PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(xapi_${name} PRIVATE gdl_xdk_xapi)
  add_test(NAME xapi_${name} COMMAND xapi_${name})
  set_tests_properties(xapi_${name} PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;SDL_VIDEODRIVER=dummy")
endfunction()

gdl_xapi_test(os)
gdl_xapi_test(pad)
add_test(NAME xapi_pad_env COMMAND xapi_pad env)
set_tests_properties(xapi_pad_env PROPERTIES ENVIRONMENT
  "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;GDL_PAD_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/pad_script.txt")
# Button remapping: script lines as pad buttons, player 2's own buttons, a
# scratch gdl.ini to save to (bindings.c).
add_test(NAME xapi_pad_remap COMMAND xapi_pad remap)
set_tests_properties(xapi_pad_remap PROPERTIES ENVIRONMENT
  "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;GDL_PAD_SCRIPT_RAW=1;GDL_PAD2_BUTTONS=a=y;GDL_CONFIG=${CMAKE_CURRENT_BINARY_DIR}/test_remap.ini")
# Face buttons by position, through the game's own start-up and live pads: a
# virtual Switch Pro Controller and an Xbox pad (tests/test_pad_position.c).
# Pads plugged into the machine are left out: every backend that reads a
# real pad is off (XInput, DirectInput, Raw Input and WGI on Windows, IOKit
# and MFi on the Mac, HIDAPI), so only SDL's virtual driver is left, and the
# list of game controllers lets only the two test ids through. A real Xbox
# One pad (the same 045e:02ea) plugged into the PC became player 1 before.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(xapi_pad_position tests/test_pad_position.c)
  gdl_target_defaults(xapi_pad_position)
  target_compile_definitions(xapi_pad_position PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(xapi_pad_position PRIVATE gdl_xdk_xapi)
  foreach(kind switch xbox)
    add_test(NAME xapi_pad_position_${kind} COMMAND xapi_pad_position ${kind})
    set_tests_properties(xapi_pad_position_${kind} PROPERTIES ENVIRONMENT
      "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;SDL_VIDEODRIVER=dummy;GDL_GLYPHS=auto;GDL_VPAD=${CMAKE_CURRENT_SOURCE_DIR}/tests/vpad_none.txt;SDL_JOYSTICK_HIDAPI=0;SDL_XINPUT_ENABLED=0;SDL_DIRECTINPUT_ENABLED=0;SDL_JOYSTICK_RAWINPUT=0;SDL_JOYSTICK_WGI=0;SDL_JOYSTICK_IOKIT=0;SDL_JOYSTICK_MFI=0;SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x057e/0x2009,0x045e/0x02ea")
  endforeach()
  # Whose pad is whose on live pads (tests/test_pad_slots.c): four virtual
  # pads, pulled and plugged back in, sticks, triggers, the keyboard, rumble,
  # a LAN game's ports and rollback's copy of them. Real pads are kept out
  # as above.
  add_executable(xapi_pad_slots tests/test_pad_slots.c)
  gdl_target_defaults(xapi_pad_slots)
  target_compile_definitions(xapi_pad_slots PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(xapi_pad_slots PRIVATE gdl_xdk_xapi)
  add_test(NAME xapi_pad_slots COMMAND xapi_pad_slots)
  set_tests_properties(xapi_pad_slots PROPERTIES ENVIRONMENT
    "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;SDL_VIDEODRIVER=dummy;GDL_GLYPHS=auto;GDL_VPAD=${CMAKE_CURRENT_SOURCE_DIR}/tests/vpad_none.txt;SDL_JOYSTICK_HIDAPI=0;SDL_XINPUT_ENABLED=0;SDL_DIRECTINPUT_ENABLED=0;SDL_JOYSTICK_RAWINPUT=0;SDL_JOYSTICK_WGI=0;SDL_JOYSTICK_IOKIT=0;SDL_JOYSTICK_MFI=0;SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x057e/0x2009,0x045e/0x02ea")
endif()
# A player's own buttons and keys (bindings.c), on a pretend pad and keyboard
# and a gdl.ini in a temporary folder: remaps as the Buttons page makes them,
# kept and read back, names typed by hand, the words and pictures for them,
# and that no run of remaps leaves a control with nothing to press. No other
# test may set the bindings' variables, which win over the file.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(xapi_bindings tests/test_bindings.c)
  gdl_target_defaults(xapi_bindings)
  target_compile_definitions(xapi_bindings PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(xapi_bindings PRIVATE gdl_xdk_xapi)
  add_test(NAME xapi_bindings COMMAND xapi_bindings)
  set_tests_properties(xapi_bindings PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;SDL_VIDEODRIVER=dummy")
endif()
add_executable(xapi_file tests/test_file.c)
gdl_target_defaults(xapi_file)
target_compile_definitions(xapi_file PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
target_link_libraries(xapi_file PRIVATE gdl_xdk_xapi)
foreach(mode dir image)
  add_test(NAME xapi_file_${mode} COMMAND xapi_file ${mode})
  set_tests_properties(xapi_file_${mode} PROPERTIES ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy")
endforeach()
# Nowhere to put a temporary file, as on a Switch: a disc image's files are
# copied to memory (file.c, temp_file). Windows has no such file in memory.
if(NOT WIN32)
  add_test(NAME xapi_file_image_memory COMMAND xapi_file image)
  set_tests_properties(xapi_file_image_memory PROPERTIES ENVIRONMENT
    "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;GDL_TEMP_FILE=0")
endif()
# A console of a session with a small game in place of the real one, for
# whole sessions without the game's files (tools/scripts/net_rejoin.py). Its
# own net.c, with the test's clock.
add_executable(xapi_session tests/test_session.c net.c)
gdl_target_defaults(xapi_session)
target_compile_definitions(xapi_session PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS
                           SDL_GetPerformanceCounter=session_counter)
target_link_libraries(xapi_session PRIVATE gdl_xdk_xapi)
# Disc images that are cut short or damaged (xiso.c).
gdl_xapi_test(xiso)
gdl_xapi_test(save)
# A save on a full disk leaves the one before (the Switch has no way to refuse a write).
if(NOT NINTENDO_SWITCH)
  gdl_xapi_test(save_full)
  if(WIN32)
    target_sources(xapi_save_full PRIVATE tests/refuse_win.c)
  endif()
endif()
# A full disk, a game closed half way, a damaged save: the last whole one stays.
gdl_xapi_test(save_safety)
# A character from another console: its checks (charrec.c).
gdl_xapi_test(charrec)
# A session's saves in memory, each player's own, saved only by its console (savestore.c).
gdl_xapi_test(store)
# Consoles that want into an online game whose host has changed: the new
# host's answer, and the saves on the disk (net.c on both sides, savestore.c).
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(xapi_net_moved tests/test_net_moved.c tests/net_moved_peer.c)
  gdl_target_defaults(xapi_net_moved)
  target_compile_definitions(xapi_net_moved PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(xapi_net_moved PRIVATE gdl_xdk_xapi)
  foreach(mode back closed new)
    add_test(NAME xapi_net_moved_${mode} COMMAND xapi_net_moved ${mode} "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(xapi_net_moved_${mode} PROPERTIES
      ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;SDL_VIDEODRIVER=dummy" TIMEOUT 60)
  endforeach()
endif()
# Saves bundles: export, import with a backup first, the backups kept (savebundle.c).
gdl_xapi_test(savebundle)
# LAN play's packets: protocol 2's header and the 1,200-byte cap (net_wire.c).
gdl_xapi_test(net)
# Who everyone is waiting for, who left and who came, as each console of a
# LAN session says it (net_who.c): whole sessions between processes here.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_executable(xapi_net_who tests/test_net_who.c)
    gdl_target_defaults(xapi_net_who)
    target_compile_definitions(xapi_net_who PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(xapi_net_who PRIVATE gdl_xdk_xapi)
    add_test(NAME xapi_net_who COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tests/net_who.py"
      $<TARGET_FILE:xapi_net_who>)
  endif()
endif()
# Every way an online room can be refused or lost has its own words (net.c).
gdl_xapi_test(net_refused)
if(WIN32)
  target_link_libraries(xapi_net_refused PRIVATE ws2_32)
endif()
# Packets that lie: net.c itself, over a made-up network and clock.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  gdl_xapi_test(net_packets)
  if(WIN32)
    target_link_libraries(xapi_net_packets PRIVATE ws2_32)
  endif()
endif()
gdl_xapi_test(resume)
# A session's log of final frames, for catching a console up (net_log.c).
gdl_xapi_test(net_log)
# What a network game's host decides (net.c): the delay from the pings and its
# raises, a link's loss, whose game came apart, who should be the host, and
# the readers of addresses, room settings and the public list.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  gdl_xapi_test(net_delay)
endif()
# A network game's pads and frames (net.c): two to four whole consoles in one
# process over a made-up network (tests/net_consoles.h), each net.c compiled
# with its own number. Every console's every final frame has the same players
# and pads through loss, a player or the host leaving, a raised delay, a
# movie. No socket is opened and no time is waited.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  set(net_names "${CMAKE_CURRENT_BINARY_DIR}/net_console/net_console_names.h")
  add_custom_command(OUTPUT "${net_names}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/net_console"
    COMMAND ${CMAKE_COMMAND} "-DNET_C=${CMAKE_CURRENT_SOURCE_DIR}/net.c" "-DOUT=${net_names}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/net_console_names.cmake"
    DEPENDS net.c tests/net_console_names.cmake
    VERBATIM)
  add_custom_target(gdl_net_console_names DEPENDS "${net_names}")
  add_executable(xapi_net_frames tests/test_net_frames.c)
  gdl_target_defaults(xapi_net_frames)
  target_compile_definitions(xapi_net_frames PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(xapi_net_frames PRIVATE gdl_xdk_xapi)
  foreach(i 0 1 2 3)
    add_library(gdl_net_console_${i} OBJECT tests/net_console.c)
    gdl_target_defaults(gdl_net_console_${i})
    target_compile_definitions(gdl_net_console_${i} PRIVATE NET_CONSOLE=${i} SDL_MAIN_HANDLED
                               _CRT_SECURE_NO_WARNINGS)
    target_include_directories(gdl_net_console_${i} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/net_console")
    target_link_libraries(gdl_net_console_${i} PRIVATE gdl_xdk_xapi)
    add_dependencies(gdl_net_console_${i} gdl_net_console_names)
    target_sources(xapi_net_frames PRIVATE $<TARGET_OBJECTS:gdl_net_console_${i}>)
  endforeach()
  add_test(NAME xapi_net_frames COMMAND xapi_net_frames)
  set_tests_properties(xapi_net_frames PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;SDL_VIDEODRIVER=dummy")
endif()
# A LAN or online game that fails to start, then a normal one: every player's
# saves on the disk (net.c with its clock in the test's hands, savestore.c).
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(xapi_net_start tests/test_net_start.c tests/net_start_peer.c)
  gdl_target_defaults(xapi_net_start)
  target_compile_definitions(xapi_net_start PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(xapi_net_start PRIVATE gdl_xdk_xapi)
  foreach(mode host join host-again join-again)
    add_test(NAME xapi_net_start_${mode} COMMAND xapi_net_start ${mode} "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(xapi_net_start_${mode} PROPERTIES
      ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;SDL_VIDEODRIVER=dummy")
  endforeach()
endif()
gdl_xapi_test(timer)
add_test(NAME xapi_timer_live COMMAND xapi_timer live)
set_tests_properties(xapi_timer_live PROPERTIES ENVIRONMENT "GDL_HEADLESS=1;GDL_FIXED_CLOCK=0;SDL_AUDIODRIVER=dummy")
# The frame clock over seconds of play: the game's loop, its wait and its
# swap on a clock and a display the test moves, with vsync off and on, slow
# frames, freezes and the count's wrap (docs/frame-pacing.md). _switch is
# timer.c as the Switch has it, on this host.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  foreach(t xapi_pacing xapi_pacing_switch)
    add_executable(${t} tests/test_pacing.c)
    gdl_target_defaults(${t})
    target_include_directories(${t} PRIVATE "${PROJECT_SOURCE_DIR}/include")
    target_compile_definitions(${t} PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(${t} PRIVATE SDL2::SDL2)
    add_test(NAME ${t} COMMAND ${t})
  endforeach()
  target_compile_definitions(xapi_pacing_switch PRIVATE GDL_TEST_SWITCH)
endif()
