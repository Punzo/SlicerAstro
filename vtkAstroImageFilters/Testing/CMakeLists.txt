add_executable(vtkAstroImageFiltersTest vtkAstroImageFiltersTest.cxx)
target_link_libraries(vtkAstroImageFiltersTest vtkAstroImageFilters)
set_target_properties(vtkAstroImageFiltersTest PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${Slicer_BIN_DIR}")
# through the launcher of Slicer (as simple_test): on Windows the paths of the
# DLLs (VTK, Qt, the third-party libraries); run directly the test did not
# start (0xc0000135, DLL not found)
add_test(NAME vtkAstroImageFiltersTest COMMAND ${Slicer_LAUNCH_COMMAND} $<TARGET_FILE:vtkAstroImageFiltersTest>)
