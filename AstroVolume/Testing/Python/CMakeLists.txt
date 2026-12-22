# (the tests are scripted module tests: QtTesting is not needed)
if(Slicer_USE_PYTHONQT)
  slicerMacroBuildScriptedModule(
    NAME AstroVolumeSelfTest
    SCRIPTS AstroVolumeSelfTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroVolumeSelfTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroSliceViewsTest
    SCRIPTS AstroSliceViewsTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroSliceViewsTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroVolumeRenderingTest
    SCRIPTS AstroVolumeRenderingTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroVolumeRenderingTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroSegmentationMaskTest
    SCRIPTS AstroSegmentationMaskTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroSegmentationMaskTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroSceneTest
    SCRIPTS AstroSceneTest.py
    )
  # one test per method (they run in parallel)
  slicerastro_add_python_unittest_methods(SCRIPT AstroSceneTest.py CLASS AstroSceneTestTest)

  slicerMacroBuildScriptedModule(
    NAME AstroSceneCloseTest
    SCRIPTS AstroSceneCloseTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroSceneCloseTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroTerminologyTest
    SCRIPTS AstroTerminologyTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroTerminologyTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroCloudLassoTest
    SCRIPTS AstroCloudLassoTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroCloudLassoTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroFITSIOTest
    SCRIPTS AstroFITSIOTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroFITSIOTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroBackgroundLoadingTest
    SCRIPTS AstroBackgroundLoadingTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroBackgroundLoadingTest.py)

  # real data (TestingData-v1, SampleData-v2) against the values of astropy
  file(GLOB _real_data_values RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} RealData/*.json)
  slicerMacroBuildScriptedModule(
    NAME AstroFITSRealDataTest
    SCRIPTS AstroFITSRealDataTest.py
    RESOURCES ${_real_data_values}
    )
  slicerastro_add_python_unittest(SCRIPT AstroFITSRealDataTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroVolumeSegmentationsTest
    SCRIPTS AstroVolumeSegmentationsTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroVolumeSegmentationsTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroParametersNodesTest
    SCRIPTS AstroParametersNodesTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroParametersNodesTest.py)

  slicerMacroBuildScriptedModule(
    NAME AstroVolumeLogicTest
    SCRIPTS AstroVolumeLogicTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroVolumeLogicTest.py)
endif()
