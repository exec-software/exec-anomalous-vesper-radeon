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
compile() {
    "$sdk/nilcompiler" --quiet --no-bundle --no-stdlib -o "$work/$1.nil" \
        "$src/resize_$1.ny" "$src/resize.ny" "$src/rebar.ny" "$src.ny"
    "$sdk/nilassembler" --unmanaged --freestanding --no-red-zone --code-model large \
        -o "$work/$1.o" "$work/$1.nil"
}
compile entry
objcopy --redefine-sym __ny_entry=exec_anomalous_vesper_radeon_resize_entry \
    "$work/entry.o" "$work/resize.o"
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
"$sdk/nilinterpreter" --no-ai --strict-bounds --memory-mode=safe "$work/smoke.nil"
cc -std=c11 -Wall -Wextra -Werror -O2 -no-pie "$root/code/host/resize_test.c" \
    "$work/resize.o" "$work/smoke.o" "$sdk/nillib/native/libnilruntime_freestanding.a" -o "$work/smoke"
ulimit -c 0
"$work/smoke"
