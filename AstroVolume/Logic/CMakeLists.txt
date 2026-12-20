project(vtkSlicer${MODULE_NAME}ModuleLogic)

set(KIT ${PROJECT_NAME})

set(${KIT}_EXPORT_DIRECTIVE "VTK_SLICERASTRO_${MODULE_NAME_UPPER}_MODULE_LOGIC_EXPORT")

set(${KIT}_INCLUDE_DIRECTORIES
   ${CMAKE_CURRENT_SOURCE_DIR}/../MRML
   ${CMAKE_CURRENT_BINARY_DIR}/../MRML
   ${CMAKE_CURRENT_BINARY_DIR}/../../
   ${WCSLIB_INCLUDE_DIR}
   ${CFITSIO_INCLUDE_DIR}
   ${vtkFits_INCLUDE_DIRS}
   ${vtkAstroCoordinates_INCLUDE_DIRS}
   ${Slicer_AstroLibs_INCLUDE_DIRS}
   ${vtkSlicerVolumeRenderingModuleLogic_INCLUDE_DIRS}
   ${vtkSlicerVolumeRenderingModuleMRML_INCLUDE_DIRS}
   ${vtkSlicerSegmentationsModuleMRML_INCLUDE_DIRS}
  )

set(${KIT}_SRCS
  vtkSlicer${MODULE_NAME}Logic.cxx
  vtkSlicer${MODULE_NAME}Logic.h
  )

set(${KIT}_TARGET_LIBRARIES
  vtkSlicerAstroVolumeModuleMRML
  vtkAstroCoordinates
  vtkSlicerVolumesModuleLogic
  vtkSlicerUnitsModuleLogic
  vtkSlicerVolumeRenderingModuleMRML
  vtkSlicerVolumeRenderingModuleLogic
  vtkSlicerTerminologiesModuleLogic
  vtkSlicerSegmentationsModuleMRML
  )

#-----------------------------------------------------------------------------
SlicerMacroBuildModuleLogic(
  NAME ${KIT}
  EXPORT_DIRECTIVE ${${KIT}_EXPORT_DIRECTIVE}
  INCLUDE_DIRECTORIES ${${KIT}_INCLUDE_DIRECTORIES}
  SRCS ${${KIT}_SRCS}
  TARGET_LIBRARIES ${${KIT}_TARGET_LIBRARIES}
  )
