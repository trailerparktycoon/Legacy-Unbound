# gdl_smoke: the platform layer end to end, with no game code or files
# (smoke.c). On the PC it is a headless ctest; on the Switch it is
# gdl_smoke.nro (src/platform/switch).
add_executable(gdl_smoke smoke.c)
gdl_target_defaults(gdl_smoke)
target_include_directories(gdl_smoke PRIVATE "${PROJECT_SOURCE_DIR}/src/platform/xdk/gfx")
target_link_libraries(gdl_smoke PRIVATE gdl_platform)
target_compile_definitions(gdl_smoke PRIVATE SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
if(NOT MSVC)
  target_link_libraries(gdl_smoke PRIVATE m)
endif()

if(NOT NINTENDO_SWITCH)
  # 61 frames reach the frame-60 checks. Passes with or without a GL
  # context; the pattern is checked only with one.
  add_test(NAME platform_smoke COMMAND gdl_smoke)
  set_tests_properties(platform_smoke PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;GDL_FRAMES=61;SDL_AUDIODRIVER=dummy"
    PASS_REGULAR_EXPRESSION "gdl_smoke: PASS"
    FAIL_REGULAR_EXPRESSION "gdl_smoke: FAIL")
  add_test(NAME platform_smoke_no_gl COMMAND gdl_smoke)
  set_tests_properties(platform_smoke_no_gl PROPERTIES
    ENVIRONMENT "GDL_HEADLESS=1;GDL_FRAMES=61;SDL_AUDIODRIVER=dummy;SDL_VIDEODRIVER=dummy"
    PASS_REGULAR_EXPRESSION "gdl_smoke: PASS"
    FAIL_REGULAR_EXPRESSION "gdl_smoke: FAIL")
endif()
