# In a release's own build (release.cmake): the writer and the settings
# programs, over that release's libraries.
include("${CMAKE_CURRENT_LIST_DIR}/programs.cmake")
gdl_old_saves_program(old_play SOURCES play.c GAME game_saves.c game_options.c characters.c)
if(EXISTS "${PROJECT_SOURCE_DIR}/include/gdl_sync.h")
  target_link_libraries(old_play PRIVATE gdl_report)
endif()
gdl_old_settings_programs()
