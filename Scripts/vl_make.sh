# shellcheck shell=bash
# Sourced by the scripts that build many models with Verilator.
#
#   vl_make <folder> <prefix> <target> <runtime>
#
# Compiles what `verilator --cc --exe` wrote in <folder>, with the makefile it
# wrote (<prefix>.mk). Two things make it several times as fast as --build:
#
# - Verilator's own run-time files are the same for every model built with the
#   same options. The first model leaves them in the folder <runtime>, which
#   the caller keeps and deletes, and make is told (-o) not to build them again.
# - One file to compile, at -O1: for a short simulation the compiler takes
#   longer than the run, and -O2 costs more than it gives back.
vl_make() {
    local d="$1" prefix="$2" target="$3" runtime="$4" old=() o
    if [[ -d "${runtime}" ]]; then
        cp "${runtime}"/*.o "${d}" || return 1
        for o in "${runtime}"/*.o; do old+=(-o "$(basename "${o}")"); done
    fi
    make -C "${d}" -f "${prefix}.mk" VM_PARALLEL_BUILDS=0 OPT_FAST=-O1 OPT_SLOW=-O1 "${old[@]}" "${target}" || return 1
    [[ -d "${runtime}" ]] || { mkdir "${runtime}" && cp "${d}"/verilated*.o "${runtime}"; }
}
