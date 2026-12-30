#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Inspect the same surfaceless EGL device as the queue, without a guest.
set -euo pipefail
case "${1:-}" in
    probe|smoke) [[ $# == 1 ]] || exit 2 ;;
    build) [[ $# == 2 && -n $2 && ! -d $2 ]] || exit 2 ;;
    *) echo "usage: $0 probe | smoke | build OUTPUT" >&2; exit 2 ;;
esac
root=$(cd "$(dirname "$0")/.." && pwd)
sdk=${NIL_SDK:-"$PWD/runtime"}
host="$root/code/host"
work=$(mktemp -d "${TMPDIR:-/tmp}/vesper-sdma-probe.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
packages=(epoxy sdl2 libdrm_amdgpu libdrm)
pkg-config --print-errors --exists "${packages[@]}"
read -r -a cflags <<<"$(pkg-config --cflags "${packages[@]}")"
read -r -a libs <<<"$(pkg-config --libs "${packages[@]}")"
flags=(-std=c11 -O2 -Wall -Wextra -Werror -no-pie -ffunction-sections -Wl,--gc-sections
       -DVESPER_SDMA -DVESPER_SDMA_PROBE "${cflags[@]}")
if [[ $1 == smoke ]]; then
    cc "${flags[@]}" "$host/sdma_probe_test.c" -o "$work/cleanup"
    "$work/cleanup" 2>"$work/cleanup.log"
    echo "Vesper SDMA probe passed eligible and refused EGL cleanup checks (simulated)"
    exit 0
fi
NIL_SDK="$sdk" "$root/scripts/sdma-policy.sh" build "$work/policy.o"
cc "${flags[@]}" "$host/device.c" "$host/sdma.c" \
    "$work/policy.o" "$sdk/nillib/native/libnilruntime_freestanding.a" "${libs[@]}" \
    -o "$work/probe"
if [[ $1 == build ]]; then
    install -m 755 "$work/probe" "$2"
else
    "$work/probe"
fi
