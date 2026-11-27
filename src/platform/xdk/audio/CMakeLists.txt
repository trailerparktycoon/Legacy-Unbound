# audio: DirectSound on SDL2 audio (docs/audio.md).
add_library(gdl_xdk_audio STATIC
  adpcm.c
  dsound.c
  mix.c)
gdl_target_defaults(gdl_xdk_audio)
target_link_libraries(gdl_xdk_audio PUBLIC gdl_platform)
if(NOT MSVC)
  target_link_libraries(gdl_xdk_audio PUBLIC m)
endif()

add_executable(test_dsound tests/test_dsound.c)
gdl_target_defaults(test_dsound)
target_link_libraries(test_dsound PRIVATE gdl_xdk_audio gdl_platform)
target_compile_definitions(test_dsound PRIVATE SDL_MAIN_HANDLED)
add_test(NAME xdk_audio_dsound COMMAND test_dsound)
set_tests_properties(xdk_audio_dsound PROPERTIES
  ENVIRONMENT "GDL_HEADLESS=1;SDL_AUDIODRIVER=dummy")
