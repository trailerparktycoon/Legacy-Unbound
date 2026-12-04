# Functional C: C that behaves like original functions without compiling
# to the same bytes (docs/functional-c-experiment.md). Built on every host;
# on the boot path it replaces the originals only with GDL_FUNCTIONAL_C ON.

# crtstr: the Xbox C runtime's string, ctype, search and integer
# conversion routines.
add_library(gdl_functional_crtstr STATIC
  crtstr/ctype.c
  crtstr/intcvt.c
  crtstr/search.c
  crtstr/string.c
  crtstr/wstring.c)
gdl_target_defaults(gdl_functional_crtstr)
if(WIN32 AND GDL_PTR32 AND MSVC)
  # The boot path's binding and the differential test against the
  # originals in gdlboot.exe (GDL_FCTEST=1).
  target_sources(gdl_functional_crtstr PRIVATE crtstr/bind_win32.c crtstr/tests/difftest.c)
  target_compile_definitions(gdl_functional_crtstr PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  # The gdl_<name> targets of switch_stubs.py's forwarders (stricmp).
  target_sources(gdl_functional_crtstr PRIVATE crtstr/forward.c)
endif()

# x87math: sin, cos, acos and fmod with the x87's own results.
add_library(gdl_functional_x87math STATIC x87math/x87math.c)
gdl_target_defaults(gdl_functional_x87math)
if(NOT MSVC AND NOT NINTENDO_SWITCH)
  # fpatan and acos call the C library's atan2 and sqrt (glibc keeps them
  # in libm).
  target_link_libraries(gdl_functional_x87math PUBLIC m)
endif()
if(WIN32 AND GDL_PTR32 AND MSVC)
  target_sources(gdl_functional_x87math PRIVATE x87math/bind_win32.c x87math/tests/difftest.c)
endif()

# Each group: a library that binds like a lane and the functions it lists.
set(GDL_FUNCTIONAL_LIBS gdl_functional_crtstr gdl_functional_x87math PARENT_SCOPE)
set(GDL_FUNCTIONAL_LISTS
  "${CMAKE_CURRENT_SOURCE_DIR}/crtstr/functions.txt"
  "${CMAKE_CURRENT_SOURCE_DIR}/x87math/functions.txt" PARENT_SCOPE)

if(NINTENDO_SWITCH)
  return()
endif()
add_executable(functional_xcrt crtstr/tests/test_xcrt.c)
gdl_target_defaults(functional_xcrt)
target_compile_definitions(functional_xcrt PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(functional_xcrt PRIVATE gdl_functional_crtstr)
add_test(NAME functional_xcrt COMMAND functional_xcrt)
set_tests_properties(functional_xcrt PROPERTIES PASS_REGULAR_EXPRESSION "test_xcrt: PASS")
add_executable(functional_x87math x87math/tests/test_x87math.c)
gdl_target_defaults(functional_x87math)
target_link_libraries(functional_x87math PRIVATE gdl_functional_x87math)
add_test(NAME functional_x87math COMMAND functional_x87math)
set_tests_properties(functional_x87math PROPERTIES PASS_REGULAR_EXPRESSION "test_x87math: PASS")
