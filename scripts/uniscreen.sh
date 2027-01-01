#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Run from the assembled Anomalous root after building the matching image.
set -euo pipefail
usage() {
    echo "expected run, check, reference, queue-run, queue-smoke, queue-reference, sdma-prefer-run, sdma-run, sdma-smoke, sdma-va-run or sdma-va-smoke" >&2
    exit 2
}
[[ $# == 1 ]] || usage
module=input
sdma=0
guest_va=0
mode=$1
case "$1" in
    run|check) ;;
    reference) export LIBGL_ALWAYS_SOFTWARE=1 ;;
    queue-run|queue-smoke|queue-reference) module=queue ;;
    sdma-prefer-run)
        # Select once before launching the real renderer. A startup or
        # transfer failure after selection must never retry another path.
        scripts=$(cd "$(dirname "$0")" && pwd)
        scratch=$(mktemp -d "${TMPDIR:-/tmp}/vesper-sdma-select.XXXXXXXX")
        trap 'rm -r -- "$scratch"' EXIT
        NIL_SDK="$PWD/runtime" "$scripts/sdma-probe.sh" build "$scratch/probe"
        selected=$("$scripts/sdma-select.sh" "$scratch/probe")
        "$scripts/uniscreen.sh" "$selected"
        exit ;;
    sdma-va-run|sdma-va-smoke) module=queue; sdma=1; guest_va=1; mode="queue-${1#sdma-va-}" ;;
    sdma-run|sdma-smoke) module=queue; sdma=1; mode="queue-${1#sdma-}" ;;
    *) usage ;;
esac
host=$(cd "$(dirname "$0")/../code/host" && pwd)
guest="$PWD/build/uniscreen/guest.o"
runtime="$PWD/runtime/nillib/native/libnilruntime_freestanding.a"
raster="$PWD/vessels/workspace-service/src/uniscreen_raster.rs"
if [[ $module == queue ]]; then
    inputs=(scripts/uniscreen-queue.py build/uniscreen-queue-dev.img)
    if (( sdma )); then inputs+=("$runtime"); fi
else
    inputs=("$guest" "$runtime")
fi
for source in "$raster" "${inputs[@]}"; do
    [[ -s "$source" ]] || { echo "missing Uniscreen build input $source" >&2; exit 1; }
done
work=$(mktemp -d "$PWD/build/vesper-host.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
packages=(epoxy sdl2)
if (( sdma )); then packages+=(libdrm_amdgpu libdrm); fi
pkg-config --print-errors --exists "${packages[@]}"
read -r -a cflags <<<"$(pkg-config --cflags "${packages[@]}")"
read -r -a libs <<<"$(pkg-config --libs "${packages[@]}")"
# Keep Rust diagnostics independent of the build machine and whether the
# driver came from a standalone checkout or the assembled OS.
flags=(--edition 2024 -Dwarnings -Copt-level=3 -Cpanic=abort
       "--remap-path-prefix=$(rustc --print sysroot)/lib/rustlib/src/rust=rust"
       "--remap-path-prefix=$host=vesper/radeon/code/host"
       "--remap-path-prefix=${raster%/*}=vessels/workspace-service/src")
extra=()
if (( sdma )); then
    if [[ $mode == queue-smoke ]] && (( sdma )); then
        NIL_SDK="$PWD/runtime" "$host/../../scripts/sdma-test.sh"
    fi
    # Use the same checked freestanding SDK and archive as the booted image.
    NIL_SDK="$PWD/runtime" "$host/../../scripts/sdma-policy.sh" build "$work/policy.o"
    cflags+=(-DVESPER_SDMA)
    if (( guest_va )); then
        cflags+=(-DVESPER_SDMA_VA)
        flags+=(--cfg vesper_sdma_va)
    fi
    cc -std=c11 -Wall -Wextra -Werror -O2 "${cflags[@]}" -c "$host/sdma.c" -o "$work/sdma.o"
    extra=(--cfg vesper_sdma -Crelocation-model=static -Clink-arg="$work/sdma.o"
           -Clink-arg="$work/policy.o" -Clink-arg="$runtime")
fi
rustc "${flags[@]}" -A non_camel_case_types -A non_upper_case_globals --crate-name raster \
    --crate-type rlib "$raster" -o "$work/libraster.rlib"
for source in device "$module"; do
    cc -std=c11 -Wall -Wextra -Werror -O2 "${cflags[@]}" -c "$host/$source.c" -o "$work/$source.o"
done
if [[ $module == queue ]]; then
    build_queue_renderer() {
        rustc "${flags[@]}" "$host/queue.rs" --extern "raster=$work/libraster.rlib" \
            -Clink-arg="$work/device.o" -Clink-arg="$work/queue.o" "${extra[@]}" \
            "${libs[@]/#/-Clink-arg=}" "$@"
    }
    build_queue_renderer -o "$work/queue-host"
    if [[ $mode == queue-smoke ]] && (( sdma )); then
        cc -std=c11 -Wall -Wextra -Werror -O2 "${cflags[@]}" -c "$host/sdma_fence_test.c" -o "$work/fence.o"
        build_queue_renderer -Clink-arg="$work/fence.o" -Clink-arg=-Wl,--wrap=amdgpu_cs_query_fence_status \
            -o "$work/queue-fence-test"
        python3 -B "$host/sdma_recovery.py" "$work/queue-fence-test" 2>&1 | tee "$work/fence.log"
        grep -Fxq 'Vesper test withheld the fourth completed SDMA fence' "$work/fence.log"

        # Separate test binaries withhold the fourth successful GPU or
        # CPU unmap. Neither mapping hook enters the ordinary renderer.
        for fault in revoke cpu-revoke; do
            inject=()
            if [[ $fault == cpu-revoke ]]; then inject=(-DVESPER_TEST_CPU_REVOKE); fi
            cc -std=c11 -Wall -Wextra -Werror -O2 "${cflags[@]}" "${inject[@]}" \
                -c "$host/sdma_revoke_test.c" -o "$work/$fault.o"
            build_queue_renderer -Clink-arg="$work/$fault.o" \
                -Clink-arg=-Wl,--wrap=amdgpu_bo_va_op_raw -Clink-arg=-Wl,--wrap=amdgpu_cs_submit \
                -Clink-arg=-Wl,--wrap=amdgpu_cs_query_fence_status -Clink-arg=-Wl,--wrap=amdgpu_cs_query_reset_state2 \
                -Clink-arg=-Wl,--wrap=amdgpu_bo_cpu_map -Clink-arg=-Wl,--wrap=amdgpu_bo_cpu_unmap \
                -o "$work/queue-$fault-test"
            python3 -B "$host/sdma_recovery.py" "$work/queue-$fault-test" 2>&1 | tee "$work/$fault.log"
            grep -Fxq 'Vesper SDMA uncertain revocation, deferring cleanup to process exit' "$work/$fault.log"
        done
        grep -Fxq 'Vesper test withheld the fourth completed SDMA revocation' "$work/revoke.log"
        grep -Fxq 'Vesper test withheld the fourth completed SDMA CPU revocation' "$work/cpu-revoke.log"
        grep -Fxq 'Vesper SDMA CPU mapping revocation failed' "$work/cpu-revoke.log"
    fi
    if [[ $mode != queue-run ]]; then
        python3 -B "$host/queue_test.py" "${1#queue-}" "$work/queue-host"
    fi
    options=()
    if (( guest_va )); then options+=(--require-sdma-va)
    elif (( sdma )); then options+=(--require-sdma)
    fi
    python3 -B scripts/uniscreen-queue.py "${mode#queue-}" "$work/queue-host" "${options[@]}"
    exit
fi
if [[ $1 != run ]]; then
    cc -std=c11 -Wall -Wextra -Werror -O2 "${cflags[@]}" "$host/input_test.c" \
        "$work/input.o" "${libs[@]}" -o "$work/input-test"
    "$work/input-test"
    for suite in canvas desks; do
        rustc --edition 2024 -Dwarnings --test "$host/$suite.rs" -o "$work/$suite-test"
        "$work/$suite-test"
    done
fi
rustc "${flags[@]}" "$host/main.rs" --extern "raster=$work/libraster.rlib" \
    -Crelocation-model=static -Clink-arg="-Wl,-T,$host/strings.ld" \
    -Clink-arg="$work/device.o" -Clink-arg="$work/input.o" \
    -Clink-arg="$guest" -Clink-arg="$runtime" "${libs[@]/#/-Clink-arg=}" \
    -o "$work/uniscreen-radeon"
"$work/uniscreen-radeon" "$1"
