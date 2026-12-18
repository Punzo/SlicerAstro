add_executable(vtkAstroOpenGLFiltersTest vtkAstroOpenGLFiltersTest.cxx)
target_link_libraries(vtkAstroOpenGLFiltersTest vtkOpenGLFilters vtkAstroImageFilters)
target_include_directories(vtkAstroOpenGLFiltersTest PRIVATE ${vtkOpenGLFilters_INCLUDE_DIRS})
set_target_properties(vtkAstroOpenGLFiltersTest PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${Slicer_BIN_DIR}")
# Requires an OpenGL context (display or xvfb-run)
# through the launcher of Slicer (as simple_test): on Windows the paths of the
# DLLs (VTK, Qt, the third-party libraries); run directly the test did not
# start (0xc0000135, DLL not found)
add_test(NAME vtkAstroOpenGLFiltersTest COMMAND ${Slicer_LAUNCH_COMMAND} $<TARGET_FILE:vtkAstroOpenGLFiltersTest>)
# skipped (77) without an OpenGL 3.2 context (SLICERASTRO_TEST_GPU=1 runs it
# anyway, 0 skips it)
set_tests_properties(vtkAstroOpenGLFiltersTest PROPERTIES LABELS "GPU" SKIP_RETURN_CODE 77)
