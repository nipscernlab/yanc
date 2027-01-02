<p align="center">
  <img src="https://raw.githubusercontent.com/nipscernlab/nipscernweb/main/assets/icons/yanc.svg"
       alt="YANC Icon"
       width="160">
</p>

<h1 align="center">YANC</h1>
<p align="center"><strong>Yet Another Compiler</strong> — toolchain for the SAPHO soft-processor ecosystem</p>

<p align="center">
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-blue.svg"></a>
  <a href="https://github.com/nipscernlab/yanc/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/nipscernlab/yanc"></a>
  <a href="https://github.com/nipscernlab/yanc/actions/workflows/release.yml"><img alt="Release build" src="https://github.com/nipscernlab/yanc/actions/workflows/release.yml/badge.svg"></a>
</p>

---

## What is YANC?

**YANC is the compiler suite for the SAPHO processor.** It takes a program in
**C±** ("C plus-minus": integers, floats in SAPHO's own format, native complex
numbers) or in **C++** and produces the Verilog of a processor sized for that
program, its memory images, a testbench, and the tables that let a waveform
viewer show the source line, the assembly instruction and every variable
the program reads, cycle by cycle. It is also the SAPHO compiler inside
**[AURORA](https://github.com/nipscernlab/aurora)**, the NIPS-CERN IDE for
the synthesis and simulation of Verilog circuits, where YANC builds the
SAPHO processors those circuits use.

SAPHO (Scalable-Architecture Processor for Hardware Optimization) is a
soft-core processor for FPGAs whose hardware fits the program it runs: only
the instructions and ALU operators the program uses are synthesized. Its
Verilog is the [`SAPHO/`](SAPHO/) folder of this repository.

With `--lean`, `yanc` also writes the program's dedicated circuit: one
Verilog file with no processor, a state machine that puts the same values on
the same ports in fewer clocks, and says how it compares with the
processor; with `--single`, the processor itself in one file that needs no
other; and with `--vhdl`, that one file in VHDL too (see [The command line](docs/command-line.md#the-dedicated-circuit---lean)).

## Quick start

**1. Install.** YANC runs with the same commands on Windows and on Linux.
On Windows they are typed in the terminal of [MSYS2](https://www.msys2.org/):
install MSYS2 and open its "MSYS2 UCRT64" terminal, which also provides the
simulators and GTKWave. On Linux, any terminal.

Download the latest
[release](https://github.com/nipscernlab/yanc/releases/latest):
`yanc-bin-<version>.zip` for Windows, `yanc-bin-linux-<version>.tar.gz` for
Linux, and unpack it anywhere. From the unpacked folder (in the UCRT64
terminal `C:\Users\me\yanc` is `/c/Users/me/yanc`), run once, with no
administrator rights:

```sh
cd /c/Users/me/yanc
./install.sh
```

It puts the tools on your PATH, checks for Icarus Verilog, which simulates
the processor, and GTKWave, which shows the waveform, and says how to get
the missing ones; on Windows it installs them with MSYS2's `pacman` if you
answer `y`, and Verilator, the faster simulator, as well. Open a new
terminal: `yanc -h` answers. Every command below is typed in that terminal.
The details are in [docs/install.md](docs/install.md).

**2. Compile.** The package's `example/my_program.cpp`:

```cpp
int main() {
    int acc = 0;
    for (int k = 1; k <= 10; ++k) {
        acc += k;
    }
    out(0, acc); // writes 55 to output port 0
    return 0;
}
```

In its folder:

<!-- quickstart-sh -->
```sh
yanc my_program.cpp
```

This writes the processor `my_program` beside its source, in the same
folder: its Verilog, its memories and a testbench. A C± program is the same
command on a `.cmm` file.

**3. Simulate.** In the same folder, with `SAPHO` the `SAPHO/` folder of
the package (on Windows written the MSYS2 way, `/c/path/to/yanc/SAPHO`
for `C:\path\to\yanc\SAPHO`):

<!-- quickstart-sh -->
```sh
export SAPHO=/path/to/yanc/SAPHO
iverilog -g2012 -s my_program_tb -o sim.vvp -y "$SAPHO" -Y .sv my_program_tb.sv my_program.sv
vvp sim.vvp -fst
cat output_0.txt
```

`output_0.txt` holds `55`.

**4. See the waveform.** Still in the same folder:

<!-- quickstart-sh -->
```sh
gen_gtkw my_program_tb.fst my_program_tb.gtkw .
gtkwave my_program_tb.fst -a my_program_tb.gtkw
```

GTKWave shows, clock by clock, the source line being run, the assembly
instruction and every variable by name. A variable the program writes and
never reads is not in the processor; `#WAVE` keeps it, to see it in the
waveform.

`yanc -h` lists the options: `-o` another output folder, `-S` stop at the
assembly, `--lang=pt` the messages in Portuguese, and the rest. Everything
else, from the two languages to simulating with Verilator, is in the
manual: [docs/index.md](docs/index.md).

## Develop

The build needs `gcc`, `make`, `bison`, `flex` and zlib (on Windows from
[MSYS2](https://www.msys2.org/), in the same UCRT64 terminal; on Linux from
the distribution). `Scripts/setup.sh` checks and installs what is missing;
the details, including the workaround for MSYS2's gcc 16 with Verilator,
are in [docs/install.md](docs/install.md).

```sh
make                              # build every tool into bin/
make CC=x86_64-w64-mingw32-gcc    # Windows: standalone .exe, no MSYS2 DLLs
bash Scripts/regress.sh           # the whole regression (~30 min); --no-sim for a quick pass
```

Every change goes through `Scripts/regress.sh`: it compiles each test,
compares the assembly with its golden, simulates, and checks the results
against references computed apart from YANC. Work goes in batches: the
quick form (`--no-sim`) runs once at the end of a batch, the whole one
before the batch's last merge ([AGENTS.md](AGENTS.md), "Work in batches"). `Scripts/aurora.bat` builds and
deploys the tools into a sibling `Aurora/` checkout, the same files a release
ships. See [CONTRIBUTING.md](CONTRIBUTING.md) for the conventions.

```
yanc/
├── Compilers/      the compilers: CMMComp (C±), CPPComp (C++), ASMComp,
│                   common/ (the ISA table, asm passes), yanc_version.h;
│                   Tests/ and NegTests/ under each front end, and
│                   CMMComp's UnitTest/ and DiracCases/
├── SAPHO/          the SAPHO processor, in SystemVerilog
├── Scripts/        setup, regress.sh, aurora.bat, the pipeline runners,
│                   hw/ (elaboration, area, Fmax)
├── docs/           the manual (index.md), and design/ with the design notes
├── release/        the README and example/ every release package carries
└── Makefile        the one place the tools are built from
```

## Documentation

The manual is in [docs/](docs/index.md): installing, the C± and C++
languages, the command line, simulating, several processors, the instruction
set. [docs/design/](docs/design/) holds the design notes behind each
feature (why, what was measured, what is open), and
[CHANGELOG.md](CHANGELOG.md) what changed in each release.

## About

YANC is developed by [NIPS-CERN](https://www.nipscern.com), the research
group of the Department of Electrical Engineering of the
[Universidade Federal de Juiz de Fora](https://www.ufjf.br) (UFJF), Brazil,
member of the ATLAS Collaboration at CERN. Project page:
[nipscern.com/projects/yanc](https://www.nipscern.com/projects/yanc).

SAPHO is described in: SAPHO, Scalable-Architecture Processor for Hardware
Optimization: An FPGA Customizable Implementation Approach. *IEEE*, 2026.
<https://ieeexplore.ieee.org/document/11345120/>. Further publications:
[nipscern.com/publications](https://www.nipscern.com/publications).

## License

MIT, see [LICENSE](LICENSE).
