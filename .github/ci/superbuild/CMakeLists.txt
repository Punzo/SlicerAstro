# Builds the third-party libraries of SlicerAstro with the files of its
# superbuild (SuperBuild/External_*.cmake) as the superbuild of the extension
# does on the Slicer factory, without 3D Slicer: the macros of 3D Slicer
# (ExternalProjectDependency) and its zlib, taken from Slicer main as the
# factory builds against it. Used by .github/workflows/dependencies.yml with
# the Visual Studio generator of the Windows factory (multi-configuration:
# the libraries must stay in bin and lib, not in bin/Release).
#
#   cmake -S .github/ci/superbuild -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --config Release
#
# SLICER_SOURCE_DIR: a 3D Slicer source tree to take those files from instead.
cmake_minimum_required(VERSION 3.20)
project(SlicerAstroSuperBuildCheck C CXX)

set(SLICERASTRO_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../..")

# The files of 3D Slicer
set(SLICER_SOURCE_DIR "" CACHE PATH "3D Slicer source tree (empty: the files of Slicer main are downloaded)")
set(slicer_files
  CMake/ExternalProjectDependency.cmake
  CMake/ExternalProjectGenerateProjectDescription.cmake
  SuperBuild/External_zlib.cmake
  )
set(slicer_dir "${CMAKE_BINARY_DIR}/Slicer")
foreach(file IN LISTS slicer_files)
  if(EXISTS "${slicer_dir}/${file}")
    continue()
  endif()
  if(SLICER_SOURCE_DIR)
    configure_file("${SLICER_SOURCE_DIR}/${file}" "${slicer_dir}/${file}" COPYONLY)
  else()
    file(DOWNLOAD "https://raw.githubusercontent.com/Slicer/Slicer/main/${file}" "${slicer_dir}/${file}"
      STATUS status TLS_VERIFY ON)
    list(GET status 0 code)
    if(NOT code EQUAL 0)
      file(REMOVE "${slicer_dir}/${file}")
      message(FATAL_ERROR "Download of ${file} of 3D Slicer failed: ${status}")
    endif()
  endif()
endforeach()
list(APPEND CMAKE_MODULE_PATH "${slicer_dir}/CMake")

# What the superbuild of the extension takes from 3D Slicer
# (SlicerConfig.cmake, UseSlicer.cmake) and from its CMakeLists.txt
set(SUPERBUILD_TOPLEVEL_PROJECT inner)
set(Slicer_THIRDPARTY_BIN_DIR bin)
set(Slicer_THIRDPARTY_LIB_DIR lib)
if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(ep_common_c_flags "${CMAKE_C_FLAGS_INIT} ${ADDITIONAL_C_FLAGS}")
set(ep_common_cxx_flags "${CMAKE_CXX_FLAGS_INIT} ${ADDITIONAL_CXX_FLAGS}")

set(EXTERNAL_PROJECT_DIR "${SLICERASTRO_SOURCE_DIR}/SuperBuild")
set(EXTERNAL_PROJECT_ADDITIONAL_DIR "${slicer_dir}/SuperBuild")
include(ExternalProject)
include(ExternalProjectDependency)
include(ExternalProjectGenerateProjectDescription)

# zlib (built by 3D Slicer before the extensions) first, then the projects of
# SuperBuild.cmake
set(proj ${SUPERBUILD_TOPLEVEL_PROJECT})
set(${proj}_DEPENDS
  zlib
  bzip2
  cfitsio
  wcslib
  fftw3
  erfa
  bbarolo
  )
set(${proj}_SUPERBUILD ON)
ExternalProject_Include_Dependencies(${proj}
  PROJECT_VAR proj
  SUPERBUILD_VAR ${proj}_SUPERBUILD
  )
add_dependencies(cfitsio zlib)

ExternalProject_Add_Empty(${proj} DEPENDS ${${proj}_DEPENDS})
