#!/usr/bin/env bash
# ****************************************************************************
# multi_proc - end-to-end example of the YANC multi-processor pipeline.
#
# It shows the pipeline of a top-level circuit that uses two SAPHO processors
# internally, taking each processor's C+- (.cmm) program through the compile
# pipeline to its synthesizable Verilog (.sv):
#
#   * ZeroCross - FIR filters that smooth the 60 Hz mains (power-grid)
#                 waveform and compute its zero crossings.
#   * ProcDTW   - a DTW transform (2-D array) synchronized to the zero
#                 crossings produced by ZeroCross, doing novelty detection to
#                 spot disturbances on the power grid.
#
# The circuit is several Verilog files -- the top level plus one generated
# <proc>.sv per processor -- and this project has been tested on an FPGA. The
# GTKWave view shows the top-level signals alongside the software execution of
# both processors in lockstep.
#
# Because the processors run together under a top level, the testbench here is
# the user-written TopLevel/top_level_tb.v. The asm-generated testbench can
# only drive one processor in isolation -- that is the single_proc flow.
#
#   ./multi_proc.sh                 # simulate with Icarus (default)
#   ./multi_proc.sh --sim verilator # simulate with Verilator (+define+YANC_TRACE)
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
            echo "[multi_proc] unknown argument: $1 (try --sim iverilog|verilator)"; exit 1
            ;;
    esac
done
case "${SIM}" in
    iverilog | icarus) SIM=iverilog ;;
    verilator | vl) SIM=verilator ;;
    *)
        echo "[multi_proc] --sim must be 'iverilog' or 'verilator' (got '${SIM}')"; exit 1
        ;;
esac

# --- Tools: the binaries and the chosen simulator; GTKWave only to view -----
[[ -x "${YANC_BIN}/cmmcomp" ]] || {
    echo "[multi_proc] binaries missing in ${YANC_BIN} - run Scripts/setup.sh first."; exit 1
}
# without GTKWave the run still simulates and writes the .fst and .gtkw (#117)
[[ -n "${GTKWAVE}" ]] || echo "[multi_proc] gtkwave not found - simulating anyway; the waveform files are written but not opened (Scripts/setup.sh, docs/install.md)."
if [[ "${SIM}" == iverilog ]]; then
    [[ -n "${IVERILOG}" ]] || {
        echo "[multi_proc] iverilog not found - run Scripts/setup.sh (or install iverilog)."; exit 1
    }
else
    [[ -n "${VERILATOR}" ]] || {
        echo "[multi_proc] verilator not found - run Scripts/setup.sh (or install verilator)."; exit 1
    }
fi

# --- What to simulate (a project under Compilers/CMMComp/Tests) -------------
PROJET=DTW                    # project folder (holds TopLevel/ with the tb)
PROC_LIST=(ProcDTW ZeroCross) # processor types in the project
TB=top_level_tb               # top testbench (without .v), in TopLevel/

# Verilator warning suppressions (the design is not lint-clean and mixes
# timescale'd top modules with non-timescale'd HDL; none affect the sim).
VL_WARN=(-Wno-lint -Wno-MULTIDRIVEN -Wno-BLKANDNBLK -Wno-WIDTH -Wno-CASEINCOMPLETE
    -Wno-IMPLICIT -Wno-COMBDLY -Wno-STMTDLY -Wno-INFINITELOOP -Wno-UNOPTFLAT
    -Wno-PINMISSING -Wno-SELRANGE -Wno-TIMESCALEMOD -Wno-INITIALDLY)

# --- Repo sources, read in place (never written to) -------------------------
HDL_DIR="${ROOT_DIR}/SAPHO"
BIN_DIR="${YANC_BIN}"
TESTS_DIR="${ROOT_DIR}/Compilers/CMMComp/Tests"

# --- Work area: the only files this script creates (Teste/ is gitignored) ---
WORK="${ROOT_DIR}/Teste"
rm -rf "${WORK}"
USER_DIR="${WORK}/Projetos" # writable copies of the projects we compile
TMP_DIR="${WORK}/Temp"
PROJ_DIR="${USER_DIR}/${PROJET}"
TOPL_DIR="${PROJ_DIR}/TopLevel"
VL_DIR="${TMP_DIR}/vl"

# Only the inputs are copied: the project's TopLevel/ (user testbench, top-level
# Verilog and stimulus) and each processor's project (its .cmm and own files).
# Each processor compiles into its output folder Temp/<proc>/, which is also
# what gen_gtkw reads (one folder per processor under Temp/).
mkdir -p "${TMP_DIR}" "${TOPL_DIR}"
cp -R "${TESTS_DIR}/${PROJET}/TopLevel/." "${TOPL_DIR}/"
for i in "${PROC_LIST[@]}"; do
    cp -R "${TESTS_DIR}/${i}" "${USER_DIR}/${i}"
done

# --- Compile each processor: C+- -> asm -> Verilog --------------------------
for i in "${PROC_LIST[@]}"; do
    "${BIN_DIR}/cmmcomp" -o "${TMP_DIR}/${i}" --wave-arrays "${USER_DIR}/${i}/${i}.cmm"
done
for i in "${PROC_LIST[@]}"; do
    "${BIN_DIR}/asmcomp" "${TMP_DIR}/${i}/${i}.asm"
done

# --- Build + run the simulation ---------------------------------------------
cd "${TMP_DIR}" || exit
HDL_V=("${HDL_DIR}"/*.sv)
TOP_V=()
for f in "${TOPL_DIR}"/*.{v,sv}; do [[ -e "${f}" ]] && TOP_V+=("${f}"); done
PRO_V=()
for i in "${PROC_LIST[@]}"; do PRO_V+=("${TMP_DIR}/${i}/${i}.sv"); done

if [[ "${SIM}" == iverilog ]]; then
    echo "#### Running Icarus"
    "${IVERILOG}" -g2012 -s "${TB}" -o "${TMP_DIR}/${PROJET}.vvp" "${HDL_V[@]}" "${PRO_V[@]}" "${TOP_V[@]}"

    # Stage the files the run reads with relative paths into the CWD (= TMP_DIR).
    echo "#### Running VVP"
    for f in "${TOPL_DIR}"/*.txt; do [[ -e "${f}" ]] && cp "${f}" .; done
    for i in "${PROC_LIST[@]}"; do
        cp "${TMP_DIR}/${i}/${i}_inst.mif" .
        cp "${TMP_DIR}/${i}/${i}_data.mif" .
        cp "${TMP_DIR}/${i}/pc_${i}_mem.txt" .
    done
    # +WAVE arms the tb's $dumpvars (off by default: the regression runs without)
    "${VVP}" "${PROJET}.vvp" -fst +WAVE
else
    echo "#### Running Verilator (+define+YANC_TRACE, --binary --timing --trace-fst)"
    "${VERILATOR}" --binary --timing --trace-fst +define+YANC_TRACE --top-module "${TB}" \
        ${YANC_VL_CFLAGS:+-CFLAGS "${YANC_VL_CFLAGS}"} \
        "${VL_WARN[@]}" --Mdir "${VL_DIR}" "${HDL_V[@]}" "${PRO_V[@]}" "${TOP_V[@]}"

    # Stage the files the run reads with relative paths into the CWD (= TMP_DIR).
    for f in "${TOPL_DIR}"/*.txt; do [[ -e "${f}" ]] && cp "${f}" .; done
    for i in "${PROC_LIST[@]}"; do
        cp "${TMP_DIR}/${i}/${i}_inst.mif" .
        cp "${TMP_DIR}/${i}/${i}_data.mif" .
        cp "${TMP_DIR}/${i}/pc_${i}_mem.txt" .
    done

    echo "#### Running the Verilator simulation"
    # +WAVE arms the tb's $dumpvars (off by default so the heavy sim doesn't crash).
    "${VL_DIR}/V${TB}" +WAVE
fi

# --- View in GTKWave (layout built by gen_gtkw) -----------------------------
echo "#### Generating the .gtkw layout (gen_gtkw)${GTKWAVE:+ and launching GTKWave}"
"${BIN_DIR}/gen_gtkw" "${TMP_DIR}/${TB}.fst" "${TMP_DIR}/${TB}.gtkw" "${TMP_DIR}" "${BIN_DIR}/comp2gtkw"
if [[ -n "${GTKWAVE}" ]]; then
    # shellcheck disable=SC2046 # the words are the options
    "${GTKWAVE}" $(gtkwave_opts) "${TMP_DIR}/${TB}.fst" -a "${TMP_DIR}/${TB}.gtkw"
else
    echo "[multi_proc] no gtkwave: the waveform is ${TMP_DIR}/${TB}.fst, its layout ${TMP_DIR}/${TB}.gtkw"
fi

cd "${ROOT_DIR}" || exit
