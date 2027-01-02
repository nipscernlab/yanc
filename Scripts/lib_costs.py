#!/usr/bin/env python3
"""The program memory each mathematical function of C± costs (GitHub #214).

    python3 Scripts/lib_costs.py            prints the table of docs/library.md
    python3 Scripts/lib_costs.py --check    exit 1 if the page's table differs

A cost is the instructions and data words a program has beyond the same
program without the function, read from the "memories N instructions, M data
words" line yanc prints (32-bit processor, #FROUND 0, the defaults):

    real form     void main() { fout(0, f(fin(0))); }
                  against  void main() { fout(0, fin(0)); }
    pow(x, y)     void main() { fout(0, pow(fin(0), fin(0))); }
                  against the same base: the second fin(0) counts in it
    complex form  void main() { comp z = f(complex(fin(0), fin(0)));
                                fout(0, real(z)); fout(0, imag(z)); }
                  against the same program with complex(...) for f(...)

The page's table, the one between the markers
<!-- lib-costs --> and <!-- /lib-costs --> in docs/library.md, is this
script's output; --check compares the two, so a change to a routine that
moves a cost fails the regression until the page says so.

Uses bin/yanc, or $YANC_EXE (not $YANC_BIN, which Scripts/env.sh sets to the bin folder).
"""

import itertools
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PAGE = os.path.join(ROOT, "docs", "library.md")

# (name as the table writes it, the call with x as argument, takes a comp)
FUNCS = [
    ("`sqrt(x)`", "sqrt(X)", True),
    ("`exp(x)`", "exp(X)", True),
    ("`log(x)`", "log(X)", True),
    ("`sin(x)`", "sin(X)", True),
    ("`cos(x)`", "cos(X)", True),
    ("`tan(x)`", "tan(X)", True),
    ("`atan(x)`", "atan(X)", True),
    ("`sinh(x)`, `cosh(x)`", "sinh(X)", False),
    ("`tanh(x)`", "tanh(X)", False),
    ("`pow(x, y)`", "pow(X, fin(0))", False),
    ("`floor(x)`", "floor(X)", False),
    ("`ceil(x)`", "ceil(X)", False),
    ("`round(x)`", "round(X)", False),
]

REAL = "void main() { fout(0, %s); }\n"
COMP = "void main() { comp z = %s; fout(0, real(z)); fout(0, imag(z)); }\n"
CPLX = "complex(fin(0), fin(0))"


def yanc():
    y = os.environ.get("YANC_EXE") or os.path.join(ROOT, "bin", "yanc")
    if not os.path.exists(y) and os.path.exists(y + ".exe"):
        y += ".exe"
    return y


NUMBER = itertools.count(1)  # of the next program, one folder each


def measure(src, tmp):
    n = next(NUMBER)
    d = os.path.join(tmp, f"p{n:d}")
    os.makedirs(d)
    f = os.path.join(d, f"p{n:d}.cmm")
    with open(f, "w", encoding="utf8") as fh:
        fh.write(src)
    r = subprocess.run(
        [yanc(), os.path.basename(f)],
        cwd=d,
        capture_output=True,
        text=True,
        encoding="utf8",
        errors="replace",
    )
    m = re.search(r"memories\s+(\d+) instructions, (\d+) data words", r.stdout + r.stderr)
    if not m:
        sys.exit(f"lib_costs.py: yanc did not build\n{src}{r.stdout + r.stderr}")
    return int(m.group(1)), int(m.group(2))


def table():
    with tempfile.TemporaryDirectory() as tmp:
        bi, bd = measure(REAL % "fin(0)", tmp)
        ci, cd = measure(COMP % CPLX, tmp)
        rows = [
            "| function | cost: instructions, data words | also takes a `comp` |",
            "|---|---|---|",
        ]
        for name, call, comp in FUNCS:
            i, d = measure(REAL % call.replace("X", "fin(0)"), tmp)
            cell = "no"
            if comp:
                zi, zd = measure(COMP % call.replace("X", CPLX), tmp)
                cell = f"yes ({zi - ci:d}, {zd - cd:d})"
            rows.append(f"| {name} | {i - bi:d}, {d - bd:d} | {cell} |")
        return "\n".join(rows), (bi, bd), (ci, cd)


def page_table():
    text = open(PAGE, encoding="utf8").read()
    m = re.search(r"<!-- lib-costs -->\n(.*?)\n<!-- /lib-costs -->", text, re.S)
    if not m:
        sys.exit("lib_costs.py: no <!-- lib-costs --> block in docs/library.md")
    return m.group(1).strip()


def main():
    got, base, cbase = table()
    if "--check" in sys.argv:
        want = page_table()
        if got != want:
            print("lib_costs: docs/library.md differs from what yanc builds now; measured:")
            print(got)
            return 1
        print(
            f"lib_costs: {len(FUNCS):d} functions, the page agrees (base {base[0]:d}, "
            f"{base[1]:d}; comp base {cbase[0]:d}, {cbase[1]:d})"
        )
        return 0
    print(got)
    print(
        f"\nbase program: {base[0]:d} instructions, {base[1]:d} data words; comp base: "
        f"{cbase[0]:d}, {cbase[1]:d}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
