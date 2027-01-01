# Adds the old saves' writer to a release's own build: that release's
# CMakeLists.txt runs unchanged, and this at its end
# (tools/scripts/old_saves.py, CMAKE_PROJECT_INCLUDE).
if(NOT CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME)
  return()
endif()
cmake_language(EVAL CODE "
  cmake_language(DEFER DIRECTORY [[${CMAKE_SOURCE_DIR}]] CALL include [[${CMAKE_CURRENT_LIST_DIR}/release_programs.cmake]])")
