set(proj cfitsio)

# Set dependency list
set(${proj}_DEPENDS
  bzip2
  )

# Include dependent projects if any
ExternalProject_Include_Dependencies(${proj} PROJECT_VAR proj)

if(${SUPERBUILD_TOPLEVEL_PROJECT}_USE_SYSTEM_${proj})
  message(FATAL_ERROR "Enabling ${SUPERBUILD_TOPLEVEL_PROJECT}_USE_SYSTEM_${proj} is not supported !")
endif()

# Sanity checks
foreach(varname IN ITEMS CFITSIO_INCLUDE_DIR CFITSIO_LIBRARY_DIR)
  if(DEFINED ${varname} AND NOT EXISTS ${${varname}})
    message(FATAL_ERROR "${varname} [${${varname}}] variable is defined but corresponds to nonexistent directory")
  endif()
endforeach()

if((NOT DEFINED CFITSIO_INCLUDE_DIR OR NOT DEFINED CFITSIO_LIBRARY_DIR)
   AND NOT ${SUPERBUILD_TOPLEVEL_PROJECT}_USE_SYSTEM_${proj})

  ExternalProject_SetIfNotDefined(
    ${SUPERBUILD_TOPLEVEL_PROJECT}_${proj}_GIT_REPOSITORY
    "${EP_GIT_PROTOCOL}://github.com/Punzo/cfitsio.git"
    QUIET
    )

  ExternalProject_SetIfNotDefined(
    ${SUPERBUILD_TOPLEVEL_PROJECT}_${proj}_GIT_TAG
    "408694634f75367471d097c0ca30281d96d40884" # develop: cfitsio-4.7.0 + 34 (2026-11-16)
    QUIET
    )

  set(EP_SOURCE_DIR ${CMAKE_BINARY_DIR}/${proj})
  set(EP_BINARY_DIR ${CMAKE_BINARY_DIR}/${proj}-build)
  set(EP_INSTALL_DIR ${CMAKE_BINARY_DIR}/${proj}-install)

  # cfitsio is built thread-safe with pthreads on Unix; there is no
  # pthreads implementation available by default on Windows.
  set(_use_pthreads ON)
  if(WIN32)
    set(_use_pthreads OFF)
  endif()

  ExternalProject_Add(${proj}
    ${${proj}_EP_ARGS}
    GIT_REPOSITORY "${${SUPERBUILD_TOPLEVEL_PROJECT}_${proj}_GIT_REPOSITORY}"
    GIT_TAG "${${SUPERBUILD_TOPLEVEL_PROJECT}_${proj}_GIT_TAG}"
    SOURCE_DIR ${EP_SOURCE_DIR}
    BINARY_DIR ${EP_BINARY_DIR}
    INSTALL_DIR ${EP_INSTALL_DIR}
    # (Windows: bzlib.h included before fitsio2.h, see BzlibFirst.cmake)
    PATCH_COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${EP_SOURCE_DIR} -P ${CMAKE_CURRENT_LIST_DIR}/cfitsio/BzlibFirst.cmake
    CMAKE_CACHE_ARGS
      # Compiler settings
      -DCMAKE_C_COMPILER:FILEPATH=${CMAKE_C_COMPILER}
      -DCMAKE_C_FLAGS:STRING=${ep_common_c_flags}
      # its project() enables C++ too: pass the compiler (the default one of
      # the environment may not work, e.g. CXX=/dev/null on the macOS factory)
      -DCMAKE_CXX_COMPILER:FILEPATH=${CMAKE_CXX_COMPILER}
      -DCMAKE_CXX_FLAGS:STRING=${ep_common_cxx_flags}
      -DCMAKE_BUILD_TYPE:STRING=${CMAKE_BUILD_TYPE}
      -DCMAKE_OSX_DEPLOYMENT_TARGET:STRING=${CMAKE_OSX_DEPLOYMENT_TARGET}
      -DCMAKE_OSX_ARCHITECTURES:STRING=${CMAKE_OSX_ARCHITECTURES}
      # Output directories
      -DCMAKE_RUNTIME_OUTPUT_DIRECTORY:PATH=${CMAKE_BINARY_DIR}/${Slicer_THIRDPARTY_BIN_DIR}
      -DCMAKE_LIBRARY_OUTPUT_DIRECTORY:PATH=${CMAKE_BINARY_DIR}/${Slicer_THIRDPARTY_LIB_DIR}
      -DCMAKE_ARCHIVE_OUTPUT_DIRECTORY:PATH=${CMAKE_BINARY_DIR}/${Slicer_THIRDPARTY_LIB_DIR}
      -DCMAKE_INSTALL_PREFIX:PATH=${EP_INSTALL_DIR}
      -DCMAKE_INSTALL_LIBDIR:STRING=lib
      # Options
      -DBUILD_SHARED_LIBS:BOOL=ON
      -DUSE_CURL:BOOL=OFF
      -DUSE_BZIP2:BOOL=ON
      -DUSE_PTHREADS:BOOL=${_use_pthreads}
      -DTESTS:BOOL=OFF
      -DUTILS:BOOL=OFF
      # Dependencies: zlib provided by Slicer
      -DZLIB_ROOT:PATH=${ZLIB_ROOT}
      -DZLIB_INCLUDE_DIR:PATH=${ZLIB_INCLUDE_DIR}
      -DZLIB_LIBRARY:FILEPATH=${ZLIB_LIBRARY}
      # bzip2 (.bz2 files): the static library built by the superbuild
      -DBZIP2_INCLUDE_DIR:PATH=${BZIP2_INCLUDE_DIR}
      -DBZIP2_LIBRARY_RELEASE:FILEPATH=${BZIP2_LIBRARIES}
      -DBZIP2_LIBRARY_DEBUG:FILEPATH=${BZIP2_LIBRARIES}
    DEPENDS
      ${${proj}_DEPENDS}
    )

  set(CFITSIO_INCLUDE_DIR ${EP_INSTALL_DIR}/include)
  set(CFITSIO_LIBRARY_DIR ${CMAKE_BINARY_DIR}/${Slicer_THIRDPARTY_LIB_DIR})
  # the DLL on Windows (installed by SlicerAstro)
  set(CFITSIO_RUNTIME_DIR ${CMAKE_BINARY_DIR}/${Slicer_THIRDPARTY_BIN_DIR})

else()
  ExternalProject_Add_Empty(${proj} DEPENDS ${${proj}_DEPENDS})
endif()

set(${proj}_DIR ${CMAKE_BINARY_DIR}/${proj}-build)
mark_as_superbuild(VARS ${proj}_DIR:PATH)

mark_as_superbuild(
  VARS
    CFITSIO_INCLUDE_DIR:PATH
    CFITSIO_LIBRARY_DIR:PATH
    CFITSIO_RUNTIME_DIR:PATH
  )

ExternalProject_Message(${proj} "CFITSIO_INCLUDE_DIR:${CFITSIO_INCLUDE_DIR}")
ExternalProject_Message(${proj} "CFITSIO_LIBRARY_DIR:${CFITSIO_LIBRARY_DIR}")

#-----------------------------------------------------------------------------
# Launcher settings of the build tree: the library in the library paths of the
# launcher of 3D Slicer when SlicerAstro is bundled in an application
# (Slicer_EXTENSION_SOURCE_DIRS, e.g. SlicerAstroApp); a standalone extension
# build lists the folder in its AdditionalLauncherSettings.ini
if(WIN32)
  set(${proj}_PATHS_LAUNCHER_BUILD ${CMAKE_BINARY_DIR}/${Slicer_THIRDPARTY_BIN_DIR})
  mark_as_superbuild(
    VARS ${proj}_PATHS_LAUNCHER_BUILD
    LABELS "PATHS_LAUNCHER_BUILD"
    )
else()
  set(${proj}_LIBRARY_PATHS_LAUNCHER_BUILD ${CMAKE_BINARY_DIR}/${Slicer_THIRDPARTY_LIB_DIR})
  mark_as_superbuild(
    VARS ${proj}_LIBRARY_PATHS_LAUNCHER_BUILD
    LABELS "LIBRARY_PATHS_LAUNCHER_BUILD"
    )
endif()
