# Tests of the HD texture packs (docs/hd-textures.md): what the game reads
# (src/texpack, gl_d3d.c) and what the launcher builds (launcher/texpack_*.c).
# They make their own small pictures and discs; no game file.
if(NOT NINTENDO_SWITCH AND NOT ANDROID)
  # A pack as the game reads it: the key and the file's layout pinned,
  # damaged packs refused, finding a texture, level sizes, which pack
  # hd_textures opens, and the uploads, over a stand-in for OpenGL, with
  # and without the helper that reads ahead of them (texpack.c,
  # bc7_unpack.cpp, and gl_d3d.c, built into the test).
  add_executable(test_texpack test_texpack.c)
  gdl_target_defaults(test_texpack)
  target_link_libraries(test_texpack PRIVATE gdl_xdk_gfx gdl_platform)
  target_compile_definitions(test_texpack PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  if(NOT MSVC)
    # gl_d3d.c's own warnings, which its library already gives.
    target_compile_options(test_texpack PRIVATE -Wno-missing-field-initializers)
  endif()
  add_test(NAME texpack COMMAND test_texpack)
  set_tests_properties(texpack PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
    PASS_REGULAR_EXPRESSION "texpack: ok" FAIL_REGULAR_EXPRESSION "CHECK failed;CHECK_EQ failed" TIMEOUT 120)

  # The disc's textures as the launcher reads them (texpack_disc.c): each
  # format's colours, the same key as the renderer's (texfmt.c), damaged
  # files, and a made-up disc read as a folder and as an image.
  add_executable(test_texpack_disc test_texpack_disc.c ../texpack_disc.c)
  gdl_target_defaults(test_texpack_disc)
  target_include_directories(test_texpack_disc PRIVATE "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
  target_link_libraries(test_texpack_disc PRIVATE gdl_xdk_gfx gdl_xdk_texfmt gdl_platform)
  target_compile_definitions(test_texpack_disc PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  add_test(NAME texpack_disc COMMAND test_texpack_disc)
  set_tests_properties(texpack_disc PROPERTIES
    PASS_REGULAR_EXPRESSION "texpack_disc: ok" FAIL_REGULAR_EXPRESSION "CHECK failed;CHECK_EQ failed")

  # Building a pack (launcher/texpack_build.c) and the review page's picks
  # (texpack_review.c), with a stand-in for the upscaler: which one draws
  # which texture, a pack that has the disc's pictures, the Switch's 2x pack
  # from the PC's, and a failed or stopped build leaving the old pack alone.
  # Compiled as launcher/CMakeLists.txt does; nothing is downloaded.
  add_executable(texpack_fake_upscaler fake_upscaler.c)
  set_target_properties(texpack_fake_upscaler PROPERTIES OUTPUT_NAME realesrgan-ncnn-vulkan
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/upscaler")
  add_executable(test_texpack_build test_texpack_build.c ../texpack_disc.c ../third_party/bc7enc.c
    "${PROJECT_SOURCE_DIR}/launcher/texpack_review.c")
  add_dependencies(test_texpack_build texpack_fake_upscaler)
  target_include_directories(test_texpack_build PRIVATE "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/launcher" "${PROJECT_SOURCE_DIR}/src/texpack" "${PROJECT_SOURCE_DIR}/src/platform/xdk/xapi")
  target_link_libraries(test_texpack_build PRIVATE gdl_xdk_gfx gdl_platform)
  target_compile_definitions(test_texpack_build PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
  target_compile_definitions(texpack_fake_upscaler PRIVATE _CRT_SECURE_NO_WARNINGS)
  if(NOT MSVC)
    # texpack_build.c's own warnings, which the launcher already gives.
    target_compile_options(test_texpack_build PRIVATE $<$<C_COMPILER_ID:GNU>:-Wno-format-truncation>)
    target_link_libraries(test_texpack_build PRIVATE m)
    target_link_libraries(texpack_fake_upscaler PRIVATE m)
  endif()
  add_test(NAME texpack_build COMMAND test_texpack_build "$<TARGET_FILE_DIR:texpack_fake_upscaler>")
  set_tests_properties(texpack_build PROPERTIES
    PASS_REGULAR_EXPRESSION "texpack_build: ok" FAIL_REGULAR_EXPRESSION "CHECK failed;CHECK_EQ failed")
endif()
