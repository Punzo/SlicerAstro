#!/bin/bash
# Build 3D Slicer (Release, Qt 6 or Qt 5, without the parts SlicerAstro does not
# use), SlicerAstro against it, and run the tests of SlicerAstro.
#
#   build-extension.sh <SlicerAstro source dir> <work dir>
#
# Environment:
#   Qt6_DIR           Qt 6 CMake directory, or
#   Qt5_DIR           Qt 5 CMake directory (e.g. Kitware's build environment
#                     slicer/buildenv-qt5-almalinux8-gcc14, the one of the
#                     Linux packages of the Slicer factory)
#   SLICER_REPOSITORY 3D Slicer repository (default: GitHub)
#   SLICER_SHA        3D Slicer commit (default: the one SlicerAstro is developed with)
#   JOBS              parallel jobs (default: number of processors)
#   SLICER_TIME_LIMIT time limit of the 3D Slicer build in minutes (default: none);
#                     when reached the script stops (exit code 124): the compiler
#                     cache keeps what was built for the next run
#   CTEST_EXCLUDE     regular expression of tests not run (default: none)
#   SLICER_VTK_DEBUG_LEAKS  ON: VTK counts its objects and reports the leaked
#                     ones at exit (the tests fail on "vtkDebugLeaks has
#                     detected LEAKS"); default OFF
#
# ccache is used if installed (CCACHE_DIR, CCACHE_MAXSIZE).
set -euo pipefail

SOURCE=$(realpath "$1")
WORK=$(realpath -m "$2")
if [ -n "${Qt6_DIR:-}" ]; then
  QT_ARGS=(-DQt6_DIR:PATH="$Qt6_DIR" -DSlicer_BUILD_WEBENGINE_SUPPORT:BOOL=OFF)
elif [ -n "${Qt5_DIR:-}" ]; then
  # with Qt WebEngine, as the Linux packages of the Slicer factory (its Qt 5.15.2
  # libraries, built with an old GCC, export libstdc++ template instances: the
  # tests check that SlicerAstro works next to them)
  QT_ARGS=(-DQt5_DIR:PATH="$Qt5_DIR" -DSlicer_BUILD_WEBENGINE_SUPPORT:BOOL=ON)
else
  echo "Qt6_DIR or Qt5_DIR must be set" >&2
  exit 1
fi
SLICER_REPOSITORY=${SLICER_REPOSITORY:-https://github.com/Slicer/Slicer.git}
SLICER_SHA=${SLICER_SHA:-68c53a076dd5e7c30555b45ec7a344290510be2c}
JOBS=${JOBS:-$(nproc)}
mkdir -p "$WORK"
cd "$WORK"

# compiler cache: ccache as compiler launcher of all the CMake projects of the
# superbuilds (CMake initializes CMAKE_<LANG>_COMPILER_LAUNCHER from the
# environment). The compilers themselves are unchanged: link-time optimization
# (e.g. TBB) runs the compiler again, which fails through an old ccache (GCC 14
# "internal compiler error" in Kitware's AlmaLinux 8 build environment).
if command -v ccache > /dev/null; then
  export CMAKE_C_COMPILER_LAUNCHER=ccache CMAKE_CXX_COMPILER_LAUNCHER=ccache
  export CCACHE_BASEDIR="$WORK" CCACHE_COMPRESS=1 CCACHE_SLOPPINESS=time_macros,include_file_mtime
  ccache --zero-stats > /dev/null
fi

echo "== 3D Slicer $SLICER_SHA"
if [ ! -d Slicer/.git ]; then
  git init -q Slicer
  git -C Slicer remote add origin "$SLICER_REPOSITORY"
fi
git -C Slicer fetch -q --depth 1 origin "$SLICER_SHA"
git -C Slicer checkout -q FETCH_HEAD

cmake -S Slicer -B Slicer-build \
  -DCMAKE_BUILD_TYPE:STRING=Release \
  "${QT_ARGS[@]}" \
  -DBUILD_TESTING:BOOL=OFF \
  -DSlicer_BUILD_DOCUMENTATION:BOOL=OFF \
  -DSlicer_BUILD_DICOM_SUPPORT:BOOL=OFF \
  -DSlicer_BUILD_DIFFUSION_SUPPORT:BOOL=OFF \
  -DSlicer_BUILD_BRAINSTOOLS:BOOL=OFF \
  -DSlicer_BUILD_CLI:BOOL=OFF \
  -DSlicer_BUILD_LEGACY_CLI:BOOL=OFF \
  -DSlicer_BUILD_EXTENSIONMANAGER_SUPPORT:BOOL=OFF \
  -DSlicer_BUILD_APPLICATIONUPDATE_SUPPORT:BOOL=OFF \
  -DSlicer_BUILD_MULTIMEDIA_SUPPORT:BOOL=OFF \
  -DSlicer_BUILD_QT_DESIGNER_PLUGINS:BOOL=OFF \
  -DSlicer_BUILD_I18N_SUPPORT:BOOL=OFF \
  -DSlicer_BUILD_USAGE_LOGGING_SUPPORT:BOOL=OFF \
  -DSlicer_USE_QtTesting:BOOL=OFF \
  -DSlicer_USE_SimpleITK:BOOL=OFF \
  -DSlicer_USE_VTK_DEBUG_LEAKS:BOOL=${SLICER_VTK_DEBUG_LEAKS:-OFF}

# summary lines as GitHub annotations (readable without the job log)
notice() { [ -n "${GITHUB_ACTIONS:-}" ] && echo "::notice title=$1::$2" || echo "== $1: $2"; }
start=$SECONDS

# A build stopped by the network (GitHub not answering a git clone of the
# superbuild for a few minutes: run 50409697824) is built again (up to 3
# attempts, 2 min apart): it goes on where it stopped, within the time limit.
network_error='unable to access|Failed to clone|Could not resolve host|Failed to connect to|Connection timed out|Connection reset|early EOF|RPC failed|returned error: 5[0-9][0-9]|error: downloading'
for attempt in 1 2 3; do
  status=0
  if [ -n "${SLICER_TIME_LIMIT:-}" ]; then
    left=$(( SLICER_TIME_LIMIT * 60 - (SECONDS - start) ))
    if [ "$left" -le 0 ]; then
      status=124
      break
    fi
    timeout --signal=TERM "${left}s" cmake --build Slicer-build -j "$JOBS" 2>&1 | tee build-attempt.log || status=$?
  else
    cmake --build Slicer-build -j "$JOBS" 2>&1 | tee build-attempt.log || status=$?
  fi
  if [ "$status" -eq 0 ] || [ "$status" -eq 124 ] || [ "$attempt" -eq 3 ] \
     || ! tail -n 3000 build-attempt.log | grep -qE "$network_error"; then
    break
  fi
  echo "::warning title=Build::network error, attempt $attempt: built again in 2 min ($(tail -n 3000 build-attempt.log | grep -m1 -E "$network_error" | cut -c1-200))"
  sleep 120
done
rm -f build-attempt.log
if [ "$status" -ne 0 ]; then
  [ "$status" -eq 124 ] && echo "== 3D Slicer build stopped at the time limit (${SLICER_TIME_LIMIT} min): run again"
  exit "$status"
fi
notice "3D Slicer" "built in $(( (SECONDS - start) / 60 )) min"

# numpy/scipy references of the smoothing tests (scipy is not part of 3D Slicer);
# pyvo and astropy of the sky search (AstroVO), installed on request by the
# extension (bundled in SlicerAstroApp)
"$WORK/Slicer-build/python-install/bin/PythonSlicer" -m pip install -q scipy \
  -r "$SOURCE/AstroVO/Resources/requirements.txt"

echo "== SlicerAstro"
# As on the macOS machines of the Slicer factory: the compilers of 3D Slicer
# (SlicerConfig.cmake: find_package(Slicer) accepts no other path) given to
# the top-level CMake only, the default ones of the environment unusable
# (CC=CXX=/dev/null), so a third-party library (SuperBuild/External_*.cmake)
# not given the compilers of SlicerAstro fails here too
slicer_config="$WORK/Slicer-build/Slicer-build/SlicerConfig.cmake"
cc_path=$(sed -n 's/^set(Slicer_CMAKE_C_COMPILER *"\(.*\)")$/\1/p' "$slicer_config")
cxx_path=$(sed -n 's/^set(Slicer_CMAKE_CXX_COMPILER *"\(.*\)")$/\1/p' "$slicer_config")
if [ -z "$cc_path" ] || [ -z "$cxx_path" ]; then
  echo "The compilers of 3D Slicer are not in $slicer_config" >&2
  exit 1
fi
echo "Compilers of 3D Slicer: $cc_path, $cxx_path"
CC=/dev/null CXX=/dev/null cmake -S "$SOURCE" -B SlicerAstro-build \
  -DCMAKE_BUILD_TYPE:STRING=Release \
  -DCMAKE_C_COMPILER:FILEPATH="$cc_path" \
  -DCMAKE_CXX_COMPILER:FILEPATH="$cxx_path" \
  -DSlicer_DIR:PATH="$WORK/Slicer-build/Slicer-build" \
  -DBUILD_TESTING:BOOL=ON
CC=/dev/null CXX=/dev/null cmake --build SlicerAstro-build -j "$JOBS"
notice "SlicerAstro" "built, $(( (SECONDS - start) / 60 )) min since the start"

if command -v ccache > /dev/null; then
  ccache --show-stats || true
  notice "ccache" "$(ccache --print-stats 2>/dev/null | grep -E '^(direct_cache_hit|preprocessed_cache_hit|cache_miss|files_in_cache|cache_size_kibibyte)' | tr '\t\n' '= ' )"
fi

echo "== Tests"
cd SlicerAstro-build/inner-build
export SLICERASTRO_COMPRESS_MOUSE_MOVES=0
status=0
export QT_QPA_PLATFORM=xcb
# (the GUI tests run on their own Xvfb displays when Xvfb is found at
# configure time, SLICERASTRO_TEST_DISPLAYS: 4 at a time on the 4 cores of the
# runner)
if command -v xvfb-run > /dev/null; then
  xvfb-run -a -s "-screen 0 1600x1000x24" \
    ctest -j 4 --output-on-failure --timeout 1800 ${CTEST_EXCLUDE:+-E "$CTEST_EXCLUDE"} > ctest.log 2>&1 || status=$?
else
  # no xvfb-run (e.g. AlmaLinux): an X server of our own
  Xvfb :98 -screen 0 1600x1000x24 +extension GLX +render -noreset > /dev/null 2>&1 &
  xvfbPid=$!
  sleep 2
  DISPLAY=:98 ctest -j 4 --output-on-failure --timeout 1800 ${CTEST_EXCLUDE:+-E "$CTEST_EXCLUDE"} > ctest.log 2>&1 || status=$?
  kill $xvfbPid 2> /dev/null || true
fi
cat ctest.log
# the Python test methods, from the slowest (CMake/SlicerAstroUnitTest.py)
grep -ho 'SlicerAstro test time .*' Testing/Temporary/LastTest*.log* 2>/dev/null | sort -u \
  | awk '{printf "%9.1f  %-10s %s\n", $4, $6, $7}' | sort -rn > method-timings.txt || true
if [ -s method-timings.txt ]; then
  echo "== The slowest test methods"
  head -25 method-timings.txt
  notice "Slowest test methods" "$(head -8 method-timings.txt | awk '{printf "%s %.0fs; ", $3, $1}')"
fi
notice "Tests" "$(grep -E 'tests passed|No tests were found' ctest.log | tail -1) $(grep -E '^\s+[0-9]+ - .*\((Failed|Timeout|Not Run|SEGFAULT|Exception)' ctest.log | tr -s ' ' | tr '\n' ';')"
exit $status
