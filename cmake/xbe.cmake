# The player's default.xbe, where gen_boot.py looks for it, and capstone
# for the relocation recovery: GDL_XBE (cache) and GDL_XBE_OK.
set(GDL_XBE "$ENV{GDL_XBE}" CACHE FILEPATH "The player's default.xbe")
if(NOT GDL_XBE)
  get_filename_component(_parent "${PROJECT_SOURCE_DIR}" DIRECTORY)
  get_filename_component(_grand "${_parent}" DIRECTORY)
  foreach(c "${PROJECT_SOURCE_DIR}/assets/xbox/default.xbe"
            "${GDL_DECOMP_DIR}/orig/xbox/default.xbe"
            "${PROJECT_SOURCE_DIR}/decomp/orig/xbox/default.xbe"
            "${_parent}/gdl-decomp/orig/xbox/default.xbe"
            "${_grand}/gdl-decomp/orig/xbox/default.xbe")
    if(EXISTS "${c}")
      set(GDL_XBE "${c}" CACHE FILEPATH "The player's default.xbe" FORCE)
      break()
    endif()
  endforeach()
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}" -c "import capstone"
                RESULT_VARIABLE _no_capstone OUTPUT_QUIET ERROR_QUIET)
set(GDL_XBE_OK ON)
if(NOT GDL_XBE OR NOT EXISTS "${GDL_XBE}" OR _no_capstone)
  set(GDL_XBE_OK OFF)
endif()
