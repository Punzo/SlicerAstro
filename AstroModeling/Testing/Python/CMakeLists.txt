# (the tests are scripted module tests: QtTesting is not needed)
if(Slicer_USE_PYTHONQT)
  slicerMacroBuildScriptedModule(
    NAME AstroModelingSelfTest
    SCRIPTS AstroModelingSelfTest.py
    )
  # one test per method (they run in parallel)
  slicerastro_add_python_unittest_methods(SCRIPT AstroModelingSelfTest.py CLASS AstroModelingSelfTestTest)
  # the licence approval starts without the setting of the approval: alone,
  # since the other tests of the module accept the licence in the settings
  # file that the 3D Slicer processes of the tests share
  set_tests_properties(py_AstroModelingSelfTest_test_LicenceApproval PROPERTIES RUN_SERIAL TRUE)
endif()
