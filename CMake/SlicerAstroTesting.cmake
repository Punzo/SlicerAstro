#-----------------------------------------------------------------------------
# The runner of the Python unit tests (SlicerAstroUnitTest.py): the time and
# the result of each method in the log of the test.
set(SLICERASTRO_UNITTEST_RUNNER_DIR ${CMAKE_CURRENT_LIST_DIR})

#-----------------------------------------------------------------------------
# The arguments of Slicer for the Python tests: without the CLI modules, as the
# generic tests of the modules of Slicer (SlicerMacroBuildScriptedModule). No
# SlicerAstro module is a CLI or uses one: the tests do not depend on them (the
# start of Slicer runs each CLI for its XML description, a CLI that fails it
# fails the test), then the module paths of the extension.
#
# With a multi-configuration generator (Visual Studio, Xcode) the libraries of
# the loadable modules are in a folder of the configuration
# (qt-loadable-modules/Release), which _slicer_python_test_append_module_paths
# does not list: Slicer looks for the modules only in the folders given, not
# in their subfolders, so no loadable module of the extension was found
# (AstroVolume "failed to be loaded" as a dependency of every module). The
# folder of the configuration of the test ($<CONFIG>, ctest -C) is added, as
# Slicer lists it in the launcher of an extension build
# (SlicerExtensionCPack: qt-loadable-modules/<config>).
function(_slicerastro_python_test_slicer_args var)
  set(_args ${${var}})
  if(NOT "--disable-cli-modules" IN_LIST _args)
    list(APPEND _args --disable-cli-modules)
  endif()
  _slicer_python_test_append_module_paths(_args)
  if(CMAKE_CONFIGURATION_TYPES
     AND "--additional-module-paths" IN_LIST _args
     AND NOT "--disable-loadable-modules" IN_LIST _args)
    list(APPEND _args ${CMAKE_BINARY_DIR}/${Slicer_QTLOADABLEMODULES_LIB_DIR}/$<CONFIG>)
  endif()
  set(${var} ${_args} PARENT_SCOPE)
endfunction()

function(_slicerastro_unittest_code module_dir testname var)
  set(${var} "import sys\; sys.path.insert(0, '${SLICERASTRO_UNITTEST_RUNNER_DIR}')\; import SlicerAstroUnitTest\; SlicerAstroUnitTest.run(['${CMAKE_CURRENT_BINARY_DIR}', '${module_dir}'], '${testname}')" PARENT_SCOPE)
endfunction()

#-----------------------------------------------------------------------------
# slicerastro_add_python_unittest(SCRIPT <file.py> [SLICER_ARGS ...])
#
# slicer_add_python_unittest (same test, py_<Script>), with the runner of
# SlicerAstro: one start of Slicer for all the methods, the time and the
# result of each method in the log.
function(slicerastro_add_python_unittest)
  set(oneValueArgs SCRIPT)
  set(multiValueArgs SLICER_ARGS)
  cmake_parse_arguments(MY "" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})
  get_filename_component(_module ${MY_SCRIPT} NAME_WE)
  get_filename_component(_script_dir ${MY_SCRIPT} PATH)
  if("${_script_dir}" STREQUAL "")
    set(_script_dir ${CMAKE_CURRENT_SOURCE_DIR})
  endif()
  _slicerastro_python_test_slicer_args(MY_SLICER_ARGS)
  _slicerastro_unittest_code(${_script_dir} ${_module} _code)
  ExternalData_add_test(${Slicer_ExternalData_DATA_MANAGEMENT_TARGET}
    NAME py_${_module}
    COMMAND ${Slicer_LAUNCHER_EXECUTABLE}
    --no-splash
    --testing
    ${Slicer_ADDITIONAL_LAUNCHER_SETTINGS}
    ${MY_SLICER_ARGS}
    --python-code "${_code}"
    )
endfunction()

#-----------------------------------------------------------------------------
# slicerastro_add_python_unittest_methods(SCRIPT <file.py> CLASS <TestCase class>
#                                         [METHODS <test_a> <test_b> ...])
#
# One CTest test per test method of a Python unit test (py_<Script>_<method>),
# instead of one test running all of them (slicer_add_python_unittest): the
# methods of a long test run in parallel, each in its own Slicer process (and
# display). unittest calls setUp before each method. Without METHODS: all
# the methods "def test_..." of the script.
function(slicerastro_add_python_unittest_methods)
  set(oneValueArgs SCRIPT CLASS)
  set(multiValueArgs METHODS SLICER_ARGS)
  cmake_parse_arguments(MY "" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})
  get_filename_component(_module ${MY_SCRIPT} NAME_WE)
  if(NOT MY_METHODS)
    file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/${MY_SCRIPT} _definitions REGEX "^    def test_[A-Za-z0-9_]+\\(self\\)")
    foreach(_definition IN LISTS _definitions)
      string(REGEX REPLACE "^    def (test_[A-Za-z0-9_]+)\\(self\\).*" "\\1" _method "${_definition}")
      list(APPEND MY_METHODS ${_method})
    endforeach()
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${MY_SCRIPT})
  _slicerastro_python_test_slicer_args(MY_SLICER_ARGS)
  foreach(_method IN LISTS MY_METHODS)
    _slicerastro_unittest_code(${CMAKE_CURRENT_SOURCE_DIR} ${_module}.${MY_CLASS}.${_method} _code)
    ExternalData_add_test(${Slicer_ExternalData_DATA_MANAGEMENT_TARGET}
      NAME py_${_module}_${_method}
      COMMAND ${Slicer_LAUNCHER_EXECUTABLE}
      --no-splash
      --testing
      ${Slicer_ADDITIONAL_LAUNCHER_SETTINGS}
      ${MY_SLICER_ARGS}
      --python-code "${_code}"
      )
  endforeach()
endfunction()
