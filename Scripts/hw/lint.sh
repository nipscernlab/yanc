#!/bin/bash
# Lints SAPHO with Verilator (-Wall) on sapho_all, the program that builds
# every block it can (as written and with #PIPELN 7, every option), with the waivers of
# Scripts/hw/lint.vlt, each of which
# says why the warning is meant (GitHub issue #35). Exit status 1 on any
# warning left, 2 when Verilator or the tools are missing.
#
# Usage: bash Scripts/hw/lint.sh          (bin/yanc built, verilator on PATH)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT" || exit 2
VL=$(command -v verilator_bin || command -v verilator_bin.exe || command -v verilator)
[ -n "$VL" ] || { echo "lint: verilator not found"; exit 2; }
# verilator_bin finds its own include files through VERILATOR_ROOT, which a
# Windows build does not always know (MSYS2 UCRT64: <prefix>/share/verilator)
if [ -z "$VERILATOR_ROOT" ]; then
    vr="$(dirname "$VL")/../share/verilator"
    [ -d "$vr" ] && export VERILATOR_ROOT=$(cd "$vr" && { pwd -W 2>/dev/null || pwd; })
fi
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# twice: as written (#PIPELN 0) and with #PIPELN 7, whose generate branches (the
# short jump test, the two-cycle multiplier and normaliser, #237, #240)
# #PIPELN 0 does not build
mkdir -p "$TMP/p2"
cp Compilers/CMMComp/Tests/sapho_all/* "$TMP/p2/" 2>/dev/null
{ echo "#PIPELN 7"; cat Compilers/CMMComp/Tests/sapho_all/sapho_all.cmm; } > "$TMP/p2/sapho_all.cmm"
# and a third time with a burst out (#242), which sapho_all cannot run (its
# blocks_except.txt): the same program with out(0, ia) after its own output,
# linted only, never simulated
mkdir -p "$TMP/p3"
cp Compilers/CMMComp/Tests/sapho_all/* "$TMP/p3/" 2>/dev/null
sed 's/^\( *\)out(0, t \& 15);/&\n\1out(0, ia);/' Compilers/CMMComp/Tests/sapho_all/sapho_all.cmm > "$TMP/p3/sapho_all.cmm"
grep -q "out(0, ia);" "$TMP/p3/sapho_all.cmm" || { echo "lint: the burst line did not go into sapho_all"; exit 2; }
H=SAPHO
rc=0
for src in Compilers/CMMComp/Tests/sapho_all/sapho_all.cmm "$TMP/p2/sapho_all.cmm" "$TMP/p3/sapho_all.cmm"; do
    out="$TMP/out_$(basename "$(dirname "$src")")"
    top=$(basename "$src" .cmm)
    if ! bin/yanc -o "$out" "$src" >"$TMP/yanc.log" 2>&1; then
        echo "lint: $top does not build ($src)"; cat "$TMP/yanc.log"; exit 2
    fi
    if ! "$VL" --lint-only -Wall --top-module "$top" Scripts/hw/lint.vlt \
            "$out/$top.v" $H/processor.v $H/core.v $H/ula.v \
            $H/addr_dec.v $H/instr_dec.v >"$TMP/lint.log" 2>&1; then
        grep -E "^%(Warning|Error)" "$TMP/lint.log"
        rc=1
    fi
done
[ $rc -eq 0 ] && echo "lint: SAPHO is clean (sapho_all at #PIPELN 0 and 7 and with a burst, Verilator -Wall, Scripts/hw/lint.vlt)"
exit $rc
