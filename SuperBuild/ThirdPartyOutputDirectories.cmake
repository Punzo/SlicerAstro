#-----------------------------------------------------------------------------
# Output directories of the third-party libraries (included by their
# External_*.cmake: also when SlicerAstro is bundled in an application, whose
# superbuild includes those files without SuperBuild.cmake).
#
# The multi-configuration generators (Visual Studio: the Windows factory)
# append the configuration to CMAKE_<TYPE>_OUTPUT_DIRECTORY (lib/Release); the
# per-configuration variables keep the libraries where the next projects look
# for them.
set(ep_thirdparty_output_directories)
foreach(config IN ITEMS "" _DEBUG _RELEASE _RELWITHDEBINFO _MINSIZEREL)
  list(APPEND ep_thirdparty_output_directories
    -DCMAKE_RUNTIME_OUTPUT_DIRECTORY${config}:PATH=${CMAKE_BINARY_DIR}/${Slicer_THIRDPARTY_BIN_DIR}
    -DCMAKE_LIBRARY_OUTPUT_DIRECTORY${config}:PATH=${CMAKE_BINARY_DIR}/${Slicer_THIRDPARTY_LIB_DIR}
    -DCMAKE_ARCHIVE_OUTPUT_DIRECTORY${config}:PATH=${CMAKE_BINARY_DIR}/${Slicer_THIRDPARTY_LIB_DIR}
    )
endforeach()
