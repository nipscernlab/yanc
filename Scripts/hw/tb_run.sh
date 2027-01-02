# shellcheck shell=bash
# Sourced by the tb_*.sh of the long testbenches: builds and runs one
# configuration of a testbench of this folder.
#
#   tb_run [-i] <bench> "<NAME=value ...>" <source ...>
#
# Under Verilator when it is there ($VERILATOR, or verilator on PATH), which
# runs these benches from 3 to 100 times as fast as Icarus; under Icarus
# otherwise, with -i, or with TB_SIM=icarus. Verilator has no x: a register
# nobody wrote holds a random value there. So the scripts keep one configuration
# with -i, where an x reaches the comparison; tb_adv7513text.sh has none, since
# its shortest one takes four minutes under Icarus.
#
# The caller is at the root of the repository and has its own folder in $TMP.
# Prints what the bench prints. Status 1 when it does not build, when a line
# says FAIL or when no line says ": ok".

# shellcheck source=Scripts/env.sh
. Scripts/env.sh
# shellcheck source=Scripts/vl_make.sh
. Scripts/vl_make.sh

# g++ needs its temporary folder in Windows form under MSYS2
command -v cygpath >/dev/null 2>&1 && TMP="$(cygpath -m "${TMP}")"
export TMP TEMP="${TMP}" TMPDIR="${TMP}"

tb_build_verilator() { # tb_build_verilator <folder> <bench> <params> <source ...>
    local d="$1" bench="$2" p g=(); shift 2
    for p in $1; do g+=("-G${p}"); done
    shift
    "${VERILATOR}" --cc --exe --main --timing --top-module "${bench}" --Mdir "${d}" -o sim \
        -Wno-fatal -Wno-lint -Wno-style --x-assign unique --x-initial unique \
        ${YANC_VL_CFLAGS:+-CFLAGS "${YANC_VL_CFLAGS}"} \
        "${g[@]}" "Scripts/hw/${bench}.v" "$@" || return 1
    vl_make "${d}" "V${bench}" sim "${TMP}/runtime"
}

tb_run() {
    local sim=verilator bench params d out rc=0 p g=()
    [[ "$1" == -i ]] && {
        sim=icarus; shift
    }
    bench="$1"
    params="$2"; shift 2
    [[ -n "${VERILATOR}" ]] && [[ "${TB_SIM:-}" != icarus ]] || sim=icarus
    d=$(mktemp -d "${TMP}/run.XXXXXX")
    if [[ ${sim} == verilator ]]; then
        tb_build_verilator "${d}" "${bench}" "${params}" "$@" >"${d}/build.log" 2>&1 || rc=1
    else
        for p in ${params}; do g+=("-P${bench}.${p}"); done
        "${IVERILOG}" -g2012 -s "${bench}" "${g[@]}" -o "${d}/tb.vvp" "Scripts/hw/${bench}.v" "$@" >"${d}/build.log" 2>&1 || rc=1
    fi
    if [[ ${rc} -ne 0 ]]; then
        echo "${params}: FAIL, it does not build (${sim})"
        grep -iE 'error|undefined' "${d}/build.log" | head -10
        return 1
    fi
    if [[ ${sim} == verilator ]]; then
        out=$("${d}/sim" +verilator+rand+reset+2 +verilator+seed+1 2>&1) || rc=1
    else
        out=$("${VVP}" -n "${d}/tb.vvp" 2>&1) || rc=1
    fi
    printf '%s\n' "${out}" | tr -d '\r' | grep -vE "\\\$finish|^- S i m|^- Verilator:"
    case ${out} in *FAIL*) rc=1 ;; *": ok"*) ;; *) rc=1 ;; esac
    [[ ${rc} -eq 0 ]] || echo "${params}: FAIL (${sim})"
    rm -rf "${d}"
    return "${rc}"
}
