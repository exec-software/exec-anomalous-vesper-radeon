#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Only the mock owner is linked here. No production bus adapter exists.
set -euo pipefail
export LC_ALL=C
usage() { echo "usage: $0 smoke | build OUTPUT.o" >&2; exit 2; }
case "${1:-}" in
    build) [[ $# == 2 && -n $2 && ! -d $2 ]] || usage ;;
    smoke) [[ $# == 1 ]] || usage ;;
    *) usage ;;
esac
root=$(cd "$(dirname "$0")/.." && pwd)
sdk=${NIL_SDK:-"$root/.execute/djinn-runtime/nil-sdk/bin"}
src=$root/code/vesper/radeon
work=$(mktemp -d "${TMPDIR:-/tmp}/vesper-resize.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
source "$root/scripts/radeon-scalar.sh"
profile=$(radeon_scalar_profile "$sdk")
mode=$1
compile() {
    "$sdk/nilcompiler" --quiet --no-bundle --no-stdlib -o "$work/$1.nil" \
        "$src/resize_$1.ny" "$src/resize.ny" "$src/rebar.ny" "$src.ny"
    radeon_scalar_build "$sdk" "$work/$1" "$profile" "$mode"
}
compile entry
objcopy --redefine-sym __ny_entry=exec_anomalous_vesper_radeon_resize_entry \
    "$work/entry.o" "$work/resize.o"
radeon_scalar_check "$work/resize.o"
nm -g --format=posix "$work/resize.o" | awk '{print $1, $2}' | sort >"$work/symbols"
diff -u - "$work/symbols" <<'SYMBOLS'
exec_anomalous_vesper_radeon_resize_entry T
exec_anomalous_vesper_radeon_resize_step U
exec_anomalous_vesper_radeon_resize_word U
nyrt_abi_version U
nyrt_context_begin U
nyrt_context_end U
nyrt_fail U
nyrt_profile_site U
SYMBOLS

if [[ $1 == build ]]; then
    mkdir -p -- "$(dirname -- "$2")"
    cp -- "$work/resize.o" "$2"
    exit 0
fi
compile smoke
radeon_scalar_check "$work/smoke.o"
radeon_scalar_controls "$work"
"$sdk/nilinterpreter" --no-ai --strict-bounds --memory-mode=safe "$work/smoke.nil"
objcopy --redefine-sym __ny_entry=exec_anomalous_vesper_radeon_resize_entry \
    "$work/entry.host.o" "$work/resize.host.o"
ulimit -c 0
for variant in .host ""; do
    cc -std=c11 -Wall -Wextra -Werror -O2 -mgeneral-regs-only -mno-red-zone -no-pie "$root/code/host/resize_test.c" \
        "$work/resize$variant.o" "$work/smoke$variant.o" \
        "$sdk/nillib/native/libnilruntime_freestanding.a" -o "$work/smoke"
    if [[ -z $variant ]]; then radeon_scalar_check "$work/smoke"; fi
    "$work/smoke"
done
echo 'Radeon resize passed direct and scalar entry checks'
