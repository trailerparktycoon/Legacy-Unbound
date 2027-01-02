# The movie player (docs/movies.md): the decoder over a small LGPL FFmpeg
# (gdl_movie) and the game's PlayVQMovie over it (gdl_movie_play), for the
# 64-bit builds that run the decomp's C (gdl.nro, pc64's gdl.exe).
#
# FFmpeg comes from tools/scripts/build_ffmpeg.py, which builds the pinned
# release into build/ffmpeg/<target> the first time and reuses it after.
# -DGDL_FFMPEG_DIR=<install folder> takes another build of it instead, and
# -DGDL_FFMPEG=OFF builds without one: every movie is then skipped.
option(GDL_FFMPEG "Movies: decode them with the port's LGPL FFmpeg build" ON)
set(GDL_FFMPEG_DIR "" CACHE PATH "An install of the port's FFmpeg build (empty: build it)")

if(NINTENDO_SWITCH)
  set(GDL_FFMPEG_TARGET switch)
elseif(GDL_LINUX)
  set(GDL_FFMPEG_TARGET linux)
elseif(GDL_MACOS)
  set(GDL_FFMPEG_TARGET macos)
elseif(GDL_ANDROID)
  set(GDL_FFMPEG_TARGET android)
else()
  set(GDL_FFMPEG_TARGET pc64)
endif()
set(GDL_FFMPEG_PREFIX "")
set(_ff_extra)
if(GDL_ANDROID)
  set(_ff_extra --ndk "${CMAKE_ANDROID_NDK}")
endif()
if(GDL_FFMPEG)
  if(GDL_FFMPEG_DIR)
    set(GDL_FFMPEG_PREFIX "${GDL_FFMPEG_DIR}")
  else()
    set(_ff_top "${PROJECT_SOURCE_DIR}/build/ffmpeg")
    message(STATUS "gdl: FFmpeg for the movies (build/ffmpeg/${GDL_FFMPEG_TARGET}; minutes the first time)")
    execute_process(
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/scripts/build_ffmpeg.py"
              --target ${GDL_FFMPEG_TARGET} --out "${_ff_top}" ${_ff_extra}
      RESULT_VARIABLE _ff_rc
      OUTPUT_VARIABLE _ff_out
      ERROR_VARIABLE _ff_out)
    if(_ff_rc EQUAL 0)
      set(GDL_FFMPEG_PREFIX "${_ff_top}/${GDL_FFMPEG_TARGET}")
    else()
      string(REGEX REPLACE "^.*\n([^\n]+)\n*$" "\\1" _ff_last "${_ff_out}")
      message(WARNING "gdl: no FFmpeg (${_ff_last}); movies are skipped in this build")
    endif()
  endif()
endif()

set(GDL_FFMPEG_LIBS)
set(GDL_FFMPEG_DLLS)
if(GDL_FFMPEG_PREFIX)
  foreach(lib avformat avcodec swresample avutil)
    find_library(GDL_FF_${lib} NAMES ${lib} PATHS "${GDL_FFMPEG_PREFIX}/lib" "${GDL_FFMPEG_PREFIX}/bin"
                 NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
    if(NOT GDL_FF_${lib})
      message(WARNING "gdl: ${lib} not in ${GDL_FFMPEG_PREFIX}; movies are skipped in this build")
      set(GDL_FFMPEG_LIBS)
      break()
    endif()
    list(APPEND GDL_FFMPEG_LIBS "${GDL_FF_${lib}}")
  endforeach()
  if(WIN32)
    file(GLOB GDL_FFMPEG_DLLS "${GDL_FFMPEG_PREFIX}/bin/*.dll")
  elseif(GDL_ANDROID)
    # Beside libmain.so, where Gradle packages the build's .so files from
    # (lib/arm64-v8a in the APK): gdl_movie_copy_dlls below.
    file(GLOB GDL_FFMPEG_DLLS "${GDL_FFMPEG_PREFIX}/lib/*.so")
  endif()
endif()
# For gdl_movie_copy_dlls, called from other folders.
set_property(GLOBAL PROPERTY GDL_FFMPEG_DLLS "${GDL_FFMPEG_DLLS}")

if(GDL_FFMPEG_LIBS)
  add_library(gdl_movie STATIC movie_ffmpeg.c movie_yuv.c)
  target_include_directories(gdl_movie PRIVATE "${GDL_FFMPEG_PREFIX}/include")
  target_link_libraries(gdl_movie PUBLIC ${GDL_FFMPEG_LIBS})
  if(MSVC)
    # FFmpeg's headers: an unused-variable warning and C4244 narrowing.
    target_compile_options(gdl_movie PRIVATE /wd4244)
  else()
    target_link_libraries(gdl_movie PUBLIC m)
  endif()
  message(STATUS "gdl: movies decoded with FFmpeg from ${GDL_FFMPEG_PREFIX}")
  if(GDL_LINUX)
    # The Linux folder build's lib/: the shared libraries with their SONAME
    # links (CMakeLists.txt, package_linux.py).
    install(DIRECTORY "${GDL_FFMPEG_PREFIX}/lib/" DESTINATION lib
            FILES_MATCHING PATTERN "*.so*" PATTERN "pkgconfig" EXCLUDE)
  endif()
  if(GDL_MACOS)
    # The Mac's lib/ next to gdl: the dylibs (@rpath/lib*.dylib) with
    # their version links (docs/macos.md).
    install(DIRECTORY "${GDL_FFMPEG_PREFIX}/lib/" DESTINATION lib
            FILES_MATCHING PATTERN "*.dylib" PATTERN "pkgconfig" EXCLUDE)
  endif()
else()
  add_library(gdl_movie STATIC movie_none.c movie_yuv.c)
endif()
gdl_target_defaults(gdl_movie)
target_include_directories(gdl_movie PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gdl_movie PUBLIC SDL2::SDL2)

# PlayVQMovie: game-side (it calls the game's controls), so it goes in
# gdl's game libraries ahead of the stubs, as gdl_game_pads does.
add_library(gdl_movie_play STATIC play.c)
gdl_target_defaults(gdl_movie_play)
if(MSVC)
  target_compile_definitions(gdl_movie_play PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
target_link_libraries(gdl_movie_play PUBLIC gdl_movie gdl_platform)

# The DLLs next to an executable (PC).
function(gdl_movie_copy_dlls target)
  get_property(dlls GLOBAL PROPERTY GDL_FFMPEG_DLLS)
  foreach(dll IN LISTS dlls)
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${dll}" "$<TARGET_FILE_DIR:${target}>"
      VERBATIM)
  endforeach()
endfunction()

# The decoder on a clip made at test time (tests/make_clip.py, with the
# ffmpeg program when the host has one; no game files). Without that
# program, or without FFmpeg in the build, movie_decode is skipped.
if(NOT NINTENDO_SWITCH)
  add_executable(movie_test tests/test_movie.c)
  gdl_target_defaults(movie_test)
  target_link_libraries(movie_test PRIVATE gdl_movie)
  target_compile_definitions(movie_test PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  gdl_movie_copy_dlls(movie_test)
  set(_clip_dir "${CMAKE_CURRENT_BINARY_DIR}/clip")
  add_test(NAME movie_clip
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/make_clip.py" "${_clip_dir}")
  set_tests_properties(movie_clip PROPERTIES FIXTURES_SETUP movie_clip)
  if(GDL_MACOS AND GDL_FFMPEG_LIBS AND NOT GDL_FFMPEG_DIR)
    # A Mac has no ffmpeg program to make the clip with: build_ffmpeg.py's
    # test-only one (--target tool), unless the host has one.
    find_program(GDL_HOST_FFMPEG ffmpeg)
    if(NOT GDL_HOST_FFMPEG)
      execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/scripts/build_ffmpeg.py"
                --target tool --out "${PROJECT_SOURCE_DIR}/build/ffmpeg"
        RESULT_VARIABLE _fft_rc OUTPUT_QUIET ERROR_QUIET)
      if(_fft_rc EQUAL 0)
        set_tests_properties(movie_clip PROPERTIES
          ENVIRONMENT "GDL_TEST_FFMPEG=${PROJECT_SOURCE_DIR}/build/ffmpeg/tool/bin/ffmpeg")
      endif()
    endif()
  endif()
  add_test(NAME movie_decode COMMAND movie_test "${_clip_dir}")
  set_tests_properties(movie_decode PROPERTIES FIXTURES_REQUIRED movie_clip SKIP_RETURN_CODE 77)
  # The player's sound with rates only a damaged movie has (play.c).
  add_executable(play_sound_test tests/test_play_sound.c)
  gdl_target_defaults(play_sound_test)
  target_compile_definitions(play_sound_test PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(play_sound_test PRIVATE gdl_platform)
  target_include_directories(play_sound_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME play_sound COMMAND play_sound_test)
  set_tests_properties(play_sound PROPERTIES TIMEOUT 20)
  # The player after time away (Home on Android) and with its sound stopped.
  add_executable(play_away_test tests/test_play_away.c)
  gdl_target_defaults(play_away_test)
  target_compile_definitions(play_away_test PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(play_away_test PRIVATE gdl_platform)
  target_include_directories(play_away_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME play_away COMMAND play_away_test)
  set_tests_properties(play_away PROPERTIES TIMEOUT 20)
endif()
