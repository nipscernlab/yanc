#!/bin/bash
# Runs Scripts/hw/tb_adv7513text.v (SAPHO/myADV7513Text.sv) in the configurations
# given as NUBITS:LINK_SYNC:WAIT_BITS[:RESOLUCAO] (default: 8:1:0 32:0:11
# 8:1:11:600), e.g. tb_adv7513text.sh 8:1:11. WAIT_BITS 0 is the block's own
# for the mode, at 640x480 a 262 ms wait simulated twice (about 6 minutes under
# Icarus); 11 shortens it four times, which the regress uses;
# RESOLUCAO 480 when not given (#232). Under Verilator, or Icarus
# without it (Scripts/hw/tb_run.sh). Exit status 1 on any mismatch.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
# shellcheck source=Scripts/hw/tb_run.sh
. Scripts/hw/tb_run.sh
rc=0
[[ $# -gt 0 ]] || set -- 8:1:0 32:0:11 8:1:11:600
for CFG in "$@"; do
    IFS=: read -r N LS WB RES <<<"${CFG}"
    tb_run tb_adv7513text "NUBITS=${N} LINK_SYNC=${LS} WAIT_BITS=${WB} RESOLUCAO=${RES:-480}" \
        SAPHO/myADV7513Text.sv SAPHO/myVGAText.sv || rc=1
done
exit "${rc}"
