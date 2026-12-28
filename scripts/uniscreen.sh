#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Run from the assembled Anomalous root after the checked uniscreen-image build.
set -euo pipefail
[[ $# == 1 ]] || { echo "expected run, check or reference" >&2; exit 2; }
case "$1" in
    run|check) ;;
    reference) export LIBGL_ALWAYS_SOFTWARE=1 ;;
    *) echo "expected run, check or reference" >&2; exit 2 ;;
esac
host=$(cd "$(dirname "$0")/../code/host" && pwd)
guest="$PWD/build/uniscreen/guest.o"
runtime="$PWD/runtime/nillib/native/libnilruntime_freestanding.a"
raster="$PWD/vessels/workspace-service/src/uniscreen_raster.rs"
for source in "$guest" "$runtime" "$raster"; do
    [[ -s "$source" ]] || { echo "missing Uniscreen build input $source" >&2; exit 1; }
done
work=$(mktemp -d "$PWD/build/vesper-host.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
pkg-config --print-errors --exists epoxy sdl2
read -r -a cflags <<<"$(pkg-config --cflags epoxy sdl2)"
read -r -a libs <<<"$(pkg-config --libs epoxy sdl2)"
flags=(--edition 2024 -Dwarnings -Copt-level=3 -Cpanic=abort)
rustc "${flags[@]}" -A non_camel_case_types -A non_upper_case_globals --crate-name raster \
    --crate-type rlib "$raster" -o "$work/libraster.rlib"
for module in device input; do
    cc -std=c11 -Wall -Wextra -Werror -O2 "${cflags[@]}" -c "$host/$module.c" -o "$work/$module.o"
done
if [[ $1 != run ]]; then
    cc -std=c11 -Wall -Wextra -Werror -O2 "${cflags[@]}" "$host/input_test.c" \
        "$work/input.o" "${libs[@]}" -o "$work/input-test"
    "$work/input-test"
fi
rustc "${flags[@]}" "$host/main.rs" --extern "raster=$work/libraster.rlib" \
    -Crelocation-model=static -Clink-arg="-Wl,-T,$host/strings.ld" \
    -Clink-arg="$work/device.o" -Clink-arg="$work/input.o" \
    -Clink-arg="$guest" -Clink-arg="$runtime" "${libs[@]/#/-Clink-arg=}" \
    -o "$work/uniscreen-radeon"
"$work/uniscreen-radeon" "$1"
