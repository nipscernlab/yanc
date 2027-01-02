#!/usr/bin/env python3
"""The outputs of Scripts/lean/fir8/fir8.cmm, computed apart from YANC.

    python3 ref.py <h.txt> <input_0.txt> <lines>

An 8-tap FIR on 16-bit words: each turn shifts the delay line, takes a
sample (the last one of the file again when the file has ended, as the
testbench gives it), and puts out (sum of h[k] * x[k], wrapped to 16 bits)
shifted right by 7 with the sign. Prints <lines> outputs, one a line.
"""

import sys


def wrap(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


h = [int(t) for t in open(sys.argv[1]).read().split()]
xs = [int(t) for t in open(sys.argv[2]).read().split()]
x = [0] * 8
for n in range(int(sys.argv[3])):
    x = [wrap(xs[min(n, len(xs) - 1)])] + x[:7]
    s = 0
    for k in range(8):
        s = wrap(s + wrap(h[k] * x[k]))
    print(s >> 7)
