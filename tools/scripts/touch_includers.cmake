# Touches each generated gdl_game unit that is older than a .c or .cpp it
# #includes, so MSBuild rebuilds it (src/game/CMakeLists.txt: MSBuild's
# include tracking leaves out files that are compiled sources themselves).
# EDGES: a file of "includer|included|included..." lines.
file(STRINGS "${EDGES}" lines)
set(n 0)
foreach(line IN LISTS lines)
  string(REPLACE "|" ";" parts "${line}")
  list(POP_FRONT parts includer)
  if(NOT EXISTS "${includer}")
    continue()
  endif()
  foreach(dep IN LISTS parts)
    if(EXISTS "${dep}" AND "${dep}" IS_NEWER_THAN "${includer}")
      file(TOUCH_NOCREATE "${includer}")
      math(EXPR n "${n} + 1")
      break()
    endif()
  endforeach()
endforeach()
if(n)
  message(STATUS "gdl_game: ${n} units touched for a changed included file")
endif()
