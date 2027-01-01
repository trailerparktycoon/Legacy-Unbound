# The old saves' programs (docs/old-saves.md), for the check here
# (CMakeLists.txt) and for the writer in a release's own build
# (release.cmake). They need nothing of the player's: gdl_gen's copy of the
# game's code, the port's xapi library, and the platform's.
set(GDL_OLD_SAVES_DIR "${CMAKE_CURRENT_LIST_DIR}")

# The game's own save code as a program sees it on this compiler, with the
# flags src/game builds it with.
function(gdl_old_saves_program target)
  cmake_parse_arguments(P "" "" "SOURCES;GAME" ${ARGN})
  set(srcs)
  foreach(f IN LISTS P_SOURCES P_GAME)
    list(APPEND srcs "${GDL_OLD_SAVES_DIR}/${f}")
  endforeach()
  add_executable(${target} ${srcs})
  gdl_target_defaults(${target})
  target_include_directories(${target} PRIVATE "${GDL_OLD_SAVES_DIR}" "${PROJECT_SOURCE_DIR}/src/platform"
    "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
  target_compile_definitions(${target} PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  set(game_flags)
  if(MSVC)
    list(APPEND game_flags /w)
  elseif(CMAKE_C_COMPILER_ID MATCHES "Clang")
    # The Mac's headers make sprintf and strncpy macros when they are
    # fortified, which the game's own prototypes for them don't survive.
    list(APPEND game_flags -w -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
      -Wno-error=implicit-function-declaration -Wno-error=implicit-int
      -Wno-error=incompatible-function-pointer-types -Wno-error=int-conversion
      -Wno-error=incompatible-pointer-types)
  else()
    list(APPEND game_flags -w -fpermissive)
  endif()
  foreach(f IN LISTS P_GAME)
    set_source_files_properties("${GDL_OLD_SAVES_DIR}/${f}" PROPERTIES
      COMPILE_OPTIONS "${game_flags}" INCLUDE_DIRECTORIES "${GDL_GEN_DIR};${GDL_GEN_DIR}/include")
  endforeach()
  if(P_GAME)
    add_dependencies(${target} gdl_gen)
    # The PS2's memory card calls, which do nothing, in a unit of their own
    # as in the game: clang drops the code after them once it sees that they
    # never fill what the game tests next.
    target_sources(${target} PRIVATE "${PROJECT_SOURCE_DIR}/src/game/fakelib_folded.c")
  endif()
  target_link_libraries(${target} PRIVATE gdl_xdk_xapi gdl_platform)
  if(MSVC)
    # The game's own prototype for sprintf, which the C runtime has inline.
    target_link_libraries(${target} PRIVATE legacy_stdio_definitions)
  endif()
endfunction()

# config.c as each platform's build has it (settings.c): old_settings_pc
# (Windows and Linux), _mac, _switch and _android.
function(gdl_old_settings_programs)
  foreach(as IN ITEMS pc mac switch android)
    gdl_old_saves_program(old_settings_${as} SOURCES settings.c)
    string(TOUPPER "${as}" macro)
    target_compile_definitions(old_settings_${as} PRIVATE "AS_${macro}")
    # #undef of a compiler's own macro.
    if(NOT MSVC)
      target_compile_options(old_settings_${as} PRIVATE -Wno-builtin-macro-redefined)
    endif()
  endforeach()
endfunction()
