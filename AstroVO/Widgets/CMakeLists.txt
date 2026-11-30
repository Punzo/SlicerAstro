project(qSlicer${MODULE_NAME}ModuleWidgets)

set(KIT ${PROJECT_NAME})

set(${KIT}_EXPORT_DIRECTIVE "Q_SLICERASTRO_QTMODULES_${MODULE_NAME_UPPER}_WIDGETS_EXPORT")

set(${KIT}_INCLUDE_DIRECTORIES
  ${qSlicerAstroVolumeModuleWidgets_INCLUDE_DIRS}
  ${vtkSlicerAstroVolumeModuleLogic_INCLUDE_DIRS}
  ${vtkSlicerAstroVolumeModuleMRML_INCLUDE_DIRS}
  ${WCSLIB_INCLUDE_DIR}
  )

set(${KIT}_SRCS
  qSlicerAstroVOBrowser.cxx
  qSlicerAstroVOBrowser.h
  qSlicerAstroVODatabase.cxx
  qSlicerAstroVODatabase.h
  qSlicerAstroVOJobManager.cxx
  qSlicerAstroVOJobManager.h
  qSlicerAstroVOSamp.cxx
  qSlicerAstroVOSamp.h
  qSlicerAstroVOSampPanel.cxx
  qSlicerAstroVOSampPanel.h
  qSlicerAstroVOServicesPage.cxx
  qSlicerAstroVOServicesPage.h
  )

set(${KIT}_MOC_SRCS
  qSlicerAstroVOBrowser.h
  qSlicerAstroVODatabase.h
  qSlicerAstroVOJobManager.h
  qSlicerAstroVOSamp.h
  qSlicerAstroVOSampPanel.h
  qSlicerAstroVOServicesPage.h
  )

# the schema of the database and the TAP services of SlicerAstro
set(${KIT}_RESOURCES
  ../Resources/qSlicer${MODULE_NAME}ModuleWidgets.qrc
  )

if(Slicer_REQUIRED_QT_VERSION VERSION_GREATER_EQUAL "6")
  set(_astro_vo_qt Qt6::Network Qt6::Sql)
else()
  set(_astro_vo_qt Qt5::Network Qt5::Sql)
endif()

set(${KIT}_TARGET_LIBRARIES
  ${_astro_vo_qt}
  qSlicerAstroVolumeModuleWidgets
  vtkAstroCoordinates
  )

#-----------------------------------------------------------------------------
SlicerMacroBuildModuleWidgets(
  NAME ${KIT}
  EXPORT_DIRECTIVE ${${KIT}_EXPORT_DIRECTIVE}
  INCLUDE_DIRECTORIES ${${KIT}_INCLUDE_DIRECTORIES}
  SRCS ${${KIT}_SRCS}
  MOC_SRCS ${${KIT}_MOC_SRCS}
  TARGET_LIBRARIES ${${KIT}_TARGET_LIBRARIES}
  RESOURCES ${${KIT}_RESOURCES}
  WRAP_PYTHONQT
  )
