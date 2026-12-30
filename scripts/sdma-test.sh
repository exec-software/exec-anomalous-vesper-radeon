#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Exercise the real Linux adapter and Ny object without linking a DRM driver.
set -euo pipefail
if [[ $# != 0 && ( $# != 1 || $1 != smoke ) ]]; then
    echo "usage: $0 [smoke]" >&2
    exit 2
fi
root=$(cd "$(dirname "$0")/.." && pwd)
sdk=${NIL_SDK:-"$PWD/runtime"}
work=$(mktemp -d "${TMPDIR:-/tmp}/vesper-sdma-test.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
NIL_SDK="$sdk" "$root/scripts/sdma-policy.sh" build "$work/policy.o"
flags=$(pkg-config --cflags libdrm_amdgpu libdrm)
read -r -a cflags <<<"$flags"
# Keep file calls interposable in this fixture. Fortify can rewrite pread to __pread_chk.
cc -std=c11 -Wall -Wextra -Werror -O2 -no-pie "${cflags[@]}" -U_FORTIFY_SOURCE \
    "$root/code/host/sdma.c" "$root/code/host/sdma_test.c" "$work/policy.o" \
    "$sdk/nillib/native/libnilruntime_freestanding.a" \
    -Wl,--wrap=open,--wrap=close,--wrap=fstat,--wrap=pread \
    -Wl,--wrap=exec_anomalous_vesper_radeon_sdma_emit,--wrap=__ny_entry -o "$work/test"
ulimit -c 0
if ! "$work/test" 2>"$work/log"; then
    cat "$work/log" >&2
    exit 1
fi
for reason in pci_changed pci_read pci_close device_query sdma_query teardown; do
    grep -Fxq "Vesper SDMA profile failed reason=$reason" "$work/log"
done
for reason in pci_subsystem_unavailable board sdma_version ring_zero ib_start_alignment ib_size_alignment; do
    grep -Fxq "Vesper SDMA profile refused reason=$reason" "$work/log"
done
# Exercise the launch choice without changing the production probe or
# starting a queue. A build, invocation or cleanup error cannot select GL.
cat > "$work/result" <<'SH'
#!/bin/sh
echo ignored-output
exit "$PROBE_STATUS"
SH
chmod +x "$work/result"
for result in 0 1 2 3 126 143; do
    rc=0
    selected=$(PROBE_STATUS="$result" "$root/scripts/sdma-select.sh" "$work/result" 2>>"$work/log") || rc=$?
    case "$result" in
        0) [[ $rc == 0 && $selected == sdma-run ]] ;;
        3) [[ $rc == 0 && $selected == queue-run ]] ;;
        *) [[ $rc == "$result" && -z $selected ]] ;;
    esac
done
echo "Vesper SDMA adapter passed profile, selection, guarded allocation, transfer ordering, fence, GPU and CPU revocation and teardown checks (simulated DRM)"
