# The library of bzip2 1.0.8 (its release has a Makefile only): static, with
# position-independent code, linked into cfitsio and vtkFits (nothing to
# package).
cmake_minimum_required(VERSION 3.16)
project(bzip2 VERSION 1.0.8 LANGUAGES C)

add_library(bz2 STATIC
  blocksort.c
  huffman.c
  crctable.c
  randtable.c
  compress.c
  decompress.c
  bzlib.c
  )
set_target_properties(bz2 PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(bz2 PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

install(TARGETS bz2 ARCHIVE DESTINATION lib)
install(FILES bzlib.h DESTINATION include)
