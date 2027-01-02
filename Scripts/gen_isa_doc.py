#!/usr/bin/env python3
"""Write docs/reference/instructions.md from Compilers/common/isa.tsv.

    python3 Scripts/gen_isa_doc.py [repo root]           # write the page
    python3 Scripts/gen_isa_doc.py [repo root] --check   # fail if it is stale

The table is the source of truth for the mnemonics, opcodes, operand classes
and effects; this script only lays it out. The column "computes" comes from
COMPUTES below, which was read off SAPHO/ula.sv (2026-10-13): the ALU's input
in1 is the operand (the data word, or the stack top popped by an S_ form)
and in2 is the accumulator; the result goes to the accumulator. A mnemonic
missing from COMPUTES gets the table's description alone.
"""

import os
import sys

# what each base operation computes; x = the operand (data word, popped stack
# top for S_/SF_, the data word for _M), a = the accumulator before
BINARY = {
    "ADD": "a + x",
    "MLT": "x * a",
    "DIV": "starts x / a (integer quotient, toward zero); read it with QUO four words later",
    "MOD": "starts x % a (remainder, the sign of x); read it with REM four words later",
    "SGN": "a with the sign of x",
    "F_ADD": "x + a",
    "F_SU1": "a - x",
    "F_SU2": "x - a",
    "F_MLT": "x * a",
    "F_DIV": "starts x / a; read it with F_QUO three words later (four in a program with DIV or "
    "MOD)",
    "F_SGN": "a with the sign of x",
    "F_SCL": "a * 2^x (x an int, a a float)",
    "AND": "x & a (bitwise)",
    "ORR": "x | a (bitwise)",
    "XOR": "x ^ a (bitwise)",
    "LAN": "x && a (1 or 0)",
    "LOR": "x || a (1 or 0)",
    "LES": "x < a (1 or 0)",
    "GRE": "x > a (1 or 0)",
    "EQU": "x == a (1 or 0)",
    "F_LES": "x < a, floats (1 or 0)",
    "F_GRE": "x > a, floats (1 or 0)",
    "SHL": "x << a",
    "SHR": "x >> a (logical: zeros enter)",
    "SRS": "x >> a (arithmetic: the sign enters)",
}
UNARY = {  # {v} = a for the plain form, x for the _M forms
    "NEG": "-{v}",
    "ABS": "|{v}|",
    "PST": "{v}, or 0 when {v} is negative",
    "NRM": "{v} / NUGAIN (the #NUGAIN directive, a power of two)",
    "INV": "~{v} (bitwise not)",
    "LIN": "!{v} (1 or 0)",
    "F_NEG": "-{v}, float",
    "F_ABS": "|{v}|, float",
    "F_PST": "{v}, or 0 when {v} is negative, float",
    "XPO": "the base-2 exponent of the float {v}, as an int",
    "I2F": "{v} converted from int to float",
    "F2I": "{v} converted from float to int",
}
OTHER = {
    "NOP": "nothing",
    "LOD": "a = x",
    "P_LOD": "push a; a = x",
    "LDI": "a = mem[x + a] (x a base: an array, or a number)",
    "ILI": "a = mem[x + bit-reversed a] (FFT addressing)",
    "SET": "x = a",
    "SET_P": "x = a; a = pop",
    "STI": "mem[x + pop] = a (the index is popped)",
    "ISI": "mem[x + bit-reversed pop] = a (FFT addressing)",
    "PSH": "push a",
    "POP": "a = pop",
    "INN": "a = input port x (int)",
    "F_INN": "a = input port x (float)",
    "P_INN": "push a; a = input port x",
    "PF_INN": "push a; a = input port x (float)",
    "OUT": "output port x = a",
    "JMP": "go to x",
    "JIZ": "go to x when a is 0",
    "JNZ": "go to x when a is not 0",
    "CAL": "call x (the return address is pushed on the subroutine stack)",
    "RET": "return to the address the last CAL pushed",
    "TOM": "offer a on link x; wait here until the partner takes it",
    "CAD": "wait here until link x offers a word; a = that word",
    "F_ROT": "the power of two nearest to the square root of the float a",
    "QUO": "a = the quotient of the DIV four words before",
    "REM": "a = the remainder of the MOD four words before",
    "F_QUO": "a = the quotient of the F_DIV three words before (four in a program with DIV or MOD)",
    "LEA": "a = the address of x (a constant)",
    "INC": "x = x + 1; a = x (x is written the cycle after: the next instruction must not write "
    "the data memory nor read x)",
    "P_INC": "push a; x = x + 1; a = x (as INC)",
}

FAMILIES = [
    ("Memory and stack", lambda op: op <= 10),
    ("Input and output", lambda op: 11 <= op <= 15),
    ("Flow control and links", lambda op: 16 <= op <= 22),
    ("Integer arithmetic", lambda op: 23 <= op <= 32),
    ("Float arithmetic", lambda op: 33 <= op <= 46),
    ("Integer unary", lambda op: 47 <= op <= 64),
    ("Float unary", lambda op: 65 <= op <= 76),
    ("Conversions", lambda op: 77 <= op <= 82),
    ("Logic", lambda op: 83 <= op <= 92),
    ("Comparisons", lambda op: 93 <= op <= 102),
    ("Shifts", lambda op: 103 <= op <= 108),
    ("In place", lambda op: 109 <= op <= 110),
    ("Division results", lambda op: 111 <= op <= 113),
    ("Wide product", lambda op: 114 <= op <= 115),
    ("Burst", lambda op: 116 <= op <= 119),
]


def read_rows(path):
    rows = []
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        p = [x.strip() for x in line.split("\t")]
        rows.append(
            dict(
                mn=p[0],
                op=int(p[1]),
                cls=p[2],
                acc=p[3],
                stack=p[4],
                opnd=p[5],
                flow=p[6],
                io=p[7],
                desc=p[8] if len(p) > 8 else "",
            )
        )
    return rows


def computes(mn):
    if mn in OTHER:
        return OTHER[mn]
    base = mn
    for suf in ("_V",):
        if base.endswith(suf):
            return f"as {base[:-2]}, x at a constant offset from the name"
    pre = ""
    for p in ("PF_", "SF_", "P_", "S_"):
        if base.startswith(p):
            pre, base = p, ("F_" if p in ("PF_", "SF_") else "") + base[len(p) :]
            break
    m = base.endswith("_M")
    if m:
        base = base[:-2]
    push = "push a; " if pre in ("P_", "PF_") else ""
    if base in BINARY:
        b = BINARY[base]
        return b if b.startswith("starts") else push + "a = " + b
    if base in UNARY:
        return push + "a = " + UNARY[base].format(v="x" if m else "a")
    return ""


def render(rows):
    out = []
    w = out.append
    w("# Instruction set")
    w("")
    w(
        "<!-- GENERATED by Scripts/gen_isa_doc.py from Compilers/common/isa.tsv: do not edit by "
        "hand. -->"
    )
    w("")
    w("SAPHO is an accumulator machine: almost every instruction combines the")
    w("accumulator `a` with one operand `x` and leaves the result in `a`. The")
    w("operand is a data word named in the instruction (`ADD k`), or for the")
    w("`S_`/`SF_` forms the top of the data stack, which the instruction pops.")
    w("The order matters for the operations that are not commutative: `LES k`")
    w("gives `k < a`, `F_SU2 k` gives `k - a`, `DIV k` divides `k` by `a`.")
    w("")
    w("The names follow one convention: `F` marks a float operation; a `P_`/`PF_`")
    w("prefix pushes the accumulator first; an `S_`/`SF_` prefix takes the operand")
    w("off the stack; an `_M` suffix applies a unary operation to the data word")
    w("instead of the accumulator; a `_V` suffix adds a constant offset to the")
    w("address (an array element at a known index). Several mnemonics share an")
    w("opcode and differ only in how the assembler reads the operand.")
    w("")
    w("A processor contains only the hardware of the instructions its program")
    w("uses. An integer division takes five words, `DIV k; NOP; NOP; NOP; QUO`")
    w("(also `MOD`/`REM`), a float division four, `F_DIV k; NOP; NOP; F_QUO`:")
    w("the compilers write it that way, because the dividers take five and four")
    w("cycles. A program with both an integer and a float division has one")
    w("divider for the two, and its float division takes five words too, one")
    w("`NOP` more. The division only starts the divider and leaves `a` as it is;")
    w("`QUO`, `REM` or `F_QUO` writes the result. So a word between the two may")
    w("hold any instruction that does not jump, wait in place (`TOM`, `CAD`,")
    w("`BOT`, `BIN`, `TMB`, `CDB`) or divide, and")
    w("the compilers move the `SET` or `PSH` that comes before a division into")
    w("the first one: `SET y; F_DIV k; NOP; NOP; F_QUO` is written")
    w("`F_DIV k; SET y; NOP; F_QUO`. asmcomp refuses any other instruction")
    w(
        "there. A `JIZ`, `JNZ`, `LDI` or `ILI` right after an operation whose result goes "
        "through the"
    )
    w("float normaliser (`F_ADD`, `F_SU1`, `F_SU2`, `F_MLT`, `F_QUO`,")
    w("`I2F`, `I2F_M`, `F_INN` and their stack, `P_` and `_V` forms) gets")
    w("a `NOP` before it: the jump and the read index take the arithmetic unit")
    w("before the normaliser, and asmcomp inserts the `NOP` by itself, in a")
    w("hand-written `.asm` too. The compilers never write that pattern: they")
    w("test a float condition after `F2I`, and an index is an integer.")
    w("")
    w("Every result is defined, at the edges too (GitHub issue #34):")
    w("")
    w("- An integer division by zero gives a quotient of -1 for a dividend of 0")
    w("  or more and 1 for a negative one, and the dividend as its remainder:")
    w("  `7 / 0` is -1, `-7 / 0` is 1, `7 % 0` is 7. The divider finds that the")
    w("  divisor always fits, and its sign correction applies as for any other")
    w("  divisor. The one quotient that does not fit, `INT_MIN / -1`, is `INT_MIN`.")
    w("- A shift amount is read as an unsigned word: from `NUBITS` up (and so a")
    w("  negative amount) `SHL` and `SHR` give 0 and `SRS` a word of sign bits,")
    w("  as Verilog's `<<`, `>>` and `>>>` do.")
    w("- The address of `LDI`, `ILI`, `STI` and `ISI`, base plus index, is cut to")
    w("  the bits of the data memory's size: past them it wraps to the start.")
    w("  An address from the size up to the next power of two has no word, and")
    w("  reading it gives an undefined value.")
    w("- A jump or call target is cut to the bits of the instruction memory's")
    w("  size. asmcomp checks that a label exists, but takes a number as written")
    w("  (`JMP 5000`), whatever the size of the program.")
    w("")
    w("Columns: **operand**, what the operand field holds (`data` a data address,")
    w("`code` an instruction address, `in`/`out` a port, `link` a link number,")
    w("`offset` an address plus a constant, `lea` an address taken as a constant);")
    w("**a**, what the instruction does to the accumulator (`r` reads, `w` writes);")
    w("**stack**, `push` or `pop` of one data-stack word; **x**, what it does to the")
    w("data word named (`r`, `w`, `rw` reads it and writes it back, `base_r`/`base_w`")
    w("an unknown word of the array named, `addr` its address only).")
    w("")
    lost = [r["mn"] for r in rows if not any(test(r["op"]) for _, test in FAMILIES)]
    if lost:  # a row in no family would leave the page silently
        sys.exit(f"gen_isa_doc: no family in FAMILIES for {', '.join(lost)}")
    for title, test in FAMILIES:
        fam = [r for r in rows if test(r["op"])]
        if not fam:
            continue
        w(f"## {title}")
        w("")
        w("| mnemonic | opcode | operand | a | stack | x | computes |")
        w("|---|---|---|---|---|---|---|")
        for r in sorted(fam, key=lambda r: (r["op"], r["mn"])):
            c = computes(r["mn"]) or r["desc"]
            c = c.replace("|", "\\|")
            w(
                f"| `{r['mn']}` | {r['op']} | {r['cls']} | {r['acc']} | {r['stack']} | "
                f"{r['opnd']} | {c} |"
            )
        w("")
    return "\n".join(out)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    root = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    check = "--check" in sys.argv
    rows = read_rows(os.path.join(root, "Compilers", "common", "isa.tsv"))
    text = render(rows)
    dest = os.path.join(root, "docs", "reference", "instructions.md")
    if check:
        old = (
            open(dest, encoding="utf-8").read().replace("\r\n", "\n")
            if os.path.exists(dest)
            else ""
        )
        if old != text:
            sys.exit(
                "gen_isa_doc: docs/reference/instructions.md is stale; run Scripts/gen_isa_doc.py"
            )
        print(
            f"gen_isa_doc: docs/reference/instructions.md matches isa.tsv ({len(rows)} mnemonics)"
        )
        return
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    open(dest, "w", encoding="utf-8", newline="\n").write(text)
    print(f"gen_isa_doc: wrote {dest} ({len(rows)} mnemonics)")


if __name__ == "__main__":
    main()
