# Saves and settings from every released version still load
# (docs/old-saves.md): <version>.txt here holds that release's files, and
# tools/scripts/old_saves.py lays them out and loads them with these.
include(programs.cmake)
gdl_old_saves_program(old_load SOURCES load.c
  GAME game_saves.c game_options.c game_options_read.c characters.c)
target_link_libraries(old_load PRIVATE gdl_report)
gdl_old_settings_programs()
add_test(NAME old_saves
  COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/scripts/old_saves.py" run
          --programs "$<TARGET_FILE_DIR:old_load>" --work "${CMAKE_CURRENT_BINARY_DIR}/work")
set_tests_properties(old_saves PROPERTIES PASS_REGULAR_EXPRESSION "old_saves: PASS"
  FAIL_REGULAR_EXPRESSION "old_saves: FAIL" TIMEOUT 120)
