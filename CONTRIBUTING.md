# Contributing to YANC

Thanks for taking the time to look at YANC. This document covers the few
conventions that aren't obvious from the source.

## Reporting issues

Open a GitHub issue with:

- a short description of what you expected vs. what happened;
- the smallest input that reproduces it (a `.cmm` snippet is usually enough);
- the exact command line and the messages each compiler printed.

Crash reports without a reproducer are hard to act on — please include one
even if it's just a stripped-down example.

## Setting up

See [docs/develop/building.md](docs/develop/building.md) — you'll
need MSYS2 (UCRT64) with `mingw-w64-ucrt-x86_64-gcc`, `make`, `bison` and `flex`. On a
clean checkout, `make` builds the eight tools into `bin/`.

## Submitting changes

1. **Branch off `main`.**
2. **Keep commits focused.** One logical change per commit is easier to
   review and easier to revert if something goes wrong.
3. **Make sure CI passes.** Every push to `main` (and every PR) builds the
   eight tools with `-O2 -Wall -Werror` on Windows and on Linux, runs
   cmmcomp → asmcomp on every test in `Compilers/CMMComp/Tests/`, runs the
   README quick start and builds the manual with every warning an error.
   It also fails on a C, C++, Verilog, shell or Python file that its
   formatter would change, and on a warning of ruff in the Python, of
   ShellCheck in the shell scripts or of verible-verilog-lint in the Verilog.
   If your change breaks any of these, the PR will be blocked. CI does not
   compare goldens or simulate: run `Scripts/regress.sh --no-sim` before
   you push, and the whole `Scripts/regress.sh` once for a batch of pull
   requests before its last merge ([AGENTS.md](AGENTS.md), "The one
   command").
4. **Test a helper of cmmcomp directly** when a change touches one that a
   `.cmm` reaches only with effort (a name's prefix, a literal's text, a
   width): `Compilers/CMMComp/UnitTest/cmm_unit_test.c` calls it with the
   state set in `cfg`, `pctx` and `ectx` (`Headers/context.h`), and catches
   a `fatal()` through `fatal_hook`. The regression builds it with cmmcomp
   and runs it.
5. **Open the PR against `main`** with a description that explains *why*
   the change is needed, not just what it does.

## Code conventions

### Layout

C and C++ are laid out by clang-format 23.1.8 with the laboratory's
configuration, `.clang-format`; `.clang-format-ignore` lists what is left as
it is. Before you push:

```sh
python -m pip install clang-format==23.1.8
git ls-files '*.c' '*.h' '*.cpp' | xargs clang-format -i
```

Verilog is laid out by verible-verilog-format v0.0-4318-g18044dc8, from the
[Verible releases](https://github.com/chipsalliance/verible/releases), with
the laboratory's settings:

```sh
git ls-files '*.v' '*.sv' | xargs verible-verilog-format --flagfile=verible-format.flags --inplace
git ls-files '*.v' '*.sv' | xargs verible-verilog-lint --rules_config=.rules.verible_lint
```

The tables of one row per operation in `SAPHO/` stand between
`// verilog_format: off` and `// verilog_format: on`: the formatter would
spread each row over nine lines.

Python is laid out and checked by ruff 0.17, with `ruff.toml`, and the shell
scripts are laid out by shfmt 3.15.0, which reads `.editorconfig`, and checked
by ShellCheck 0.12.0, with `.shellcheckrc`:

```sh
ruff format
ruff check
git ls-files '*.sh' | xargs shfmt -w
git ls-files '*.sh' | xargs shellcheck
```

### Comments

Source comments are in **English**. Mixing languages makes the codebase
harder to read for newcomers and makes diffs noisier. If you're translating
or adding comments, English only.

### User-facing strings

YANC prints its diagnostics in English by default, in Portuguese with
`--lang=pt` or `YANC_LANG=pt`. In cmmcomp, cppcomp and asmcomp, user-facing
strings live in `<Component>/Headers/messages.h` and use the `M(pt, en)`
macro plus a named `MSG_*` identifier; what the code the three share prints
(the passes of `asm_share.c`, `xstr.c`) is in
`Compilers/common/shared_messages.h` (the `yanc` driver uses `M()` inline,
`gen_gtkw` keeps its few at the top of `Scripts/gen_gtkw.c`; cppcomp's
internal errors, `msg_internal`, stay in English: they report a defect of
cppcomp to whoever maintains it):

```c
#define MSG_ERR_NO_MAIN \
    M("Erro: cadê a função main()?\n", \
      "Error: yo, where's the main() function?\n")
```

Call sites then reference `MSG_ERR_NO_MAIN`, not inline `M()` literals. In
cmmcomp an error goes through `fatal()`, which also removes what the run
wrote, and a warning or a note through `warn()` (`Headers/diag.h`); the
other tools still print with `fprintf`:

```c
fatal(MSG_ERR_NO_MAIN);                       // cmmcomp
fprintf(stderr, MSG_ERR_NO_MAIN);             // asmcomp, cppcomp
```

When you add a new diagnostic:

- pick a descriptive `MSG_*` name;
- write both PT and EN versions (keep the playful tone of the existing
  messages — `cadê`, `viajou`, `Sweet:`, `Heads up`, etc.);
- if the same message recurs at multiple call sites, share the same
  identifier instead of duplicating.

### Memory and tables

The symbol table of cmmcomp (`v_table`, one `symbol` row per name, in
`symbols.c`) is grow-on-demand: it starts small and `realloc`s on
overflow, with `memset` to keep the BSS-zero semantics that callers rely
on. A new attribute of a name is a new field of `symbol`, and it grows
with the table through `var_grow`. Since a call such as `lex_id` may grow
the table, read a row it returns through `sym(lex_id("x"))->name`, never
`v_table[lex_id("x")].name`: C does not say whether `v_table` is read
before or after the call.

Every allocation goes through `Compilers/common/xstr.h` (`xmalloc`,
`xstrdup`, `xasprintf`...), which ends the tool with a message instead of
returning NULL; a name, a line or a path lives in a block of its own
size, never in a `char[N]`.

What cmmcomp builds for the whole run is never freed, on purpose: the
symbol table and its names, the syntax tree (`ast.c`) and the Dirac
loops' trees (`dirac.c`). cmmcomp compiles one program and exits, and
the system takes it all back then; a leak checker (`ASAN_OPTIONS=
detect_leaks=1`) lists them, about 92 KB over the 133 tests. What a
function allocates for its own use (a formatted instruction, a path, a
temporary name) it frees before it returns.

## Commit message style

The recent history follows the [Conventional Commits] form
(`feat: …`, `fix: …`, `docs: …`, `chore: …`, `ci: …`, `perf: …`,
`refactor: …`). Keep doing that.

Title: short imperative summary, lowercase after the prefix, no trailing
period. Body (optional but recommended for non-trivial changes):
explain the *why*. Wrap body lines at ~72 columns.

[Conventional Commits]: https://www.conventionalcommits.org/
