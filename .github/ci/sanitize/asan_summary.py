#!/usr/bin/env python3
"""Summary (Markdown) of the sanitizer reports of a test run.

usage: asan_summary.py [--source <source dir>] [--ctest-log <LastTest.log>]
                       <ASan report files...>

AddressSanitizer: the report files (log_path). UndefinedBehaviorSanitizer:
the output of the tests kept by CTest (LastTest.log): the UBSan of GCC loaded
with ASan writes to stderr only.

The tests run with halt_on_error=0: a process can report several errors,
and the same error is reported by each test that reaches it. The errors
are grouped by kind and first frame in the source directory (else the first
one outside the runtime: an error in an interceptor such as strlen is in
its caller; inlined Qt or STL code is in the code that calls it), with the
number of reports, the tests and the stacks of the first report (ASan: the
access, the allocation and the release, 16 frames each).

Exit status: 1 if there is a report.
"""

import re
import sys

FRAME = re.compile(r"^\s+#(\d+) ")
LOCATION = re.compile(r"^\s+#\d+ 0x[0-9a-f]+ in ")
KEEP = re.compile(r"^(READ|WRITE|0x|freed|previously|allocated|SUMMARY|=+\d+=+ERROR)")
UBSAN_ERROR = re.compile(r"^(\S+:\d+:\d+): runtime error: (.*)$")
CTEST_TEST = re.compile(r"^\d+/\d+ Test: (\S+)")
RUNTIME = ("libsanitizer", "/asan/", "/ubsan/", "compiler-rt")


def stack(lines):
    """The first stack (frames) of lines."""
    frames = []
    for line in lines:
        if FRAME.match(line):
            frames.append(line)
        elif frames:
            break
    return frames


def place(frames, source):
    """The frame in the source directory (else the first one outside the
    runtime), without its address."""
    for frame in frames:
        if source and source in frame:
            return LOCATION.sub("", frame).replace(source, "")
    for frame in frames:
        if not any(runtime in frame for runtime in RUNTIME):
            return LOCATION.sub("", frame)
    return ""


def asanErrors(path):
    """(command, [lines of each error]) of an ASan report file."""
    command = ""
    blocks = []
    block = None
    with open(path, errors="replace") as report:
        for line in report:
            line = line.rstrip("\n")
            if line.startswith("Command:") and not command:
                command = line[len("Command:"):].strip()
            if "ERROR: AddressSanitizer" in line:
                block = []
                blocks.append(block)
            if block is None:
                continue
            frame = FRAME.match(line)
            if KEEP.match(line) or (frame and int(frame.group(1)) < 16):
                block.append(line)
            if line.startswith("SUMMARY:"):
                block = None
    return command, blocks


def asanKey(block, source):
    kind = "?"
    match = re.search(r"ERROR: AddressSanitizer: (\S+)", block[0])
    if match:
        kind = match.group(1)
    where = place(stack(block[1:]), source)
    if where:
        return kind + " in " + where
    return next((line for line in block if line.startswith("SUMMARY:")), block[0])


def ubsanErrors(path):
    """([(test, [lines of the error])], number of tests) of the output of the
    tests (CTest); None if the file cannot be read."""
    errors = []
    tests = 0
    test = ""
    block = None
    try:
        log = open(path, errors="replace")
    except OSError:
        return None
    with log:
        for line in log:
            line = line.rstrip("\n")
            match = CTEST_TEST.match(line)
            if match:
                test = match.group(1)
                tests += 1
                block = None
                continue
            if UBSAN_ERROR.match(line):
                block = [line]
                errors.append((test, block))
                continue
            if block is not None:
                frame = FRAME.match(line)
                if frame and int(frame.group(1)) < 16:
                    block.append(line)
                elif not frame and len(block) > 1:
                    block = None
    return errors, tests


def ubsanKey(block, source):
    location, message = UBSAN_ERROR.match(block[0]).groups()
    # the values in the message vary (e.g. "2147483647 + 1"): not in the key
    message = re.sub(r"0x[0-9a-f]+", "ADDRESS", message)
    message = re.sub(r"(?<![\w.])-?(\d+(\.\d+)?(e[+-]?\d+)?|nan|inf)(?![\w.])", "N", message)
    where = place(stack(block[1:]), source)
    if source:
        location = location.replace(source, "")
    # the frame in the source directory when the error is elsewhere (e.g. in
    # an inline function of a header of VTK)
    line = location.rsplit(":", 1)[0]
    return f"{message} at {location}" + (f" (in {where})" if where and line not in where else "")


def group(groups, key, origin, block):
    entry = groups.setdefault(key, {"count": 0, "origins": [], "block": block})
    entry["count"] += 1
    if origin and origin not in entry["origins"]:
        entry["origins"].append(origin)


def write(title, label, groups):
    reports = sum(entry["count"] for entry in groups.values())
    print(f"## {title}: {reports} report(s), {len(groups)} distinct error(s)")
    print()
    for key, entry in sorted(groups.items(), key=lambda item: -item[1]["count"]):
        print(f"### {key[:300]}")
        print()
        print(f"{entry['count']} report(s), {len(entry['origins'])} {label}, e.g.:")
        print()
        print("```")
        for origin in entry["origins"][:5]:
            print(origin[:300])
        print("\n".join(entry["block"][:80]))
        print("```")
        print()


def main(arguments):
    source = ""
    ctestLog = ""
    while len(arguments) > 1 and arguments[0] in ("--source", "--ctest-log"):
        if arguments[0] == "--source":
            source = arguments[1].rstrip("/") + "/"
        else:
            ctestLog = arguments[1]
        arguments = arguments[2:]

    asan = {}
    for path in arguments:
        command, blocks = asanErrors(path)
        for block in blocks:
            group(asan, asanKey(block, source), f"Command: {command}" if command else "", block)
    ubsan = {}
    read = ""
    if ctestLog:
        # the output of the tests read (else no UBSan report would be a
        # false result)
        result = ubsanErrors(ctestLog)
        if result is None or result[1] == 0:
            print(f"The output of the tests cannot be read ({ctestLog}): no UndefinedBehaviorSanitizer result.")
            return 1
        errors, tests = result
        read = f" (the output of {tests} tests read)"
        for test, block in errors:
            group(ubsan, ubsanKey(block, source), f"Test: {test}" if test else "", block)

    if not asan and not ubsan:
        print(f"No sanitizer report (AddressSanitizer, UndefinedBehaviorSanitizer){read}.")
        return 0
    asanReports = sum(entry["count"] for entry in asan.values())
    ubsanReports = sum(entry["count"] for entry in ubsan.values())
    print(f"AddressSanitizer: {asanReports} report(s), {len(asan)} distinct; "
          f"UndefinedBehaviorSanitizer: {ubsanReports} report(s), {len(ubsan)} distinct{read}.")
    print()
    if asan:
        write("AddressSanitizer", "process(es)", asan)
    if ubsan:
        write("UndefinedBehaviorSanitizer", "test(s)", ubsan)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
