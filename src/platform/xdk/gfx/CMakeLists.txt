# gfx: D3D8 and D3DX8 on OpenGL 3.3 core (docs/architecture.md, docs/gfx.md).
# The GL side lives in src/platform/gl and builds into this library too.
set(GDL_GL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../gl")
# HD texture packs (docs/hd-textures.md): reading them, and BC7 for GPUs without it.
set(GDL_TEXPACK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../texpack")
add_library(gdl_xdk_gfx STATIC
  d3d_device.c
  d3d_interp.c
  d3d_prim.c
  d3d_resource.c
  d3d_shader.c
  d3d_state.c
  button_glyphs.c
  controller_picture.c
  ${GDL_GL_DIR}/glload.c
  ${GDL_GL_DIR}/gl_d3d.c
  ${GDL_TEXPACK_DIR}/texpack.c
  ${GDL_TEXPACK_DIR}/bc7_unpack.cpp
  ${GDL_TEXPACK_DIR}/third_party/bc7decomp.cpp)
gdl_target_defaults(gdl_xdk_gfx)
target_include_directories(gdl_xdk_gfx PUBLIC "${GDL_GL_DIR}")
target_link_libraries(gdl_xdk_gfx PUBLIC gdl_platform)

# Xbox texture formats and their decoders (texfmt lane).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/texfmt/CMakeLists.txt)
  add_subdirectory(texfmt)
  target_link_libraries(gdl_xdk_gfx PUBLIC gdl_xdk_texfmt)
  target_compile_definitions(gdl_xdk_gfx PUBLIC GDL_HAVE_TEXFMT=1)
endif()

# Tests: CPU-only ones, and GL ones that skip when no context can be made.
# gfx_hdpack_test: damaged HD texture packs (docs/hd-textures.md).
foreach(t gfx_cpu_test gfx_gl_test gfx_hdpack_test)
  add_executable(${t} tests/${t}.c)
  gdl_target_defaults(${t})
  target_include_directories(${t} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(${t} PRIVATE gdl_xdk_gfx gdl_platform)
  target_compile_definitions(${t} PRIVATE SDL_MAIN_HANDLED)
  add_test(NAME ${t} COMMAND ${t})
  set_tests_properties(${t} PROPERTIES ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy")
endforeach()

# The 60 fps setting's in-between pictures (d3d_interp.c), no GL: what moved
# is half way, what jumped, came or went isn't smeared, text and tiles keep to
# their places, with the helper thread and without. The test includes the
# source and takes the GL side's draws itself.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  add_executable(gfx_interp tests/test_interp.c)
  gdl_target_defaults(gfx_interp)
  target_include_directories(gfx_interp PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${GDL_GL_DIR}"
                             "${PROJECT_SOURCE_DIR}/include")
  target_compile_definitions(gfx_interp PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(gfx_interp PRIVATE SDL2::SDL2)
  if(UNIX AND NOT APPLE)
    target_link_libraries(gfx_interp PRIVATE m)
  endif()
  add_test(NAME gfx_interp COMMAND gfx_interp)
endif()
