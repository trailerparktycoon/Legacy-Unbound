# Writes a header that gives net.c's global names a console's number, for
# net_console.c, which is linked once for each console:
#   cmake -DNET_C=<net.c> -DOUT=<header> -P net_console_names.cmake
# Made from net.c each time it changes, so a new function or hook there needs
# nothing here. A definition starts in the line's first column; a static or
# extern line isn't one.
cmake_minimum_required(VERSION 3.20)

file(STRINGS "${NET_C}" lines REGEX "^[A-Za-z].*gdl_net_[a-z0-9_]+")
set(names)
foreach(line IN LISTS lines)
  if(NOT line MATCHES "^(static|extern|typedef) " AND line MATCHES "gdl_net_[a-z0-9_]+")
    list(APPEND names "${CMAKE_MATCH_0}")
  endif()
endforeach()
list(REMOVE_DUPLICATES names)
list(SORT names)
list(LENGTH names n)
if(n EQUAL 0)
  message(FATAL_ERROR "${NET_C}: no gdl_net_ names found")
endif()

set(text "/* Made by net_console_names.cmake from net.c. */\n")
foreach(name IN LISTS names)
  string(APPEND text "#define ${name} NC(${name})\n")
endforeach()
file(WRITE "${OUT}" "${text}")
