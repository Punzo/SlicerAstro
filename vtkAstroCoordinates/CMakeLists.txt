project(vtkAstroCoordinates)

# --------------------------------------------------------------------------
# Astronomical reference frames: celestial (ICRS, FK5, FK4, Galactic,
# Supergalactic) and spectral (topocentric, geocentric, barycentric, LSRK,
# LSRD, galactocentric, Local Group, CMB) conversions, with ERFA; brightness
# units of the data (FITS BUNIT: Jy/beam, mJy/beam, Jy beam-1 km s-1, K...).
# --------------------------------------------------------------------------
set(KIT ${PROJECT_NAME})

set(${KIT}_SRCS
  vtkAstroFrames.cxx
  vtkAstroFrames.h
  vtkAstroUnits.cxx
  vtkAstroUnits.h
  )

set(lib_name ${PROJECT_NAME})
add_library(${lib_name} ${${KIT}_SRCS})
target_link_libraries(${lib_name} PUBLIC ${VTK_LIBRARIES} PRIVATE ${ERFA_LIBRARIES})
target_include_directories(${lib_name}
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
  PRIVATE
    ${ERFA_INCLUDE_DIR}
  )

include(GenerateExportHeader)
generate_export_header(${lib_name}
  BASE_NAME vtkAstroCoordinates
  EXPORT_MACRO_NAME VTK_ASTRO_COORDINATES_EXPORT
  EXPORT_FILE_NAME vtkAstroCoordinatesExport.h
  )

set_target_properties(${lib_name} PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${Slicer_QTLOADABLEMODULES_BIN_DIR}"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${Slicer_QTLOADABLEMODULES_LIB_DIR}"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${Slicer_QTLOADABLEMODULES_LIB_DIR}"
  POSITION_INDEPENDENT_CODE ON
  )

if(NOT DEFINED ${PROJECT_NAME}_EXPORT_FILE)
  set(${PROJECT_NAME}_EXPORT_FILE ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}Targets.cmake)
endif()
export(TARGETS ${lib_name} APPEND FILE ${${PROJECT_NAME}_EXPORT_FILE})

install(TARGETS ${lib_name}
  RUNTIME DESTINATION ${Slicer_INSTALL_QTLOADABLEMODULES_BIN_DIR} COMPONENT RuntimeLibraries
  LIBRARY DESTINATION ${Slicer_INSTALL_QTLOADABLEMODULES_LIB_DIR} COMPONENT RuntimeLibraries
  ARCHIVE DESTINATION ${Slicer_INSTALL_QTLOADABLEMODULES_LIB_DIR} COMPONENT Development
  )

if(VTK_WRAP_PYTHON)
  include(vtkMacroKitPythonWrap)
  vtkMacroKitPythonWrap(
    KIT_NAME ${lib_name}
    KIT_SRCS ${${KIT}_SRCS}
    KIT_INSTALL_BIN_DIR ${Slicer_INSTALL_QTLOADABLEMODULES_BIN_DIR}
    KIT_INSTALL_LIB_DIR ${Slicer_INSTALL_QTLOADABLEMODULES_LIB_DIR}
    )
  set_target_properties(${lib_name}Python PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${Slicer_QTLOADABLEMODULES_BIN_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${Slicer_QTLOADABLEMODULES_LIB_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${Slicer_QTLOADABLEMODULES_LIB_DIR}"
    )
  export(TARGETS ${lib_name}Python APPEND FILE ${${PROJECT_NAME}_EXPORT_FILE})
endif()

set(${PROJECT_NAME}_INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}
  CACHE INTERNAL "${PROJECT_NAME} include dirs" FORCE)
