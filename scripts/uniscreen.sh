#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Run from the assembled Anomalous root after building the matching image.
set -euo pipefail
usage() {
    echo "expected run, check, reference, queue-run, queue-smoke or queue-reference" >&2
    exit 2
}
[[ $# == 1 ]] || usage
module=input
case "$1" in
    run|check) ;;
    reference) export LIBGL_ALWAYS_SOFTWARE=1 ;;
    queue-run|queue-smoke|queue-reference) module=queue ;;
    *) usage ;;
esac
host=$(cd "$(dirname "$0")/../code/host" && pwd)
guest="$PWD/build/uniscreen/guest.o"
runtime="$PWD/runtime/nillib/native/libnilruntime_freestanding.a"
raster="$PWD/vessels/workspace-service/src/uniscreen_raster.rs"
if [[ $module == queue ]]; then
    inputs=(scripts/uniscreen-queue.py build/uniscreen-queue-dev.img)
else
    inputs=("$guest" "$runtime")
fi
for source in "$raster" "${inputs[@]}"; do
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
for source in device "$module"; do
    cc -std=c11 -Wall -Wextra -Werror -O2 "${cflags[@]}" -c "$host/$source.c" -o "$work/$source.o"
done
if [[ $module == queue ]]; then
    rustc "${flags[@]}" "$host/queue.rs" --extern "raster=$work/libraster.rlib" \
        -Clink-arg="$work/device.o" -Clink-arg="$work/queue.o" "${libs[@]/#/-Clink-arg=}" \
        -o "$work/queue-host"
    if [[ $1 != queue-run ]]; then
        python3 -B "$host/queue_test.py" "${1#queue-}" "$work/queue-host"
    fi
    python3 -B scripts/uniscreen-queue.py "${1#queue-}" "$work/queue-host"
    exit
fi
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
