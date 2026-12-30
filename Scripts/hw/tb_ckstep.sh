#!/bin/bash
# Runs Scripts/hw/tb_ckstep.v on the processor of ckstep.cmm: with #CKSTEP the
# pins do, against logic that runs every clock, what they do without it (#270).
# Needs bin/yanc built and iverilog. Exit status 1 on any mismatch.
#
# Usage: bash Scripts/hw/tb_ckstep.sh [clocks a step ...]
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT" || exit 1
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
H=SAPHO

one() {      # one number of clocks a step
    local n=$1 out
    mkdir "$TMP/$n"
    sed "s/^#CKSTEP .*/#CKSTEP $n/" Scripts/hw/ckstep.cmm > "$TMP/$n/ckstep.cmm"
    if ! (cd "$TMP/$n" && "$ROOT/bin/yanc" ckstep.cmm >y.log 2>&1); then
        echo "FAIL: ckstep.cmm does not build at #CKSTEP $n"; tail -5 "$TMP/$n/y.log"; return
    fi
    if ! iverilog -g2012 -s tb -P tb.STEP=$n -o "$TMP/$n/tb.vvp" Scripts/hw/tb_ckstep.v "$TMP/$n/ckstep.v" \
            $H/processor.v $H/core.v $H/ula.v $H/addr_dec.v $H/instr_dec.v 2>"$TMP/$n/e.log"; then
        echo "FAIL: the bench does not elaborate at #CKSTEP $n"; head -10 "$TMP/$n/e.log"; return
    fi
    out=$(cd "$TMP/$n" && vvp -n tb.vvp | grep -v '\$finish')
    echo "$out" | head -12
}

for n in ${@:-1 3 4 5 8 16}; do one "$n" > "$TMP/out_$n" & done
wait
out=$(cat "$TMP"/out_*)
echo "$out"
case $out in *FAIL*|*Warning*) exit 1 ;; *": ok"*) exit 0 ;; *) exit 1 ;; esac
