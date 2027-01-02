#!/bin/bash
# Runs Scripts/hw/tb_ula.v (the whole ALU, every opcode on) in three formats
# and at every #FROUND level, against references derived in the testbench,
# and once more at every level without the adds and without DIV and MOD: I2F
# then takes the normaliser's direct path at levels 1 and 2 (#155), and F_DIV
# has its own array instead of sharing the integer's (#151). Under
# Verilator, or Icarus without it (Scripts/hw/tb_run.sh). Exit status 1 on any mismatch.
#
# Usage: bash Scripts/hw/tb_ula.sh [N]        (N = vectors per operation, default 2000)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
N=${1:-2000}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
# shellcheck source=Scripts/hw/tb_run.sh
. Scripts/hw/tb_run.sh
rc=0

# the formats asmcomp accepts (NBMANT < 2^(NBEXPO-1)) that the fixtures use
for FMT in "16 10 5" "23 16 6" "32 23 8"; do
    for LA in "0 1" "1 1" "2 1" "0 0" "1 0" "2 0"; do
        # shellcheck disable=SC2086 # the words are the arguments
        set -- ${FMT} ${LA}
        ICARUS=""
        [[ "$*" == "16 10 5 2 1" ]] && ICARUS=-i
        tb_run ${ICARUS:+"${ICARUS}"} tb_ula "NUBITS=$1 MAN=$2 EXP=$3 FROUND=$4 ADDS=$5 DIVS=$5 N=${N}" SAPHO/ula.sv || rc=1
    done
done
exit "${rc}"
