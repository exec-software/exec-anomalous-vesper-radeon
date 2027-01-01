#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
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
work=$(mktemp -d "${TMPDIR:-/tmp}/vesper-rebar.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
compile() {
    "$sdk/nilcompiler" --quiet --no-bundle --no-stdlib -o "$work/$1.nil" \
        "$src/rebar_$1.ny" "$src/rebar.ny" "$src.ny"
    "$sdk/nilassembler" --unmanaged --freestanding --no-red-zone --code-model large \
        -o "$work/$1.o" "$work/$1.nil"
}

compile entry
# Give this policy a distinct symbol so a consumer can link it beside SDMA.
objcopy --redefine-sym __ny_entry=exec_anomalous_vesper_radeon_rebar_entry \
    "$work/entry.o" "$work/rebar.o"
nm -g --format=posix "$work/rebar.o" | awk '{print $1, $2}' | sort >"$work/symbols"
diff -u - "$work/symbols" <<'SYMBOLS'
exec_anomalous_vesper_radeon_rebar_entry T
exec_anomalous_vesper_radeon_rebar_input U
nyrt_abi_version U
nyrt_context_begin U
nyrt_context_end U
nyrt_fail U
nyrt_profile_site U
SYMBOLS

if [[ $1 == build ]]; then
    mkdir -p -- "$(dirname -- "$2")"
    cp -- "$work/rebar.o" "$2"
    exit 0
fi
compile smoke
"$sdk/nilinterpreter" --no-ai --strict-bounds --memory-mode=safe "$work/smoke.nil"
cc -std=c11 -Wall -Wextra -Werror -O2 -no-pie -x c - -x none "$work/rebar.o" \
    "$work/smoke.o" "$sdk/nillib/native/libnilruntime_freestanding.a" -o "$work/smoke" <<'C'
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

extern int32_t __ny_entry(void);
extern int32_t exec_anomalous_vesper_radeon_rebar_entry(void);
static int64_t words[13] = {
    0x15861002, 2, 0x038000d1, 0x00800000, 0x8d01103c, 1,
    0, 0x1ff00, 8, 268435456, 1, 0, 0
};
static uint32_t seen;
int64_t exec_anomalous_vesper_radeon_rebar_input(int64_t i) {
    if (i < 0 || i >= 13 || (seen & (1u << i))) abort();
    seen |= 1u << i;
    return words[i];
}
static void expect(int32_t expected) {
    seen = 0;
    int32_t got = exec_anomalous_vesper_radeon_rebar_entry();
    if (got != expected || seen != 0x1fff) {
        fprintf(stderr, "ReBAR returned %d instead of %d, fields %x\n", got, expected, seen);
        exit(1);
    }
}
int main(void) {
    int32_t status = __ny_entry();
    if (status) return status;
    expect(8);
    words[11] = words[12] = INT64_C(68719476736);
    expect(16);
    words[8] = -1;
    expect(-8);
    words[8] = 16;
    expect(-5);
    words[9] = words[11];
    expect(16);
    words[5] = 2;
    expect(-1);
    words[5] = 1;
    words[1] = 0;
    expect(-1);
    return 0;
}
C
"$work/smoke"
echo 'Radeon Resizable BAR policy and freestanding entry passed'
