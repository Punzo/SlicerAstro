#!/bin/bash
# AddressSanitizer of SlicerAstro: SlicerAstro built with -fsanitize=address
# (its own code: not the third-party libraries, not 3D Slicer) against an
# existing 3D Slicer build, its tests run with the ASan runtime preloaded in
# 3D Slicer (not instrumented).
#
# The instrumented code of SlicerAstro reports its reads and writes out of
# bounds and after free; the runtime replaces malloc and free in the whole
# process, so a double free or an invalid free is reported in any library.
# Each report: the stack of the access, of the allocation and of the release.
#
#   asan.sh <SlicerAstro source dir> <3D Slicer superbuild dir> <work dir>
#
# (the superbuild dir: the one that holds Slicer-build/SlicerConfig.cmake)
# Environment: Qt6_DIR or Qt5_DIR (as the 3D Slicer build), JOBS,
#              CTEST_EXCLUDE (regular expression of tests not run).
# Reports: <work dir>/asan/asan.<pid> (one file per process that had one),
#          <work dir>/asan/summary.md (also in the summary of the run).
set -euo pipefail

SOURCE=$(realpath "$1")
SLICER_SUPERBUILD=$(realpath "$2")
WORK=$(realpath -m "$3")
JOBS=${JOBS:-$(nproc)}
mkdir -p "$WORK"

QT_ARGS=()
[ -n "${Qt6_DIR:-}" ] && QT_ARGS=(-DQt6_DIR:PATH="$Qt6_DIR")
[ -n "${Qt5_DIR:-}" ] && QT_ARGS=(-DQt5_DIR:PATH="$Qt5_DIR")

# the compilers of 3D Slicer (find_package(Slicer) accepts no other), and the
# ASan runtime of this compiler
slicer_config="$SLICER_SUPERBUILD/Slicer-build/SlicerConfig.cmake"
cc_path=$(sed -n 's/^set(Slicer_CMAKE_C_COMPILER *"\(.*\)")$/\1/p' "$slicer_config")
cxx_path=$(sed -n 's/^set(Slicer_CMAKE_CXX_COMPILER *"\(.*\)")$/\1/p' "$slicer_config")
libasan=$("$cxx_path" -print-file-name=libasan.so)
if [ ! -e "$libasan" ]; then
  echo "No ASan runtime for $cxx_path ($libasan)" >&2
  exit 1
fi
echo "Compilers: $cc_path, $cxx_path; ASan runtime: $libasan"

# the compiler cache, as the build of the extension (build-extension.sh)
if command -v ccache > /dev/null; then
  export CMAKE_C_COMPILER_LAUNCHER=ccache CMAKE_CXX_COMPILER_LAUNCHER=ccache
  export CCACHE_BASEDIR="$WORK" CCACHE_COMPRESS=1 CCACHE_SLOPPINESS=time_macros,include_file_mtime
fi

echo "== SlicerAstro with AddressSanitizer"
cmake -S "$SOURCE" -B "$WORK/build" \
  -DCMAKE_BUILD_TYPE:STRING=RelWithDebInfo \
  -DCMAKE_C_COMPILER:FILEPATH="$cc_path" \
  -DCMAKE_CXX_COMPILER:FILEPATH="$cxx_path" \
  -DSlicer_DIR:PATH="$SLICER_SUPERBUILD/Slicer-build" \
  "${QT_ARGS[@]}" \
  -DSLICERASTRO_SANITIZE:STRING=address \
  -DBUILD_TESTING:BOOL=ON
cmake --build "$WORK/build" -j "$JOBS"
INNER="$WORK/build/inner-build"

echo "== Tests"
REPORTS="$WORK/asan"
rm -rf "$REPORTS"
mkdir -p "$REPORTS"
# - the runtime first in every process (3D Slicer, its launcher, Python):
#   the executables of 3D Slicer are not instrumented
# - no leak report (3D Slicer leaves its singletons at exit), no ODR check
#   (the libraries of the modules share static libraries)
# - no check of the allocation and release functions paired: 3D Slicer
#   releases with free() the z-buffer of the markups that VTK allocates with
#   new[] (vtkFastSelectVisiblePoints::UpdateZBuffer: SetArray without
#   VTK_DATA_ARRAY_DELETE), harmless for an array of floats, each test that
#   shows markups in 3D would stop there
# - the reports in files (the output of a test may not keep its stderr)
export LD_PRELOAD="$libasan"
export ASAN_OPTIONS="detect_leaks=0:detect_odr_violation=0:alloc_dealloc_mismatch=0:verify_asan_link_order=0:log_path=$REPORTS/asan:print_cmdline=1:malloc_context_size=30"
# the names of functions and lines in the stacks: llvm-symbolizer (of the
# runner: llvm-symbolizer-<version>), else the internal one of the runtime
symbolizer=$(command -v llvm-symbolizer || true)
if [ -z "$symbolizer" ]; then
  for candidate in /usr/bin/llvm-symbolizer-*; do
    [ -x "$candidate" ] && symbolizer=$candidate
  done
fi
if [ -n "$symbolizer" ]; then
  export ASAN_SYMBOLIZER_PATH="$symbolizer"
fi
export SLICERASTRO_COMPRESS_MOUSE_MOVES=0
export QT_QPA_PLATFORM=xcb
status=0
cd "$INNER"
# instrumented: about twice slower, a longer timeout
CTEST=(ctest -j "$JOBS" --output-on-failure --timeout 3600 ${CTEST_EXCLUDE:+-E "$CTEST_EXCLUDE"})
if command -v xvfb-run > /dev/null; then
  xvfb-run -a -s "-screen 0 1600x1000x24" "${CTEST[@]}" > ctest.log 2>&1 || status=$?
else
  "${CTEST[@]}" > ctest.log 2>&1 || status=$?
fi
unset LD_PRELOAD
cat ctest.log

echo "== Reports"
summary="$REPORTS/summary.md"
reports=("$REPORTS"/asan.*)
if [ ! -e "${reports[0]}" ]; then
  echo "No AddressSanitizer report." | tee "$summary"
else
  {
    echo "${#reports[@]} AddressSanitizer report(s):"
    echo
    for report in "${reports[@]}"; do
      echo "### $(basename "$report"): $(grep -m1 -oE 'ERROR: AddressSanitizer: [^ ]+( on [a-z]+)?' "$report" || echo '?')"
      echo
      echo '```'
      grep -m1 -E '^Command:' "$report" | cut -c1-300 || true
      # the access and the first frames of each stack (allocation, release)
      grep -E '^(READ|WRITE|0x|freed|previously|allocated|SUMMARY)| #([0-9]|1[0-5]) ' "$report" | head -70
      echo '```'
      echo
    done
  } | tee "$summary"
  status=1
fi
exit $status
