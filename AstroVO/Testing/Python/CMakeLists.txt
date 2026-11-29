# sky search against a local server playing the archives (needs pyvo and
# astropy: AstroVO/Resources/requirements.txt)
if(Slicer_USE_PYTHONQT)
  slicerMacroBuildScriptedModule(
    NAME AstroVOTest
    SCRIPTS AstroVOTest.py
    )
  # one test per method (they run in parallel)
  slicerastro_add_python_unittest_methods(SCRIPT AstroVOTest.py CLASS AstroVOTestTest)
endif()
