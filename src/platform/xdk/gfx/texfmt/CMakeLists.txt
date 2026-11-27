# texfmt: Xbox texture formats decoded to RGBA8 (include/xdk/d3d8_formats.h).
# Pure C, no SDL or GL; gfx/ links it. Also configures on its own from a
# throwaway project, so it does not rely on the top-level helpers.
set(GDL_TEXFMT_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../include")

add_library(gdl_xdk_texfmt STATIC
  texfmt.c)
if(COMMAND gdl_target_defaults)
  gdl_target_defaults(gdl_xdk_texfmt)
endif()
target_include_directories(gdl_xdk_texfmt PUBLIC "${GDL_TEXFMT_INCLUDE}")

add_executable(gdl_texfmt_test tests/texfmt_test.c)
if(COMMAND gdl_target_defaults)
  gdl_target_defaults(gdl_texfmt_test)
endif()
target_link_libraries(gdl_texfmt_test PRIVATE gdl_xdk_texfmt)
add_test(NAME xdk_texfmt COMMAND gdl_texfmt_test)
