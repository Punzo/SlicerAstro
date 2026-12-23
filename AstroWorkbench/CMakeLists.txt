#-----------------------------------------------------------------------------
set(MODULE_NAME AstroWorkbench)

#-----------------------------------------------------------------------------
set(MODULE_PYTHON_SCRIPTS
  ${MODULE_NAME}.py
  ${MODULE_NAME}Lib/__init__.py
  ${MODULE_NAME}Lib/About.py
  ${MODULE_NAME}Lib/Astro.py
  ${MODULE_NAME}Lib/Contours.py
  ${MODULE_NAME}Lib/Export.py
  ${MODULE_NAME}Lib/Inspector.py
  ${MODULE_NAME}Lib/Measure.py
  ${MODULE_NAME}Lib/Sections.py
  ${MODULE_NAME}Lib/Views.py
  ${MODULE_NAME}Lib/Workbench.py
  ${MODULE_NAME}Lib/Scenes.py
  ${MODULE_NAME}Lib/VRBrush.py
  ${MODULE_NAME}Lib/VRControls.py
  ${MODULE_NAME}Lib/VRGestures.py
  ${MODULE_NAME}Lib/VRHands.py
  ${MODULE_NAME}Lib/VRHints.py
  ${MODULE_NAME}Lib/VRMarkups.py
  ${MODULE_NAME}Lib/VRMusic.py
  ${MODULE_NAME}Lib/VRNavigation.py
  ${MODULE_NAME}Lib/VRScene.py
  ${MODULE_NAME}Lib/VRSession.py
  ${MODULE_NAME}Lib/VRSetup.py
  )

set(MODULE_PYTHON_RESOURCES
  Resources/Icons/${MODULE_NAME}.png
  Resources/VR/Holst-Venus-MuseScore.ogg
  Resources/VR/MilkyWay.jpg
  Resources/VR/Hands/left.glb
  Resources/VR/Hands/right.glb
  Resources/VR/Hands/LICENSE.txt
  Resources/VR/Hands/README.md
  )

#-----------------------------------------------------------------------------
slicerMacroBuildScriptedModule(
  NAME ${MODULE_NAME}
  SCRIPTS ${MODULE_PYTHON_SCRIPTS}
  RESOURCES ${MODULE_PYTHON_RESOURCES}
  )

#-----------------------------------------------------------------------------
if(BUILD_TESTING)
  # one test per method (they run in parallel)
  slicerastro_add_python_unittest_methods(SCRIPT ${MODULE_NAME}.py CLASS AstroWorkbenchTest)
  # it measures how long the interface waits: alone, since the other tests
  # draw with the processor on the machines without a graphics card
  set_tests_properties(py_AstroWorkbench_test_OutOfCoreRendering PROPERTIES RUN_SERIAL TRUE)
endif()
