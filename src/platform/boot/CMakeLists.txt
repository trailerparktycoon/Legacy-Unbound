# boot: gdlboot.exe, the game's own x86 code from the decomp's relocatable
# split, over gdlhost.dll (this folder, the XDK modules and the host C
# runtime). 32-bit Windows only. Layout and steps: docs/boot.md.
if(NOT (WIN32 AND GDL_PTR32))
  return()
endif()

include("${PROJECT_SOURCE_DIR}/cmake/xbe.cmake")
if(NOT GDL_XBE_OK)
  message(STATUS "gdl: boot target skipped (needs the player's default.xbe and pip capstone)")
  return()
endif()
message(STATUS "gdl: boot target from ${GDL_XBE}")
# D:\ for the boot tests: the disc extracted by tools/scripts/extract_xiso.py.
set(GDL_DATA_DIR "${PROJECT_SOURCE_DIR}/assets/disc" CACHE PATH "Extracted disc (D:)")

set(GDL_BOOT_DIR "${CMAKE_BINARY_DIR}/boot")
set(GDL_BOOT_GEN "${PROJECT_SOURCE_DIR}/tools/scripts/gen_boot.py")
set(GDL_DECOMP "${GDL_DECOMP_DIR}")

# The import table depends on the names the glue and the lane libraries
# define; the lanes' are read from the built libraries.
file(GLOB GDL_BOOT_SCANNED CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.c")
set(GDL_BOOT_LANES ${GDL_BOOT_XDK_LIBS})
if(TARGET gdl_xdk_texfmt)
  list(APPEND GDL_BOOT_LANES gdl_xdk_texfmt)
endif()
# GDL_FUNCTIONAL_C: the functional C's libraries bind like lanes, and the
# functions it lists are cut from gdlboot.exe.
set(GDL_BOOT_FUNCTIONAL_ARGS)
if(GDL_FUNCTIONAL_C)
  list(APPEND GDL_BOOT_LANES ${GDL_FUNCTIONAL_LIBS})
  set(GDL_BOOT_FUNCTIONAL_ARGS --functional ${GDL_FUNCTIONAL_LISTS})
  message(STATUS "gdl: boot path uses the functional C for ${GDL_FUNCTIONAL_LISTS}")
endif()
set(GDL_BOOT_LANE_FILES)
foreach(lib IN LISTS GDL_BOOT_LANES)
  list(APPEND GDL_BOOT_LANE_FILES "$<TARGET_FILE:${lib}>")
endforeach()

add_custom_command(
  OUTPUT "${GDL_BOOT_DIR}/imports.obj" "${GDL_BOOT_DIR}/plan.json"
  COMMAND ${GDL_PY} "${GDL_BOOT_GEN}" prepare --out "${GDL_BOOT_DIR}" --xbe "${GDL_XBE}"
          --lanes ${GDL_BOOT_LANE_FILES} ${GDL_BOOT_FUNCTIONAL_ARGS}
  DEPENDS "${GDL_XBE}" ${GDL_BOOT_LANES} "${GDL_BOOT_GEN}" ${GDL_BOOT_SCANNED}
          ${GDL_FUNCTIONAL_LISTS}
          "${GDL_DECOMP}/config/xbox/symbols.txt"
          "${CMAKE_CURRENT_SOURCE_DIR}/symbols_fix.txt"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  COMMENT "gen_boot: cut list and import table"
  VERBATIM)
set_source_files_properties("${GDL_BOOT_DIR}/imports.obj" PROPERTIES
  EXTERNAL_OBJECT TRUE GENERATED TRUE)

add_library(gdl_boot SHARED boot.c glue.c autorun.c wide.c "${GDL_BOOT_DIR}/imports.obj")
gdl_target_defaults(gdl_boot)
set_target_properties(gdl_boot PROPERTIES OUTPUT_NAME gdlhost)
target_link_libraries(gdl_boot PRIVATE ${GDL_BOOT_XDK_LIBS} gdl_platform
  ${GDL_FUNCTIONAL_LIBS} legacy_stdio_definitions user32 winmm)

# The game's functions recompiled to C (docs/recomp.md), generated from the
# player's default.xbe under build/<dir>/recomp and never committed. With
# the option on, GDL_RECOMP=1 at run time swaps the C in.
if(GDL_RECOMP)
  set(GDL_RECOMP_DIR "${CMAKE_BINARY_DIR}/recomp")
  set(GDL_RECOMP_GEN "${PROJECT_SOURCE_DIR}/tools/scripts/gen_recomp.py")
  set(GDL_RECOMP_JOBS 32)
  set(GDL_RECOMP_OUT "${GDL_RECOMP_DIR}/rc_table.c" "${GDL_RECOMP_DIR}/rc_decls.h")
  math(EXPR _last "${GDL_RECOMP_JOBS} - 1")
  foreach(n RANGE ${_last})
    if(n LESS 10)
      set(n "0${n}")
    endif()
    list(APPEND GDL_RECOMP_OUT "${GDL_RECOMP_DIR}/rc_gen_${n}.c")
  endforeach()
  add_custom_command(
    OUTPUT ${GDL_RECOMP_OUT}
    COMMAND ${GDL_PY} "${GDL_RECOMP_GEN}" --out "${GDL_RECOMP_DIR}" --xbe "${GDL_XBE}"
            --jobs ${GDL_RECOMP_JOBS}
    DEPENDS "${GDL_XBE}" "${GDL_RECOMP_GEN}" "${GDL_BOOT_GEN}"
            "${GDL_DECOMP}/config/xbox/symbols.txt"
            "${CMAKE_CURRENT_SOURCE_DIR}/symbols_fix.txt"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    COMMENT "gen_recomp: the game's functions as C"
    VERBATIM)
  set(_rc "${PROJECT_SOURCE_DIR}/src/recomp")
  add_library(gdl_recomp STATIC "${_rc}/rc.c" "${_rc}/rc_win32.c" ${GDL_RECOMP_OUT})
  target_include_directories(gdl_recomp PRIVATE "${_rc}" "${GDL_RECOMP_DIR}")
  # Generated code: unused locals and labels are the norm.
  target_compile_options(gdl_recomp PRIVATE /O2 /W0 /bigobj /MP)
  target_link_libraries(gdl_boot PRIVATE gdl_recomp)
  # The installer is reached only by its /ALTERNATENAME'd name.
  target_link_options(gdl_boot PRIVATE /INCLUDE:_gdl_recomp_install)
endif()
# Generated stubs and the table are data and code without SAFESEH records.
target_link_options(gdl_boot PRIVATE /SAFESEH:NO)
target_compile_definitions(gdl_boot PRIVATE _CRT_SECURE_NO_WARNINGS SDL_MAIN_HANDLED)

# gdlboot.exe links against the DLL's import library once the DLL is built.
add_custom_command(TARGET gdl_boot POST_BUILD
  COMMAND ${GDL_PY} "${GDL_BOOT_GEN}" link --out "${GDL_BOOT_DIR}"
          --hostlib "$<TARGET_LINKER_FILE:gdl_boot>" --linker "${CMAKE_LINKER}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:gdl_boot>" "${GDL_BOOT_DIR}"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  COMMENT "gen_boot: split and link gdlboot.exe"
  VERBATIM)

# The first frame comes from InitializeDisplay, before any disc file.
add_test(NAME boot_first_frame COMMAND "${GDL_BOOT_DIR}/gdlboot.exe")
set_tests_properties(boot_first_frame PROPERTIES
  ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;GDL_FRAMES=1;GDL_TIMEOUT=60;GDL_USER_DIR=${GDL_BOOT_DIR}/user"
  LABELS game
  PASS_REGULAR_EXPRESSION "stop: frame limit after 1 frames")
# The functional C against the originals, before main (OFF build only:
# with GDL_FUNCTIONAL_C ON the originals are cut).
if(NOT GDL_FUNCTIONAL_C)
  add_test(NAME boot_fctest COMMAND "${GDL_BOOT_DIR}/gdlboot.exe")
  set_tests_properties(boot_fctest PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;GDL_FCTEST=1;GDL_TIMEOUT=120;GDL_USER_DIR=${GDL_BOOT_DIR}/user"
    LABELS game
    PASS_REGULAR_EXPRESSION "x87 math PASS"
    FAIL_REGULAR_EXPRESSION "FAIL")
endif()
# Logos, skipped movies, title and the attract-mode demo level.
if(EXISTS "${GDL_DATA_DIR}/levels")
  add_test(NAME boot_attract COMMAND "${GDL_BOOT_DIR}/gdlboot.exe")
  set_tests_properties(boot_attract PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;GDL_FRAMES=3000;GDL_TIMEOUT=60;GDL_DISC_DIR=${GDL_DATA_DIR};GDL_USER_DIR=${GDL_BOOT_DIR}/user"
    LABELS game
    PASS_REGULAR_EXPRESSION "stop: frame limit after 3000 frames")
endif()
