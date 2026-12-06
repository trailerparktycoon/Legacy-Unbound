# SDL2 (zlib licence): an installed SDL2 if CMake finds one, otherwise a
# pinned release fetched and built static into the build tree. Nothing is
# installed system-wide. Either way the target is SDL2::SDL2.
if(TARGET SDL2::SDL2)
  return()
endif()

# Switch: devkitPro's switch-sdl2 (dkp-pacman), a static library. Never
# fetched: upstream SDL2 has no Horizon backend.
if(NINTENDO_SWITCH)
  find_package(SDL2 CONFIG REQUIRED)
  if(NOT TARGET SDL2::SDL2 AND TARGET SDL2::SDL2-static)
    add_library(SDL2::SDL2 ALIAS SDL2::SDL2-static)
  endif()
  if(NOT TARGET SDL2::SDL2)
    message(FATAL_ERROR "SDL2: no SDL2 target; install switch-sdl2 with dkp-pacman")
  endif()
  message(STATUS "SDL2: switch-sdl2 (${SDL2_DIR})")
  return()
endif()

if(NOT GDL_FETCH_SDL2)
  find_package(SDL2 CONFIG QUIET)
  if(SDL2_FOUND AND TARGET SDL2::SDL2)
    message(STATUS "SDL2: installed (${SDL2_DIR})")
    return()
  endif()
endif()

include(FetchContent)
if(ANDROID)
  # Android (docs/android.md): the 2.32 series, whose android-project
  # Java (SDLActivity) the APK carries, as libSDL2.so beside libmain.so.
  FetchContent_Declare(SDL2
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-2.32.10
    GIT_SHALLOW TRUE)
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_TEST OFF CACHE BOOL "" FORCE)
  set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
  set(SDL2_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(SDL2)
  if(NOT TARGET SDL2::SDL2 AND TARGET SDL2)
    add_library(SDL2::SDL2 ALIAS SDL2)
  endif()
  message(STATUS "SDL2: built from source (release-2.32.10, shared, Android)")
  return()
endif()
FetchContent_Declare(SDL2
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-2.30.9
  GIT_SHALLOW TRUE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
set(SDL2_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SDL2)
if(NOT TARGET SDL2::SDL2 AND TARGET SDL2-static)
  add_library(SDL2::SDL2 ALIAS SDL2-static)
endif()
message(STATUS "SDL2: built from source (release-2.30.9)")
