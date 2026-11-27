# gdlrc: the game's recompiled C on a 64-bit host over the XDK lanes, with
# its memory in a window of its own (docs/recomp.md): gdlrc.exe on Windows
# x64, gdlrc.nro on the Switch. The Win32 boot path links the same C into
# gdlhost.dll instead (src/platform/boot).
if(NOT (GDL_RECOMP AND NOT GDL_PTR32 AND (WIN32 OR NINTENDO_SWITCH)))
  return()
endif()
include("${PROJECT_SOURCE_DIR}/cmake/xbe.cmake")
if(NOT GDL_XBE_OK)
  message(STATUS "gdl: gdlrc skipped (needs the player's default.xbe and pip capstone)")
  return()
endif()
message(STATUS "gdl: gdlrc (64-bit recompiled C) from ${GDL_XBE}")
set(GDL_DATA_DIR "${PROJECT_SOURCE_DIR}/assets/disc" CACHE PATH "Extracted disc (D:)")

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
  DEPENDS "${GDL_XBE}" "${GDL_RECOMP_GEN}" "${PROJECT_SOURCE_DIR}/tools/scripts/gen_boot.py"
          "${GDL_DECOMP_DIR}/config/xbox/symbols.txt"
          "${PROJECT_SOURCE_DIR}/src/platform/boot/symbols_fix.txt"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  COMMENT "gen_recomp: the game's functions as C"
  VERBATIM)

# The generated C: memory through the window (RC_MEM_BASE).
if(NINTENDO_SWITCH)
  set(GDL_RC_OS rc_os_nx.c)
else()
  set(GDL_RC_OS rc_os_win.c)
endif()
add_library(gdl_recomp64 STATIC rc.c rc_x64.c ${GDL_RC_OS} ${GDL_RECOMP_OUT})
gdl_target_defaults(gdl_recomp64)
target_include_directories(gdl_recomp64 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${GDL_RECOMP_DIR}")
target_compile_definitions(gdl_recomp64 PUBLIC RC_MEM_BASE=rc_mem)
option(GDL_RC_LTO "gdlrc on the Switch: link-time optimisation of the generated C" OFF)
option(GDL_RC_LTO "gdlrc on the Switch: link-time optimisation of the generated C" OFF)
option(GDL_RC_TRACK_FN "gdlrc: keep the running function for GDL_RC_SAMPLE on hosts without thread contexts" OFF)
if(GDL_RC_TRACK_FN)
  target_compile_definitions(gdl_recomp64 PUBLIC RC_TRACK_FN=1)
endif()
option(GDL_RC_COUNT_CALLS "gdlrc: count each generated function's calls (printed at the stop)" OFF)
if(GDL_RC_COUNT_CALLS)
  target_compile_definitions(gdl_recomp64 PUBLIC RC_COUNT_CALLS=1)
endif()
# Generated code: unused locals and labels are the norm. No FMA
# contraction: the x87 rounded every product (gdl_target_defaults gives
# GCC -ffp-contract=off).
if(MSVC)
  target_compile_options(gdl_recomp64 PRIVATE /O2 /W0 /bigobj /MP /fp:precise)
else()
  target_compile_options(gdl_recomp64 PRIVATE -O2 -w -ffp-contract=off -fno-strict-aliasing)
endif()
target_link_libraries(gdl_recomp64 PUBLIC ${GDL_BOOT_XDK_LIBS})

# Wrappers for the lane functions, from include/xdk/*.h and the lanes.
set(GDL_WRAPS "${GDL_RECOMP_DIR}/rc_wraps.c")
set(GDL_WRAP_LANES ${GDL_BOOT_XDK_LIBS})
if(TARGET gdl_xdk_texfmt)
  list(APPEND GDL_WRAP_LANES gdl_xdk_texfmt)
endif()
set(GDL_WRAP_LIBS)
foreach(lib IN LISTS GDL_WRAP_LANES)
  list(APPEND GDL_WRAP_LIBS "$<TARGET_FILE:${lib}>")
endforeach()
file(GLOB GDL_XDK_HEADERS CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/include/xdk/*.h")
add_custom_command(
  OUTPUT "${GDL_WRAPS}"
  COMMAND ${GDL_PY} "${PROJECT_SOURCE_DIR}/tools/scripts/gen_rc_wraps.py"
          --out "${GDL_WRAPS}" --lanes ${GDL_WRAP_LIBS}
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/scripts/gen_rc_wraps.py" ${GDL_XDK_HEADERS}
          "${CMAKE_CURRENT_SOURCE_DIR}/rc_wrap_x64.c" ${GDL_WRAP_LANES}
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  COMMENT "gen_rc_wraps: import wrappers"
  VERBATIM)

add_executable(gdlrc rc_host.c rc_wrap_x64.c rc_hand_x64.c rc_wide_x64.c "${GDL_WRAPS}")
gdl_target_defaults(gdlrc)
target_link_libraries(gdlrc PRIVATE gdl_recomp64 gdl_platform)
if(WIN32)
  target_link_libraries(gdlrc PRIVATE winmm dbghelp)
endif()
target_compile_definitions(gdlrc PRIVATE _CRT_SECURE_NO_WARNINGS SDL_MAIN_HANDLED)
if(NOT NINTENDO_SWITCH)
  # The PC run reads the build's own copy; the Switch reads the disc's.
  target_compile_definitions(gdlrc PRIVATE "GDL_XBE_DEFAULT=\"${GDL_XBE}\"")
endif()

if(NINTENDO_SWITCH AND GDL_RC_LTO)
  # Link-time optimisation, so the game's many tiny functions (the VU0
  # math is called 50 million times in the pad replay) can be inlined
  # across the generated files.
  set_property(TARGET gdl_recomp64 gdlrc PROPERTY INTERPROCEDURAL_OPTIMIZATION ON)
endif()

if(NINTENDO_SWITCH AND GDL_RC_LTO)
  # Link-time optimisation, so the game's many tiny functions (the VU0
  # math is called 50 million times in the pad replay) can be inlined
  # across the generated files.
  set_property(TARGET gdl_recomp64 gdlrc PROPERTY INTERPROCEDURAL_OPTIMIZATION ON)
endif()

if(NINTENDO_SWITCH)
  # The player's disc holds default.xbe (D:\default.xbe); nothing of the
  # game goes in the NRO's romfs.
  nx_generate_nacp(gdlrc.nacp NAME "Legacy Unbound (recompiled)" AUTHOR "Legacy Unbound"
                   VERSION "0.1.0")
  nx_create_nro(gdlrc NACP gdlrc.nacp)
  return()
endif()

add_test(NAME rc64_first_frame COMMAND gdlrc)
set_tests_properties(rc64_first_frame PROPERTIES
  ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy;GDL_FRAMES=1;GDL_TIMEOUT=120"
  LABELS game
  PASS_REGULAR_EXPRESSION "stop: frame limit after 1 frames")
