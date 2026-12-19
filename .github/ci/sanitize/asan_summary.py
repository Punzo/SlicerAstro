#!/usr/bin/env python3
"""Summary (Markdown) of the AddressSanitizer reports of a test run.

usage: asan_summary.py <report files...>

The tests run with halt_on_error=0: a process can report several errors,
and the same error is reported by each test that reaches it. The errors
are grouped by kind and first frame of the access outside the runtime (an
error in an interceptor such as strlen is in its caller), with the
number of reports, the tests (command lines) and the stacks of the first
report: the access, the allocation and the release, 16 frames each.
"""

import re
import sys

FRAME = re.compile(r"^\s+#(\d+) ")
LOCATION = re.compile(r"^\s+#\d+ 0x[0-9a-f]+ in ")
KEEP = re.compile(r"^(READ|WRITE|0x|freed|previously|allocated|SUMMARY|=+\d+=+ERROR)")


def errors(path):
    """(command, [lines of each error]) of a report file."""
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


def key(block):
    """Kind of the error and the first frame of the access outside the
    runtime (an error in an interceptor, e.g. strlen, is in its caller)."""
    kind = "?"
    match = re.search(r"ERROR: AddressSanitizer: (\S+)", block[0])
    if match:
        kind = match.group(1)
    started = False
    for line in block[1:]:
        if FRAME.match(line):
            started = True
            if "libsanitizer" not in line and "/asan/" not in line and "compiler-rt" not in line:
                return kind + " in " + LOCATION.sub("", line)
        elif started:
            break
    return next((line for line in block if line.startswith("SUMMARY:")), block[0])


def main(paths):
    groups = {}
    for path in paths:
        command, blocks = errors(path)
        for block in blocks:
            summary = key(block)
            group = groups.setdefault(summary, {"count": 0, "commands": [], "block": block})
            group["count"] += 1
            if command and command not in group["commands"]:
                group["commands"].append(command)
    reports = sum(group["count"] for group in groups.values())
    print(f"{reports} AddressSanitizer report(s), {len(groups)} distinct error(s):")
    print()
    for summary, group in sorted(groups.items(), key=lambda item: -item[1]["count"]):
        print(f"### {summary.replace('SUMMARY: AddressSanitizer: ', '')[:300]}")
        print()
        print(f"{group['count']} report(s), {len(group['commands'])} process(es), e.g.:")
        print()
        print("```")
        for command in group["commands"][:5]:
            print(f"Command: {command[:300]}")
        print("\n".join(group["block"][:80]))
        print("```")
        print()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
