"""Runner of the Python unit tests of SlicerAstro in CTest (the tests added by
slicerastro_add_python_unittest and slicerastro_add_python_unittest_methods).

As slicer.testing.runUnitTest, which it replaces, plus the time and the result
of each method in the log, without a start of Slicer per method:
  - before each method: "SlicerAstro test started <time> <method>" (the last
    one in the log of a test that hangs or crashes is the method that did);
  - after the run: the methods from the slowest, one line each,
    "SlicerAstro test time <seconds> s <result> <method>" (the CI prints the
    slowest of all the tests from these lines).
ASCII only: the consoles of Windows.
"""

import sys
import time
import unittest


class _TimedResult(unittest.TextTestResult):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.times = []
        self._start = None
        self._outcome = None

    def startTest(self, test):
        print(f"SlicerAstro test started {time.strftime('%H:%M:%S')} {test.id()}", flush=True)
        self._start = time.perf_counter()
        self._outcome = "ok"
        super().startTest(test)

    def addError(self, test, err):
        self._outcome = "ERROR"
        super().addError(test, err)

    def addFailure(self, test, err):
        self._outcome = "FAIL"
        super().addFailure(test, err)

    def addSkip(self, test, reason):
        self._outcome = "skipped"
        super().addSkip(test, reason)

    def addExpectedFailure(self, test, err):
        self._outcome = "expected-failure"
        super().addExpectedFailure(test, err)

    def addUnexpectedSuccess(self, test):
        self._outcome = "UNEXPECTED-SUCCESS"
        super().addUnexpectedSuccess(test)

    def addSubTest(self, test, subtest, err):
        if err is not None:
            self._outcome = "FAIL" if issubclass(err[0], test.failureException) else "ERROR"
        super().addSubTest(test, subtest, err)

    def stopTest(self, test):
        super().stopTest(test)
        if self._start is not None:
            self.times.append((time.perf_counter() - self._start, self._outcome, test.id()))
            self._start = None
        sys.stdout.flush()
        sys.stderr.flush()


def run(paths, testname):
    """Runs the unit tests testname (module, class or method) found in paths;
    raises (slicer.testing.exitFailure) if one fails."""
    import slicer.testing

    sys.path.extend(paths)
    print("-------------------------------------------")
    print(f"path: {paths}\ntestname: {testname}")
    print("-------------------------------------------", flush=True)
    suite = unittest.TestLoader().loadTestsFromName(testname)
    runner = unittest.TextTestRunner(verbosity=2, resultclass=_TimedResult)
    start = time.perf_counter()
    result = runner.run(suite)
    print(f"SlicerAstro test methods of {testname}, from the slowest "
          f"({time.perf_counter() - start:.1f} s in all):")
    for seconds, outcome, name in sorted(result.times, reverse=True):
        print(f"SlicerAstro test time {seconds:8.1f} s {outcome} {name}")
    sys.stdout.flush()
    if not result.wasSuccessful():
        slicer.testing.exitFailure()
    slicer.testing.exitSuccess()
