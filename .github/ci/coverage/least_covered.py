"""The files with the most lines not covered by the tests, C++ (gcovr
--json-summary) and Python (coverage.py json): where tests are missing.

    least_covered.py <cxx-summary.json> <python.json> [count]

Printed (the job log), and in the summary of the run (GITHUB_STEP_SUMMARY).
"""

import json
import os
import sys


def cxxFiles(path):
    with open(path) as f:
        report = json.load(f)
    for entry in report.get("files", []):
        total = entry.get("line_total", 0)
        covered = entry.get("line_covered", 0)
        yield entry["filename"], total, total - covered


def pythonFiles(path):
    with open(path) as f:
        report = json.load(f)
    for name, entry in report.get("files", {}).items():
        summary = entry.get("summary", {})
        yield name, summary.get("num_statements", 0), summary.get("missing_lines", 0)


def table(title, files, count):
    rows = sorted((row for row in files if row[1] > 0), key=lambda row: (-row[2], row[0]))[:count]
    lines = [f"#### {title}: the {len(rows)} files with the most lines not covered", "",
             "| not covered | lines | covered | file |", "|---:|---:|---:|---|"]
    for name, total, missed in rows:
        lines.append(f"| {missed} | {total} | {100. * (total - missed) / total:.0f}% | {name} |")
    return "\n".join(lines) + "\n"


def main():
    cxx, python = sys.argv[1], sys.argv[2]
    count = int(sys.argv[3]) if len(sys.argv) > 3 else 20
    text = ""
    for title, path, reader in (("C++", cxx, cxxFiles), ("Python", python, pythonFiles)):
        try:
            text += table(title, reader(path), count) + "\n"
        except (OSError, ValueError, KeyError) as error:
            text += f"#### {title}: no report ({error})\n\n"
    print(text)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a") as f:
            f.write("### Code coverage\n\n" + text)


if __name__ == "__main__":
    main()
