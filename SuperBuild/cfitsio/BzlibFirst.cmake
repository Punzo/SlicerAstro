# drvrmem.c of cfitsio includes bzlib.h after fitsio2.h. On Windows bzlib.h
# (of SlicerAstro or of 3D Slicer, in an application) includes windows.h,
# whose winnt.h declares the type TBYTE that fitsio.h defines as a macro
# ("typedef ... 11"): bzlib.h, and windows.h with it, first.
# Usage: cmake -DSOURCE_DIR=<cfitsio source> -P BzlibFirst.cmake
set(_file ${SOURCE_DIR}/drvrmem.c)
file(READ ${_file} _content)
set(_marker "/* SlicerAstro: bzlib.h (windows.h) before fitsio2.h */")
string(FIND "${_content}" "${_marker}" _found)
if(_found EQUAL -1)
  file(WRITE ${_file} "${_marker}\n#if HAVE_BZIP2\n#include \"bzlib.h\"\n#endif\n${_content}")
endif()
