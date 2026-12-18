# (the tests are scripted module tests: QtTesting is not needed)
if(Slicer_USE_PYTHONQT)
  slicerMacroBuildScriptedModule(
    NAME AstroProfilesSelfTest
    SCRIPTS AstroProfilesSelfTest.py
    )
  slicerastro_add_python_unittest(SCRIPT AstroProfilesSelfTest.py)
endif()
