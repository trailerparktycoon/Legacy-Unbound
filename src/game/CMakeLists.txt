# gdl_game: the decomp's C, from the generated copy in build/gen.
# Built for the Switch, where every
# function the game reaches must exist as C, and with GDL_GAME_C for 64-bit
# Windows the same way (docs/pc64.md), to reproduce Switch runs on the PC.
# The Win32 PC build keeps the boot path, where the original bytes fill the
# gaps. MSVC stands in for GCC on Windows: the GNU linker flags below have
# MSVC equivalents (/WHOLEARCHIVE, /FORCE:MULTIPLE), dumpbin reads the
# archives for switch_stubs.py, and the forwarders are MASM.
#
# What it calls and nobody defines becomes a generated stub that logs its
# name the first time it runs and stops the game, so the link always
# closes. tools/switch_stubs.py writes the stubs and the worklist
# (switch_stubs.json and .md in the build folder).

# The units the decomp's build compiles (its splits.txt), under build/gen.
# decomp/src also holds drafts and whole-file versions of the same
# functions, which no build uses. The .cpp units are compiled as C++
# without exceptions or RTTI; their headers put the game's functions in
# extern "C" blocks, so they keep the C names symbols.txt gives them. Ones
# that don't build yet are in switch_skip.txt.
set(GDL_GAME_SPLITS "${GDL_DECOMP_DIR}/config/xbox/splits.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GDL_GAME_SPLITS}")
file(STRINGS "${GDL_GAME_SPLITS}" GDL_GAME_UNITS REGEX "^src/[^ :]+\\.(c|cpp):")
set(GDL_GAME_SRCS)
# The data units are there even when the decomp leaves them out:
# gen_game.py makes them from the player's files (docs/data-at-runtime.md).
foreach(unit IN LISTS GDL_GAME_UNITS)
  string(REGEX REPLACE ":.*$" "" rel "${unit}")
  if(EXISTS "${GDL_DECOMP_DIR}/${rel}" OR rel MATCHES "^src/r?data/.*\\.c$")
    list(APPEND GDL_GAME_SRCS "${GDL_GEN_DIR}/${rel}")
  endif()
endforeach()
list(REMOVE_DUPLICATES GDL_GAME_SRCS)
# Units that don't build for aarch64 yet (switch_skip.txt).
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/switch_skip.txt")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/switch_skip.txt" GDL_GAME_SKIP REGEX "^src/")
foreach(line IN LISTS GDL_GAME_SKIP)
  string(REGEX REPLACE "[ \t]*#.*$" "" rel "${line}")
  list(REMOVE_ITEM GDL_GAME_SRCS "${GDL_GEN_DIR}/${rel}")
endforeach()
set_source_files_properties(${GDL_GAME_SRCS} PROPERTIES GENERATED TRUE)
# Units that #include another .c or .cpp (items.15b.c includes items.15.c,
# a dozen include audio_whole.c). MSBuild's include tracking leaves out a
# file that is itself a compiled source in the project, so on the pc64
# build the includer's .obj went stale when only the included file
# changed. Make's dependency scan does follow them. The Visual Studio
# generator ignores OBJECT_DEPENDS on compiled sources, so for MSVC the
# edges, followed through nested includes, go to a list that a step
# before gdl_game's compile reads (tools/scripts/touch_includers.cmake):
# an includer older than a file it includes is touched, and MSBuild then
# rebuilds it as a changed source. The scan reads GDL_DECOMP_DIR, where
# gen_game.py copies from; a new such #include is picked up at the next
# configure (a splits.txt change, or any cmake run).
set(GDL_GAME_INCLUDE_EDGES)
if(MSVC)
  foreach(src IN LISTS GDL_GAME_SRCS)
    file(RELATIVE_PATH rel "${GDL_GEN_DIR}" "${src}")
    set(todo "${rel}")
    set(seen)
    set(deps)
    while(todo)
      list(POP_FRONT todo cur)
      if(NOT EXISTS "${GDL_DECOMP_DIR}/${cur}")
        continue()
      endif()
      file(STRINGS "${GDL_DECOMP_DIR}/${cur}" incs
           REGEX "^[ \t]*#[ \t]*include[ \t]+\"[^\"]+\\.(c|cpp)\"")
      get_filename_component(dir "${cur}" DIRECTORY)
      foreach(inc IN LISTS incs)
        string(REGEX REPLACE "^[^\"]*\"([^\"]+)\".*$" "\\1" f "${inc}")
        get_filename_component(f "${GDL_DECOMP_DIR}/${dir}/${f}" ABSOLUTE)
        file(RELATIVE_PATH f "${GDL_DECOMP_DIR}" "${f}")
        if(NOT f IN_LIST seen)
          list(APPEND seen "${f}")
          list(APPEND todo "${f}")
          list(APPEND deps "${GDL_GEN_DIR}/${f}")
        endif()
      endforeach()
    endwhile()
    if(deps)
      list(JOIN deps "|" deps)
      string(APPEND GDL_GAME_INCLUDE_EDGES "${src}|${deps}\n")
    endif()
  endforeach()
endif()
set(GDL_GAME_CPP_SRCS ${GDL_GAME_SRCS})
list(FILTER GDL_GAME_CPP_SRCS INCLUDE REGEX "\\.cpp$")
if(MSVC)
  set(GDL_GAME_NOEXC "/EHs-c-;/GR-;/D_HAS_EXCEPTIONS=0")
else()
  set(GDL_GAME_NOEXC "-fno-exceptions;-fno-rtti")
endif()
set_source_files_properties(${GDL_GAME_CPP_SRCS} PROPERTIES COMPILE_OPTIONS "${GDL_GAME_NOEXC}")
if(NOT GDL_GAME_SRCS)
  message(STATUS "gdl: decomp/src has no C; gdl_game skipped")
  return()
endif()

add_library(gdl_game STATIC ${GDL_GAME_SRCS})
gdl_target_defaults(gdl_game)
target_include_directories(gdl_game PRIVATE "${GDL_GEN_DIR}/include")
# Game code as the decomp writes it: the original compiler took these.
# -fpermissive: GCC 14 makes implicit declarations and pointer type
# mismatches errors, which the original compiler only warned about.
# MSVC takes them as warnings anyway; /bigobj for the largest data units.
if(MSVC)
  target_compile_options(gdl_game PRIVATE /w /bigobj)
  target_compile_definitions(gdl_game PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(gdl_game PRIVATE -w -fpermissive)
endif()
add_dependencies(gdl_game gdl_gen)
if(GDL_GAME_INCLUDE_EDGES)
  set(GDL_GAME_EDGES_FILE "${CMAKE_CURRENT_BINARY_DIR}/gdl_game_include_edges.txt")
  file(WRITE "${GDL_GAME_EDGES_FILE}" "${GDL_GAME_INCLUDE_EDGES}")
  add_custom_target(gdl_game_includers
    COMMAND "${CMAKE_COMMAND}" -DEDGES=${GDL_GAME_EDGES_FILE}
            -P "${PROJECT_SOURCE_DIR}/tools/scripts/touch_includers.cmake"
    COMMENT "gdl_game: units whose included .c changed")
  add_dependencies(gdl_game_includers gdl_gen)
  add_dependencies(gdl_game gdl_game_includers)
endif()

# The functions fakelib.h folds the PS2 SDK calls onto, with the bodies it
# documents (fakelib_folded.c). The port defines them, so they get no stub.
# fatal_log.c is the fatal-error screen (bulletproof_printf) as a log line.
add_library(gdl_game_fakelib STATIC fakelib_folded.c fakelib_files.c fatal_log.c)
gdl_target_defaults(gdl_game_fakelib)
if(MSVC)
  target_compile_definitions(gdl_game_fakelib PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
# Port definitions over the platform's pads (g3d_pads.c), for the NRO only:
# gdl_game_link keeps every section, where pad.c would drag SDL and Mesa's
# unused objects in, so it links the generated stub for the same name. In
# the NRO this library comes before the stubs and wins.
add_library(gdl_game_pads STATIC g3d_pads.c)
gdl_target_defaults(gdl_game_pads)
target_include_directories(gdl_game_pads PRIVATE "${PROJECT_SOURCE_DIR}/include")

# The model files in the host layout (model_expand.c defines SetupModel,
# which has no C in the decomp yet), from field tables generated out of the
# decomp's headers (tools/scripts/gen_layouts.py). NRO only, before the
# stubs, like gdl_game_pads.
set(GDL_LAYOUTS_C "${CMAKE_CURRENT_BINARY_DIR}/layouts.c")
set(GDL_LAYOUTS_TOOL "${PROJECT_SOURCE_DIR}/tools/scripts/gen_layouts.py")
add_custom_command(
  OUTPUT "${GDL_LAYOUTS_C}"
  COMMAND ${GDL_PY} "${GDL_LAYOUTS_TOOL}" --include "${GDL_GEN_DIR}/include"
          --out "${GDL_LAYOUTS_C}"
          shared/mb_model.h:MODELHEADER shared/mb_model.h:ROMTEX mb/mb_objects.h:ROMOBJECT
  DEPENDS gdl_gen "${GDL_LAYOUTS_TOOL}"
  COMMENT "gen_layouts: model struct layouts"
  VERBATIM)
# The node-tree trace wraps two game functions with GNU ld's --wrap, which
# the MSVC linker has no form of, so it is GCC only.
if(MSVC)
  add_library(gdl_game_models STATIC model_expand.c player_watch.c gfx_menu.c buttons_menu.c game_wide.c wide_hold.c "${GDL_LAYOUTS_C}")
else()
  add_library(gdl_game_models STATIC model_expand.c mbtree_trace.c player_watch.c gfx_menu.c buttons_menu.c game_wide.c wide_hold.c
    "${GDL_LAYOUTS_C}")
endif()
gdl_target_defaults(gdl_game_models)
target_include_directories(gdl_game_models PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${GDL_GEN_DIR}/include" "${PROJECT_SOURCE_DIR}/include")
if(NOT MSVC)
  target_compile_options(gdl_game_models PRIVATE -fpermissive)
endif()
add_dependencies(gdl_game_models gdl_gen)

# The state hash for cross-build determinism checks (statehash.c,
# GDL_STATEHASH, docs/statehash.md): reads the players, enemies and items
# through the decomp's headers, so it needs the generated include tree.
add_library(gdl_game_statehash STATIC statehash.c)
gdl_target_defaults(gdl_game_statehash)
target_include_directories(gdl_game_statehash PRIVATE "${GDL_GEN_DIR}/include")
if(MSVC)
  target_compile_definitions(gdl_game_statehash PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(gdl_game_statehash PRIVATE -fpermissive)
endif()
add_dependencies(gdl_game_statehash gdl_gen)

# The start screen and LAN lobby (net_screen.c, docs/netplay.md), drawn
# with the launcher's 2D code and fonts (launcher/ui_*.c), which are built
# into the game.
set(GDL_UI_FONTS_C "${CMAKE_CURRENT_BINARY_DIR}/game_fonts.c")
add_custom_command(OUTPUT "${GDL_UI_FONTS_C}"
  COMMAND ${GDL_PY} "${PROJECT_SOURCE_DIR}/tools/scripts/embed_files.py" "${GDL_UI_FONTS_C}"
          "font_regular=${PROJECT_SOURCE_DIR}/launcher/fonts/Lato-Regular.ttf"
          "font_bold=${PROJECT_SOURCE_DIR}/launcher/fonts/Lato-Bold.ttf"
          "font_display=${PROJECT_SOURCE_DIR}/launcher/fonts/NewRocker-Regular.ttf"
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/scripts/embed_files.py"
  COMMENT "Embedding the start screen's fonts"
  VERBATIM)
add_library(gdl_game_netscreen STATIC net_screen.c
  "${PROJECT_SOURCE_DIR}/launcher/ui_draw.c" "${PROJECT_SOURCE_DIR}/launcher/ui_font.c"
  "${PROJECT_SOURCE_DIR}/launcher/ui_scene.c" "${PROJECT_SOURCE_DIR}/launcher/ui_net.c" "${GDL_UI_FONTS_C}")
target_include_directories(gdl_game_netscreen PRIVATE "${PROJECT_SOURCE_DIR}/launcher"
  "${PROJECT_SOURCE_DIR}/src/platform/gl" "${PROJECT_SOURCE_DIR}/include")
# The Switch's update offer (docs/updater.md) uses the updater's core.
target_link_libraries(gdl_game_netscreen PRIVATE SDL2::SDL2 gdl_update)
if(MSVC)
  target_compile_definitions(gdl_game_netscreen PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_link_libraries(gdl_game_netscreen PRIVATE m)
endif()

# The worklist and the stubs, from the archives' symbols. Every library
# that defines game-called names belongs here, or its names get stubs that
# win the link: texfmt's XGSwizzleRect was stubbed on hardware run 17.
set(GDL_STUBS_DIR "${CMAKE_BINARY_DIR}/switch-stubs")
set(GDL_STUBS_LIBS gdl_platform gdl_xdk_gfx gdl_xdk_texfmt gdl_xdk_audio gdl_xdk_xapi
    gdl_functional_crtstr gdl_functional_x87math gdl_game_fakelib gdl_game_models)
set(GDL_STUBS_LIB_FILES "$<TARGET_FILE:gdl_game>")
set(GDL_STUBS_PLATFORM_FILES)
foreach(lib IN LISTS GDL_STUBS_LIBS)
  if(TARGET ${lib})
    list(APPEND GDL_STUBS_LIB_FILES "$<TARGET_FILE:${lib}>")
    if(lib MATCHES "^gdl_(platform|xdk_)")
      list(APPEND GDL_STUBS_PLATFORM_FILES "$<TARGET_FILE:${lib}>")
    endif()
  endif()
endforeach()
set(GDL_STUBS_TOOL "${PROJECT_SOURCE_DIR}/tools/scripts/switch_stubs.py")
if(MSVC)
  # dumpbin sits next to cl; switch_stubs.py finds the C runtime's
  # libraries from there and the Windows SDK.
  get_filename_component(GDL_CL_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
  set(GDL_STUBS_NM "${GDL_CL_DIR}/dumpbin.exe")
  set(GDL_STUBS_TOOLCHAIN msvc)
  set(GDL_FORWARD_SRC "${GDL_STUBS_DIR}/forward.asm")
  # An AddressSanitizer build (/fsanitize=address in the C or C++ flags):
  # switch_stubs.py then reads the ASan runtime's libraries too, so the
  # __asan_* names aren't stubbed. Other builds pass nothing new.
  set(GDL_STUBS_ASAN)
  string(TOUPPER "${CMAKE_BUILD_TYPE}" GDL_BT)
  foreach(v CMAKE_C_FLAGS CMAKE_CXX_FLAGS CMAKE_C_FLAGS_${GDL_BT} CMAKE_CXX_FLAGS_${GDL_BT}
            CMAKE_C_FLAGS_RELWITHDEBINFO CMAKE_CXX_FLAGS_RELWITHDEBINFO
            CMAKE_C_FLAGS_DEBUG CMAKE_CXX_FLAGS_DEBUG)
    if("${${v}}" MATCHES "[-/]fsanitize=address")
      set(GDL_STUBS_ASAN --asan)
    endif()
  endforeach()
else()
  set(GDL_STUBS_NM "${CMAKE_NM}")
  set(GDL_STUBS_TOOLCHAIN gnu)
  set(GDL_FORWARD_SRC "${GDL_STUBS_DIR}/forward.c")
endif()
add_custom_command(
  OUTPUT "${GDL_STUBS_DIR}/stubs.c" "${GDL_FORWARD_SRC}" "${GDL_STUBS_DIR}/forward_check.c"
         "${GDL_STUBS_DIR}/datafill_table.c" "${GDL_STUBS_DIR}/datafill_layouts.c"
         "${GDL_STUBS_DIR}/datafill_checks.cpp"
         "${GDL_STUBS_DIR}/link.json" "${GDL_STUBS_DIR}/switch_stubs.json"
         "${GDL_STUBS_DIR}/switch_stubs.md"
  COMMAND ${GDL_PY} "${GDL_STUBS_TOOL}" link
          --out "${GDL_STUBS_DIR}" --nm "${GDL_STUBS_NM}" --toolchain ${GDL_STUBS_TOOLCHAIN}
          ${GDL_STUBS_ASAN}
          --game "$<TARGET_FILE:gdl_game>"
          --libs ${GDL_STUBS_LIB_FILES} --platform ${GDL_STUBS_PLATFORM_FILES}
          --gen "${GDL_GEN_DIR}"
  COMMAND ${GDL_PY} "${GDL_STUBS_TOOL}" report
          --out "${GDL_STUBS_DIR}" --link "${GDL_STUBS_DIR}/link.json"
  DEPENDS gdl_game ${GDL_STUBS_LIBS} "${GDL_STUBS_TOOL}" "${GDL_LAYOUTS_TOOL}"
          "${CMAKE_CURRENT_SOURCE_DIR}/data_overrides.txt"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  COMMENT "switch_stubs: what gdl_game calls and nobody defines"
  VERBATIM)
# One target runs it; the libraries below and gdl depend on it, so a
# parallel build (Visual Studio's in particular) doesn't run it once per
# library at the same time.
add_custom_target(gdl_game_stubs_gen DEPENDS "${GDL_STUBS_DIR}/stubs.c" "${GDL_FORWARD_SRC}"
  "${GDL_STUBS_DIR}/forward_check.c" "${GDL_STUBS_DIR}/datafill_table.c"
  "${GDL_STUBS_DIR}/datafill_layouts.c" "${GDL_STUBS_DIR}/datafill_checks.cpp")
add_library(gdl_game_stubs STATIC "${GDL_STUBS_DIR}/stubs.c" stub_log.c)
gdl_target_defaults(gdl_game_stubs)
# The struct data stubs' layouts (datafill.c), offsetof over the decomp's
# headers, so it needs the generated include tree, and the C++ checks of
# data_overrides.txt's field lists against the decomp's types. NRO only.
add_library(gdl_game_dlayouts STATIC "${GDL_STUBS_DIR}/datafill_layouts.c"
  "${GDL_STUBS_DIR}/datafill_checks.cpp")
set_source_files_properties("${GDL_STUBS_DIR}/datafill_checks.cpp" PROPERTIES
  COMPILE_OPTIONS "${GDL_GAME_NOEXC}")
gdl_target_defaults(gdl_game_dlayouts)
target_include_directories(gdl_game_dlayouts PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${GDL_GEN_DIR}/include")
if(MSVC)
  target_compile_options(gdl_game_dlayouts PRIVATE /w)
else()
  target_compile_options(gdl_game_dlayouts PRIVATE -w)
endif()
# The game's plain names for the platform's gdl_ functions: trampolines in
# the NRO, stubs in the link check (switch_stubs.py says why).
add_library(gdl_game_forward STATIC "${GDL_FORWARD_SRC}")
gdl_target_defaults(gdl_game_forward)
add_library(gdl_game_forward_check STATIC "${GDL_STUBS_DIR}/forward_check.c")
gdl_target_defaults(gdl_game_forward_check)

foreach(t gdl_game_stubs gdl_game_dlayouts gdl_game_forward gdl_game_forward_check)
  add_dependencies(${t} gdl_game_stubs_gen)
endforeach()

# Proof that the game links: every gdl_game object, the port's game-side
# libraries and the stubs, with nothing left undefined. Not an NRO; it
# isn't run. The platform layer stands in as placeholders (below).
add_executable(gdl_game_link link_check.c)
gdl_target_defaults(gdl_game_link)
# No platform layer here: forward_check.c has a placeholder for each
# platform name the game side uses (switch_stubs.py says why).
# The game has C runtime functions of its own (mb/vsprintf.c's sprintf),
# which newlib (or the MSVC runtime) also defines. The game's come first and
# win, as on the Xbox.
if(MSVC)
  target_link_libraries(gdl_game_link PRIVATE gdl_game gdl_game_fakelib gdl_game_models
    gdl_game_stubs
    gdl_game_forward_check gdl_functional_crtstr gdl_functional_x87math legacy_stdio_definitions)
  # /OPT:NOREF keeps every game section, as --no-gc-sections does.
  target_link_options(gdl_game_link PRIVATE "/WHOLEARCHIVE:$<TARGET_FILE:gdl_game>"
    /FORCE:MULTIPLE /OPT:NOREF /IGNORE:4006,4088)
else()
  # The toolchain has no WHOLE_ARCHIVE feature, so the GNU linker's flags.
  target_link_libraries(gdl_game_link PRIVATE
    -Wl,--whole-archive gdl_game -Wl,--no-whole-archive gdl_game_fakelib gdl_game_models
    gdl_game_stubs gdl_game_forward_check gdl_functional_crtstr gdl_functional_x87math)
  target_link_options(gdl_game_link PRIVATE "LINKER:--allow-multiple-definition"
    # Its main calls nothing, so without this the linker would drop every
    # game section, and the undefined names in them, before checking.
    "LINKER:--no-gc-sections")
endif()

# The Switch gdl NRO runs the game: main.c
# calls gdl_game_main (entry.c) once the platform layer is up. Every
# gdl_game object goes in, so the stubs fire for whatever has no C.
if(TARGET gdl)
  # The data stubs' bytes from the player's XBE at start-up (datafill.c).
  # The table declares every game symbol as char[], which GCC warns about
  # for the C runtime's names: it only takes their addresses.
  # The data units' values from the XBE with GDL_DATA_AT_RUNTIME, or their
  # check with GDL_DATA_VERIFY (datarun.c; datarun_table.c from gen_game.py).
  target_sources(gdl PRIVATE entry.c datafill.c datarun.c watchdog.c "${GDL_STUBS_DIR}/datafill_table.c"
    "${GDL_DATARUN_TABLE}")
  set_source_files_properties("${GDL_DATARUN_TABLE}" PROPERTIES GENERATED TRUE)
  target_include_directories(gdl PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_compile_definitions(gdl PRIVATE GDL_GAME=1)
  add_dependencies(gdl gdl_game_stubs_gen)
  # gdl_movie_play is PlayVQMovie (src/platform/movie), ahead of the stubs
  # like gdl_game_pads, so it wins over the stub of the same name.
  set(GDL_GAME_LIBS gdl_game_netscreen gdl_update gdl_game_statehash gdl_game_fakelib gdl_game_pads gdl_movie_play
      gdl_game_models gdl_game_dlayouts
      gdl_game_stubs gdl_game_forward gdl_functional_crtstr gdl_functional_x87math)
  if(MSVC)
    # The Switch's crash report as a Windows exception filter, and the low
    # 4 GB reserved (win_crash.c).
    target_sources(gdl PRIVATE win_crash.c)
    set_source_files_properties("${GDL_STUBS_DIR}/datafill_table.c" PROPERTIES
      GENERATED TRUE COMPILE_OPTIONS "/w;/Oi-")
    target_compile_definitions(gdl PRIVATE _CRT_SECURE_NO_WARNINGS)
    # legacy_stdio_definitions: the UCRT keeps vsprintf and the rest inline in
    # its headers; the game calls them as functions.
    target_link_libraries(gdl PRIVATE gdl_game ${GDL_GAME_LIBS} dbghelp legacy_stdio_definitions)
    # The libraries come in that order, so gdl_game_pads wins over the stub
    # for the same name, as on the Switch.
    target_link_options(gdl PRIVATE "/WHOLEARCHIVE:$<TARGET_FILE:gdl_game>" /FORCE:MULTIPLE
      /IGNORE:4006,4088 /HIGHENTROPYVA /DYNAMICBASE)
  else()
    set_source_files_properties("${GDL_STUBS_DIR}/datafill_table.c" PROPERTIES
      GENERATED TRUE COMPILE_OPTIONS "-w;-fno-builtin")
    target_link_libraries(gdl PRIVATE
      -Wl,--whole-archive gdl_game -Wl,--no-whole-archive ${GDL_GAME_LIBS})
    target_link_options(gdl PRIVATE "LINKER:--allow-multiple-definition"
      # The node-tree trace (mbtree_trace.c, GDL_TRACE_MBTREE=1).
      "LINKER:--wrap=MBNodeOrder" "LINKER:--wrap=MBNewNode"
      # The watchdog's MBEndFrame breadcrumb (watchdog.c).
      "LINKER:--wrap=MBEndFrame")
  endif()
endif()
