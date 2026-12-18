# (the tests are scripted module tests: QtTesting is not needed)
if(Slicer_USE_PYTHONQT)
  slicerMacroBuildScriptedModule(
    NAME AstroSmoothingSelfTest
    SCRIPTS AstroSmoothingSelfTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroSmoothingSelfTest.py)
endif()
