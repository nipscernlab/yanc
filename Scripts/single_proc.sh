#!/usr/bin/env bash
# ****************************************************************************
# single_proc - end-to-end example of the YANC single-processor pipeline.
#
# It takes one C+- (.cmm) program and runs the full compile pipeline that
# turns it into the synthesizable Verilog (.sv) of a SAPHO processor -- the
# core you would synthesize onto an FPGA to actually run this code in
# hardware. It then runs the simulate-and-view routines: the simulator
# compiles the asm-generated testbench (<proc>_tb.sv) together with that
# synthesizable <proc>.sv, and the result is opened in GTKWave, where you can
# watch the processor execute its program instruction by instruction.
#
# The bundled example (proc_fft) computes an order-8 FFT, using the C+-
# language's bit-reversed ("inverted") addressing for the FFT data.
#
#   ./single_proc.sh                 # simulate with Icarus (default)
#   ./single_proc.sh --sim verilator # simulate with Verilator (+define+YANC_TRACE)
#
# Reads the HDL, macros and binaries straight from the repo; the only files it
# creates live under Teste/ (gitignored). Run Scripts/setup.sh once first.
# ****************************************************************************
set -uo pipefail

SELF_DIR="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" && pwd)"
# shellcheck source=Scripts/env.sh
. "${SELF_DIR}/env.sh"
cd "${ROOT_DIR}" || exit

# --- Pick the simulator (--sim iverilog|verilator, default iverilog) ---------
SIM=iverilog
while [[ $# -gt 0 ]]; do
    case "$1" in
        --sim)
            SIM="${2:-}"; shift 2
            ;;
        --sim=*)
            SIM="${1#--sim=}"; shift
            ;;
        -h | --help)
            echo "usage: ${0##*/} [--sim iverilog|verilator]"; exit 0
            ;;
        *)
            echo "[single_proc] unknown argument: $1 (try --sim iverilog|verilator)"; exit 1
            ;;
    esac
done
case "${SIM}" in
    iverilog | icarus) SIM=iverilog ;;
    verilator | vl) SIM=verilator ;;
    *)
        echo "[single_proc] --sim must be 'iverilog' or 'verilator' (got '${SIM}')"; exit 1
        ;;
esac

# --- Tools: the binaries and the chosen simulator; GTKWave only to view -----
[[ -x "${YANC_BIN}/cmmcomp" ]] || {
    echo "[single_proc] binaries missing in ${YANC_BIN} - run Scripts/setup.sh first."; exit 1
}
# without GTKWave the run still simulates and writes the .fst and .gtkw (#117)
[[ -n "${GTKWAVE}" ]] || echo "[single_proc] gtkwave not found - simulating anyway; the waveform files are written but not opened (Scripts/setup.sh, docs/install.md)."
if [[ "${SIM}" == iverilog ]]; then
    [[ -n "${IVERILOG}" ]] || {
        echo "[single_proc] iverilog not found - run Scripts/setup.sh (or install iverilog)."; exit 1
    }
else
    [[ -n "${VERILATOR}" ]] || {
        echo "[single_proc] verilator not found - run Scripts/setup.sh (or install verilator)."; exit 1
    }
fi

# --- What to simulate (a project under Compilers/CMMComp/Tests) -------------
PROC=proc_fft     # processor type / project folder to simulate
FNAM=proc_fft.cmm # cmm filename where the processor is defined
FRE_CLK=100       # processor operating frequency in MHz
NUM_CLK=1000000   # number of clocks to simulate

# --- Repo sources, read in place (never written to) -------------------------
HDL_DIR="${ROOT_DIR}/SAPHO"
BIN_DIR="${YANC_BIN}"
SRC_PROC="${ROOT_DIR}/Compilers/CMMComp/Tests/${PROC}"

# --- Work area: the only files this script creates (Teste/ is gitignored) ---
# A copy of the project (the .cmm and its own files), compiled into its
# output folder Teste/<proc>/<proc>/, as `cmmcomp <proc>.cmm` does in a
# user's folder.
WORK="${ROOT_DIR}/Teste"
rm -rf "${WORK}"
SRC_DIR="${WORK}/${PROC}"    # the project: the .cmm, array inits, input_N.txt
TMP_PRO="${SRC_DIR}/${PROC}" # the output folder: asm, Verilog, tables, sim cwd
VL_DIR="${TMP_PRO}/vl"       # Verilator obj_dir

mkdir -p "${WORK}"
cp -R "${SRC_PROC}" "${SRC_DIR}"

# --- Compile: C+- -> asm -> Verilog -----------------------------------------
echo "#### Running the CMM compiler"
"${BIN_DIR}/cmmcomp" -o "${TMP_PRO}" "${SRC_DIR}/${FNAM}"

ASM_FILE="${TMP_PRO}/${PROC}.asm"

echo "#### Running the Assembler"
"${BIN_DIR}/asmcomp" -f "${FRE_CLK}" -c "${NUM_CLK}" "${ASM_FILE}"

# --- Build + run the simulation ---------------------------------------------
# WAVE: the waveform (FST, #217), which gen_gtkw reads for the signal list and
# GTKWave opens; GTKW_OUT: the layout gen_gtkw writes.
UPROC="${TMP_PRO}/${PROC}"
if [[ "${SIM}" == iverilog ]]; then
    echo "#### Running Icarus"
    # The testbench asmcomp generated (<proc>_tb.sv, in the output folder).
    TB_MOD="${PROC}_tb"
    (cd "${HDL_DIR}" && "${IVERILOG}" -g2012 -s "${TB_MOD}" -o "${TMP_PRO}/${PROC}.vvp" \
        "${TMP_PRO}/${PROC}_tb.sv" "${UPROC}.sv" addr_dec.sv instr_dec.sv processor.sv core.sv ula.sv)

    echo "#### Running VVP"
    cd "${TMP_PRO}" || exit
    "${VVP}" "${PROC}.vvp" -fst
    WAVE="${TMP_PRO}/${TB_MOD}.fst"
    GTKW_OUT="${TMP_PRO}/${TB_MOD}.gtkw"
else
    # Reuse the generated <proc>_tb.sv as the Verilator top. --timing handles the
    # testbench's #-delays / clock; +define+YANC_TRACE pulls in the visibility
    # harness; --trace-fst dumps every signal to <proc>_tb.fst (it needs lz4,
    # which Scripts/setup.sh installs with Verilator).
    echo "#### Running Verilator (+define+YANC_TRACE, --binary --timing --trace-fst)"
    "${VERILATOR}" --binary --timing --trace-fst +define+YANC_TRACE \
        ${YANC_VL_CFLAGS:+-CFLAGS "${YANC_VL_CFLAGS}"} \
        --top-module "${PROC}_tb" \
        -Wno-lint -Wno-UNOPTFLAT -Wno-MULTIDRIVEN -Wno-BLKANDNBLK -Wno-WIDTH \
        -Wno-CASEINCOMPLETE -Wno-IMPLICIT -Wno-COMBDLY -Wno-STMTDLY -Wno-INFINITELOOP \
        --Mdir "${VL_DIR}" \
        "${TMP_PRO}/${PROC}_tb.sv" "${UPROC}.sv" \
        "${HDL_DIR}/processor.sv" "${HDL_DIR}/core.sv" "${HDL_DIR}/ula.sv" \
        "${HDL_DIR}/addr_dec.sv" "${HDL_DIR}/instr_dec.sv"

    # cd into TMP_PRO: <proc>.sv $readmemb("pc_<proc>_mem.txt") and the tb's
    # $dumpfile are relative to the CWD. The tb self-terminates at $finish.
    echo "#### Running the Verilator simulation"
    cd "${TMP_PRO}" || exit
    "${VL_DIR}/V${PROC}_tb"
    WAVE="${TMP_PRO}/${PROC}_tb.fst"
    GTKW_OUT="${TMP_PRO}/${PROC}_tb.gtkw"
fi

# --- View in GTKWave (layout built by gen_gtkw) -----------------------------
echo "#### Generating the .gtkw layout (gen_gtkw)${GTKWAVE:+ and launching GTKWave}"
"${BIN_DIR}/gen_gtkw" "${WAVE}" "${GTKW_OUT}" "${SRC_DIR}" "${BIN_DIR}/comp2gtkw"
if [[ -n "${GTKWAVE}" ]]; then
    # shellcheck disable=SC2046 # the words are the options
    "${GTKWAVE}" $(gtkwave_opts) "${WAVE}" -a "${GTKW_OUT}"
else
    echo "[single_proc] no gtkwave: the waveform is ${WAVE}, its layout ${GTKW_OUT}"
fi

cd "${ROOT_DIR}" || exit
