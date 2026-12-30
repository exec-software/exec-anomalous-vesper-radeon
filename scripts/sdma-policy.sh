#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Build or test the freestanding policy. No DRM headers or devices needed.
set -euo pipefail
export LC_ALL=C

usage() {
    echo "usage: $0 smoke | build OUTPUT.o" >&2
    exit 2
}
case "${1:-}" in
    smoke) [[ $# == 1 ]] || usage ;;
    build) [[ $# == 2 && -n $2 && ! -d $2 ]] || usage ;;
    *) usage ;;
esac
root=$(cd "$(dirname "$0")/.." && pwd)
sdk=${NIL_SDK:-}
if [[ -z $sdk ]]; then
    for candidate in "$PWD/runtime" "$root/../../runtime" "$root/.execute/djinn-runtime/nil-sdk/bin"; do
        if [[ -x $candidate/nilcompiler ]]; then sdk=$candidate; break; fi
    done
fi
if [[ -z $sdk || ! -x $sdk/nilcompiler || ! -x $sdk/nilassembler ]]; then
    echo "Set NIL_SDK to a directory containing nilcompiler and nilassembler" >&2
    exit 1
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/vesper-sdma.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
source_dir="$root/code/vesper/radeon"
compile() {
    local sources=("$source_dir/sdma_$1.ny" "$source_dir/sdma.ny" "$source_dir.ny")
    if [[ $1 != guest ]]; then sources+=("$source_dir/sdma_transfer.ny"); fi
    "$sdk/nilcompiler" --quiet --no-bundle --no-stdlib -o "$work/$1.nil" \
        "${sources[@]}"
}
compile entry
"$sdk/nilassembler" --unmanaged --freestanding --no-red-zone --emit-llvm "$work/entry.ll" \
    -o "$work/sdma.o" "$work/entry.nil"
# A portable build must not quietly acquire the hosted NIL runtime or libc.
nm -g --format=posix "$work/sdma.o" | awk '{print $1, $2}' | sort >"$work/symbols"
diff -u - "$work/symbols" <<'SYMBOLS'
__ny_entry T
exec_anomalous_vesper_radeon_sdma_emit U
exec_anomalous_vesper_radeon_sdma_input U
exec_anomalous_vesper_radeon_sdma_operate U
nyrt_abi_version U
nyrt_context_begin U
nyrt_context_end U
nyrt_fail U
nyrt_profile_site U
SYMBOLS
if [[ $1 == build ]]; then
    mkdir -p -- "$(dirname -- "$2")"
    cp -- "$work/sdma.o" "$2"
    exit 0
fi

compile smoke
"$sdk/nilinterpreter" --no-ai --strict-bounds --memory-mode=safe "$work/smoke.nil"

# Run the same translation boundaries in native code, including overflow
# inputs that must be rejected before arithmetic on the supplied span.
"$sdk/nilassembler" --unmanaged --freestanding --no-red-zone --code-model large \
    -o "$work/smoke.o" "$work/smoke.nil"
cc -std=c11 -Wall -Wextra -Werror -O2 -no-pie -x c - -x none "$work/smoke.o" \
    "$sdk/nillib/native/libnilruntime_freestanding.a" -o "$work/smoke" <<'C'
#include <stdint.h>
extern int32_t __ny_entry(void);
int main(void) { return __ny_entry(); }
C
"$work/smoke"

# Link the exact production object to fake callbacks. Check the complete
# native ABI without giving the fixture access to a command submission API.
cat >"$work/policy.c" <<'C'
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

extern int32_t __ny_entry(void);

static int64_t input[15] = {
    0x15861002, 2, 0x038000d1, 0, 0x8d01103c, 1, 0x060101, 1, 256, 32
};
static int64_t expected[36] = {1, 4095, 0, 0xfffff000, 0x1234, 0xaa000000, 0x4321, 0};
static int64_t emitted;
static int64_t refuse = -1;
static int64_t trace[12], fail, fail_cleanup, denied;
static unsigned expected_steps, steps;

int64_t exec_anomalous_vesper_radeon_sdma_input(int64_t index) {
    if (index < 0 || index >= 15) abort();
    return input[index];
}

int64_t exec_anomalous_vesper_radeon_sdma_emit(int64_t index, int64_t value) {
    if (input[14] == 2 || index != emitted || index >= 36 || value != expected[index]) abort();
    if (index == refuse) return 0;
    ++emitted;
    return 1;
}

int64_t exec_anomalous_vesper_radeon_sdma_operate(int64_t action, int64_t slot) {
    if (input[14] != 2 || slot != (input[10] & 1) || steps >= expected_steps ||
        action != trace[steps]) abort();
    ++steps;
    return action == fail || action == fail_cleanup ? denied : 1;
}

static void check(int64_t status, int64_t words) {
    emitted = steps = 0;
    int64_t result = __ny_entry();
    if (steps != expected_steps) abort();
    expected_steps = 0;
    if (result != status || emitted != words) {
        fprintf(stderr, "SDMA policy returned %lld after %lld words, expected %lld and %lld\n",
                (long long)result, (long long)emitted, (long long)status, (long long)words);
        exit(1);
    }
}

// Expect the prefix through the failed action. Append only the exact
// releases allowed after that failure, including failure of a release.
static void check_transfer(int64_t completed, int64_t stop, int64_t cleanup) {
    input[10] = completed;
    input[11] = completed < 2 ? 0 : completed - 1;
    input[12] = 0x300000;
    input[13] = completed & 1;
    input[14] = 2;
    fail = stop;
    fail_cleanup = cleanup;
    for (int i = 1; i <= (stop ? stop : 12); ++i) trace[expected_steps++] = i;
    if (stop == 3) trace[expected_steps++] = 8;
    if (stop == 2 || (stop == 3 && cleanup != 8)) trace[expected_steps++] = 9;
    if (stop == 11) trace[expected_steps++] = 12;
    check(stop ? 4 : 0, 0);
}

static void check_lifecycle(void) {
    const int64_t counts[] = {0, 1, 2, 3, 4, UINT32_MAX, INT64_C(0x100000000)};
    const int64_t errors[] = {0, -1, 2, INT64_C(0x100000001), INT64_MIN, INT64_MAX};
    for (unsigned c = 0; c < sizeof(counts) / sizeof(counts[0]); ++c) {
        int64_t count = counts[c];
        check_transfer(count, 0, 0);
        for (unsigned e = 0; e < sizeof(errors) / sizeof(errors[0]); ++e) {
            denied = errors[e];
            for (int step = 1; step <= 12; ++step) check_transfer(count, step, 0);
            check_transfer(count, 2, 9);
            check_transfer(count, 3, 8);
            check_transfer(count, 3, 9);
            check_transfer(count, 11, 12);
        }
        // Reject wrong-slot, stale-ticket, non-frame and over-wide inputs
        // before operating on any resource. No invalid case may emit words.
        const int64_t invalid[] = {INT64_MIN, -1, 0, 1, 2, 4096, 0x300001,
                                   INT64_C(0x100000000), INT64_C(0x100000001), INT64_MAX};
        for (int field = 11; field <= 13; ++field) {
            int64_t saved = input[field];
            for (unsigned j = 0; j < sizeof(invalid) / sizeof(invalid[0]); ++j) {
                if (invalid[j] == saved) continue;
                input[field] = invalid[j];
                check(2, 0);
            }
            input[field] = saved;
        }
    }
    input[10] = INT64_C(0x100000001);
    input[11] = INT64_C(0x100000000);
    input[13] = 1;
    check(2, 0);
    input[10] = INT64_MIN;
    input[11] = input[13] = 0;
    check(2, 0);
    // A valid ticket must still pass the device profile gate.
    input[10] = 2;
    input[11] = 1;
    input[6] = 0x060100;
    check(1, 0);
}

// Walk the whole reservation independently. Count each guard page and
// compare every permission, length, address half and relocated packet.
static void check_plan(int64_t base) {
    const int64_t page = 4096, frame = 0x300000;
    input[10] = base;
    input[11] = 0x908000;
    input[12] = frame;
    input[13] = 0;
    input[14] = 1;
    int64_t cursor = base + page;
    for (int role = 0; role < 5; ++role) {
        int64_t *record = &expected[4 * role];
        record[0] = cursor & 0xffffffff;
        record[1] = cursor >> 32;
        record[2] = role < 3 ? frame : page;
        record[3] = (role == 1 || role == 2) ? 2 : 1;
        cursor += record[2] + page;
    }
    if (cursor != base + input[11]) abort();
    for (int slot = 0; slot < 2; ++slot) {
        const int64_t *destination = &expected[4 * (slot + 1)];
        int64_t *packet = &expected[20 + 8 * slot];
        packet[0] = 1;
        packet[1] = frame - 1;
        packet[2] = 0;
        packet[3] = expected[0];
        packet[4] = expected[1];
        packet[5] = destination[0];
        packet[6] = destination[1];
        packet[7] = 0;
    }
    check(0, 36);
}

static void check_probe(void) {
    const int reasons[] = {12, 11, 10, 10, 12, 12, 13, 14, 15, 16};
    input[14] = 3;
    check(0, 0);
    for (int i = 0; i < 10; ++i) {
        int64_t saved = input[i];
        input[i] = i == 3 ? 0x10000 : i == 0 ? 0x15871002 : 0;
        check(reasons[i], 0);
        input[i] = saved;
    }
    input[4] = UINT32_MAX;
    check(10, 0);
    input[4] = 0x8d01103c;
    for (int i = 10; i <= 13; ++i) {
        input[i] = 1;
        check(2, 0);
        input[i] = 0;
    }
    input[14] = 0;
}

int main(void) {
    check_probe();
    check(0, 0);
    for (int i = 0; i < 10; ++i) {
        int64_t saved = input[i];
        input[i] = i == 3 ? 0x10000 : 0;
        check(1, 0);
        input[i] = saved;
    }
    for (int i = 10; i < 14; ++i) {
        input[i] = 4096;
        check(2, 0);
        input[i] = 0;
    }
    input[10] = 0x1234fffff000;
    input[11] = 0x4321aa000000;
    input[12] = 4096;
    input[13] = 4096;
    check(0, 8);
    input[12] = 3145728;
    expected[1] = 0x2fffff;
    check(0, 8);
    for (refuse = 0; refuse < 8; ++refuse) check(3, refuse);
    refuse = -1;
    input[13] = input[11] + 4096;
    check(2, 0);
    input[13] = 4096;
    check(0, 8);
    check_plan(4096);
    // Exercise each page position of the 32-bit carry inside the arena.
    for (int64_t base = 0x200000000 - 0x908000; base <= 0x200000000; base += 4096)
        check_plan(base);
    check_plan((INT64_C(1) << 48) - 0x908000);
    for (refuse = 0; refuse < 36; ++refuse) check(3, refuse);
    refuse = -1;
    for (int i = 10; i < 14; ++i) {
        int64_t saved = input[i];
        input[i] = saved + 4096;
        check(2, 0);
        input[i] = saved - 1;
        check(2, 0);
        input[i] = saved;
    }
    input[14] = -1;
    check(2, 0);
    input[14] = 3;
    check(2, 0);
    input[14] = 1;
    input[10] = INT64_MAX;
    check(2, 0);
    input[10] = 0;
    check(2, 0);
    check_plan(4096);
    check_lifecycle();
    return 0;
}
C
check_policy() {
    cc -std=c11 -Wall -Wextra -Werror -O2 -no-pie "$work/policy.c" "$1" \
        "$sdk/nillib/native/libnilruntime_freestanding.a" -o "$work/policy"
    "$work/policy"
}
check_policy "$work/sdma.o"

# Repeat all callback traces with the OS scalar compiler flags where the
# Uniscreen toolchain is available. Keep the direct object check mandatory.
if command -v clang-18 >/dev/null; then
    clang-18 --no-default-config --target=x86_64-pc-linux-gnu -x ir -Oz -c \
        -ffreestanding -fno-pic -fno-stack-protector -mno-red-zone -mcmodel=large \
        -mgeneral-regs-only -o "$work/scalar.o" "$work/entry.ll"
    nm -g --format=posix "$work/scalar.o" | awk '{print $1, $2}' | sort >"$work/scalar-symbols"
    diff -u "$work/symbols" "$work/scalar-symbols"
    objdump -d --no-show-raw-insn "$work/scalar.o" >"$work/scalar.asm"
    if grep -E '%([xyz]?mm)[0-9]' "$work/scalar.asm"; then
        echo "Unexpected SIMD register in scalar SDMA policy" >&2
        exit 1
    fi
    check_policy "$work/scalar.o"
    echo "Vesper SDMA optimized scalar policy passed transfer and rollback checks"
else
    echo "clang-18 unavailable, skipped the additional scalar policy build" >&2
fi

# Verify the guest import contract and both packet profiles. Refuse each
# callback in turn. A denied stream must stop without emitting another word.
compile guest
"$sdk/nilassembler" --unmanaged --freestanding --no-red-zone --code-model large \
    -o "$work/guest.o" "$work/guest.nil"
nm -g --format=posix "$work/guest.o" | awk '{print $1, $2}' | sort >"$work/guest-symbols"
diff -u - "$work/guest-symbols" <<'SYMBOLS'
__ny_entry T
exec_anomalous_vesper_radeon_sdma_guest_emit U
exec_anomalous_vesper_radeon_sdma_guest_mode U
nyrt_abi_version U
nyrt_context_begin U
nyrt_context_end U
nyrt_fail U
nyrt_profile_site U
SYMBOLS
cc -std=c11 -Wall -Wextra -Werror -O2 -no-pie -x c - -x none "$work/guest.o" \
    "$sdk/nillib/native/libnilruntime_freestanding.a" -o "$work/guest" <<'C'
#include <stdint.h>
#include <stdlib.h>

extern int32_t __ny_entry(void);
static int64_t mode, queries, count, stop;
static const uint32_t logical[16] = {
    1, 0x2fffff, 0, 0x10000000, 0, 0x20000000, 0, 0,
    1, 0x2fffff, 0, 0x10000000, 0, 0x20400000, 0, 0
};
static const uint32_t translated[40] = {
    1, 0x2fffff, 0, 0x1000, 2, 0x302000, 2, 0,
    0x1000, 2, 0x300000, 1, 0x302000, 2, 0x300000, 2, 0x904000, 2, 4096, 1,
    1, 0x2fffff, 0, 0x1000, 2, 0x603000, 2, 0,
    0x1000, 2, 0x300000, 1, 0x603000, 2, 0x300000, 2, 0x906000, 2, 4096, 1
};

int64_t exec_anomalous_vesper_radeon_sdma_guest_mode(void) {
    if (++queries != 1 || count) abort();
    return mode;
}

int64_t exec_anomalous_vesper_radeon_sdma_guest_emit(int64_t index, int64_t value) {
    if (queries != 1 || index != count || (mode != 5 && mode != 6)) abort();
    if (index >= (mode == 5 ? 16 : 40) || value != (mode == 5 ? logical : translated)[index]) abort();
    if (index == stop) return 0;
    ++count;
    return 1;
}

int main(void) {
    const int64_t invalid[] = {INT64_MIN, -1, 0, 3, 4, 7, 0x100000006, INT64_MAX};
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        mode = invalid[i];
        queries = count = 0;
        if (__ny_entry() != 1 || queries != 1 || count) return 1;
    }
    for (mode = 5; mode <= 6; ++mode) {
        int64_t limit = mode == 5 ? 16 : 40;
        for (stop = 0; stop <= limit; ++stop) {
            queries = count = 0;
            if (__ny_entry() != (stop == limit ? 0 : 2) || queries != 1 || count != stop) return 1;
        }
    }
    return 0;
}
C
"$work/guest"
echo "Vesper SDMA policy passed strict VM, guarded layout, transfer lifecycle, native adapter and SDM1/SDM2 guest checks"
