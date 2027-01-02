#!/usr/bin/env python3
"""How many clocks of a C± test that never ends are worth simulating.

A test whose program is a `while (1)` runs to the end of the testbench's
100,000 clocks, and nearly all of them repeat the same turn of the loop. This
script runs each such test on the instruction-set simulator
(Scripts/iss/sapho_iss.c) and looks at all it shows, cycle by cycle: the
address fetched, the words written to memory and put out, the ports read, the
stacks' depths and the links. It finds the cycle from which the trace repeats
to its end, and with what period. The test needs the cycles before that, two
periods, and a few more for the pipeline.

Compilers/CMMComp/Tests/sim_clocks.txt holds the clocks of each test that is
shortened this way. Scripts/regress.sh simulates the Verilog for that long and
still checks the 100,000 clocks on the instruction-set simulator
(Scripts/iss/iss_files.sh).

Usage: python3 Scripts/sim_clocks.py <sapho_iss> [work] [--check]
  work     the regression's folder of built tests (default .smoke/work)
  --check  exit 1 when a test of the list needs more clocks than the list
           gives; without it, the list is rewritten
"""

import concurrent.futures
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TESTS = os.path.join(ROOT, "Compilers", "CMMComp", "Tests")
LIST = os.path.join(TESTS, "sim_clocks.txt")
CLOCKS = 100000  # what regress.sh gives asmcomp
RUN = CLOCKS - 2  # the cycles the testbench shows of them (sapho_iss.c)
MARGIN = 50  # the reset and the pipeline
WORTH = CLOCKS // 2  # a test that needs more than this is left whole
# left whole: regress.sh compares all the words of sapho_all's links with
# model.py, and ResetCheck has a testbench of its own
WHOLE = {"sapho_all", "ResetCheck"}

HEADER = """# The clocks the regression simulates of each test that never ends: what its
# trace needs to show two turns of its loop. "<test> <clocks>" a line, written
# by Scripts/sim_clocks.py, which says how; a test not here runs its 100,000.
"""


def cycles_needed(trace):
    """The cycles before the trace repeats, and two periods of it; None if it never does."""
    back = trace[::-1]
    fail = [0] * (len(back) + 1)
    best = None
    k = 0
    for i in range(1, len(back)):
        while k and back[i] != back[k]:
            k = fail[k]
        if back[i] == back[k]:
            k += 1
        fail[i + 1] = k
        length, period = i + 1, i + 1 - k
        if length >= 3 * period:
            need = len(back) - length + 2 * period
            if best is None or need < best:
                best = need
    return best


def measure(iss, work, test):
    """The clocks the test needs; None when it ends by itself or does not repeat."""
    folder = os.path.join(work, test, test)
    base = os.path.join(folder, test)
    out = os.path.join(work, test, "sim_clocks")
    os.makedirs(out, exist_ok=True)
    run = subprocess.run(
        [
            iss,
            base + ".sv",
            base + "_inst.mif",
            base + "_data.mif",
            "-n",
            str(RUN),
            "-d",
            os.path.join(TESTS, test),
            "-o",
            out,
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    if run.returncode:
        sys.exit(f"sim_clocks: {test}: {run.stderr.strip()}")
    cycles = [[] for _ in range(RUN + 2)]
    for line in run.stdout.splitlines():
        cycle, what = line.split(" ", 1)
        cycles[int(cycle)].append(what)
    trace = [hash("\n".join(events)) for events in cycles[:RUN]]
    if trace[-1] == trace[-2] == trace[-3]:
        return None  # the halt loop: the testbench stops there by itself
    need = cycles_needed(trace)
    return need + MARGIN if need is not None else None


def main():
    args = [a for a in sys.argv[1:] if a != "--check"]
    if not args:
        sys.exit(__doc__)
    iss = os.path.abspath(args[0])
    work = os.path.abspath(args[1] if len(args) > 1 else os.path.join(ROOT, ".smoke", "work"))
    check = "--check" in sys.argv
    listed = {}
    if os.path.exists(LIST):
        with open(LIST, encoding="utf-8") as f:
            listed = {
                n: int(c)
                for n, c in (line.split() for line in f if line.strip() and line[0] != "#")
            }
    tests = (
        sorted(listed)
        if check
        else sorted(
            t
            for t in os.listdir(TESTS)
            if t not in WHOLE
            and os.path.isdir(os.path.join(TESTS, t, "golden_sim"))
            and os.path.exists(os.path.join(TESTS, t, t + ".cmm"))
            and os.path.exists(os.path.join(work, t, t, t + ".sv"))
        )
    )
    with concurrent.futures.ProcessPoolExecutor(4) as pool:
        need = dict(
            zip(
                tests,
                pool.map(measure, [iss] * len(tests), [work] * len(tests), tests),
                strict=False,
            )
        )
    if check:
        bad = [t for t in tests if need[t] is None or need[t] > listed[t]]
        for t in bad:
            print(
                f"sim_clocks: {t} needs {need[t] or CLOCKS} clocks, the list gives {listed[t]}"
                " (run Scripts/sim_clocks.py)"
            )
        if not bad:
            print(
                f"sim_clocks: {len(tests)} tests, each shows two turns of its loop"
                " in the clocks of the list"
            )
        sys.exit(1 if bad else 0)
    short = {t: n for t, n in need.items() if n is not None and n <= WORTH}
    with open(LIST, "w", encoding="utf-8", newline="\n") as f:
        f.write(HEADER + "".join(f"{t} {n}\n" for t, n in short.items()))
    print(
        f"sim_clocks: {len(short)} tests shortened, {sum(short.values())} clocks"
        f" in place of {CLOCKS * len(short)}"
    )


if __name__ == "__main__":
    main()
