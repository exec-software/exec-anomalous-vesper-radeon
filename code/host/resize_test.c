// Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
// SPDX-License-Identifier: MIT
// Stateful fake PCI owner for the linked freestanding object. No device I/O.
#include "resize.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const int64_t initial[resize_word_count] = {
    0x15861002, 0x0402, 0x038000d1, 0x00800000, 0x8d01103c, 1, 0, 0x1ff00,
    8, 0x10000000, 1, 0x900000000, 0x1000000000, 0x3000000000,
    0x2000000000, 0x2000000000, 0x2000000000, 0x2000000000, 37, 207, 0xfff, 91
};
static struct {
    int64_t request[resize_word_count], live[resize_word_count], frozen[resize_word_count];
    char trace[32];
    unsigned length, reads, failed_read, changed_read, changed_field;
    unsigned lost, ignored, partial, rejected, sealed, consumed, held, retire_before;
} bus;
static unsigned cases;

static void reset(void) {
    memset(&bus, 0, sizeof bus);
    memcpy(bus.request, initial, sizeof initial);
    memcpy(bus.live, initial, sizeof initial);
    bus.held = 1;
}

int64_t exec_anomalous_vesper_radeon_resize_word(int64_t source, int64_t index) {
    assert(index >= 0 && index < resize_word_count);
    if (source == 0) return bus.request[index];
    assert(source == 1 && bus.reads > 0 && bus.reads != bus.failed_read);
    return bus.frozen[index];
}

static int original(void) {
    return bus.live[resize_programmed] == bus.request[resize_programmed] &&
        bus.live[resize_hardware_base] == bus.request[resize_hardware_base] &&
        bus.live[resize_assigned_base] == bus.request[resize_assigned_base] &&
        bus.live[resize_assigned_bytes] == bus.request[resize_assigned_bytes];
}

static int target(void) {
    return bus.live[resize_programmed] == 16 &&
        bus.live[resize_hardware_base] == bus.request[resize_approved_base] &&
        bus.live[resize_assigned_base] == bus.request[resize_approved_base] &&
        bus.live[resize_assigned_bytes] == bus.request[resize_approved_bytes];
}

int64_t exec_anomalous_vesper_radeon_resize_step(int64_t action, int64_t generation,
                                                int64_t approval) {
    assert(action >= 0 && action <= resize_seal_original);
    assert(bus.length + 1 < sizeof bus.trace);
    bus.trace[bus.length++] = (char)('0' + action);
    if (bus.consumed) {
        assert(action == resize_observe);
        return 0;
    }
    // A generation can retire between a readback and the requested step.
    if (action != resize_observe && action == bus.retire_before) ++bus.live[resize_generation];
    if (generation != bus.live[resize_generation]) return 0;
    assert(bus.held);
    assert(approval == bus.live[resize_approval]);
    if (action == resize_observe) {
        if (++bus.reads == bus.failed_read) return -1;
        memcpy(bus.frozen, bus.live, sizeof bus.live);
        if (bus.reads == bus.changed_read) bus.frozen[bus.changed_field] ^= 1;
        return 1;
    }
    assert(bus.live[resize_guards] == 0xfff);
    assert(bus.live[resize_binding] == 37);
    assert(bus.reads && !memcmp(bus.frozen, bus.live, sizeof bus.live));
    if (bus.rejected == action) return 0;
    if (bus.ignored == action) return 1;
    switch (action) {
    case resize_disable_original:
    case resize_disable_target:
        assert(bus.live[resize_command] == 0x0402);
        assert(action == resize_disable_original ? original() : target());
        bus.live[resize_command] = 0x0400;
        break;
    case resize_apply_target:
        assert(bus.live[resize_command] == 0x0400 && original());
        bus.live[resize_programmed] = 16;
        if (bus.partial == 1) break;
        bus.live[resize_hardware_base] = bus.request[resize_approved_base];
        if (bus.partial == 2) break;
        bus.live[resize_assigned_base] = bus.request[resize_approved_base];
        bus.live[resize_assigned_bytes] = bus.request[resize_approved_bytes];
        break;
    case resize_restore_original:
        assert(bus.live[resize_command] == 0x0400);
        bus.live[resize_programmed] = bus.request[resize_programmed];
        bus.live[resize_hardware_base] = bus.request[resize_hardware_base];
        bus.live[resize_assigned_base] = bus.request[resize_assigned_base];
        bus.live[resize_assigned_bytes] = bus.request[resize_assigned_bytes];
        break;
    case resize_enable_original:
    case resize_enable_target:
        assert(bus.live[resize_command] == 0x0400);
        assert(action == resize_enable_original ? original() : target());
        bus.live[resize_command] = 0x0402;
        break;
    case resize_seal_original:
    case resize_seal_target:
        assert(bus.live[resize_command] == 0x0402);
        assert(action == resize_seal_original ? original() : target());
        bus.sealed = (unsigned)action;
        bus.consumed = 1;
        break;
    default:
        assert(0);
    }
    return (bus.lost & (1u << action)) ? -1 : 1;
}

static void expect(int32_t result, const char *trace) {
    ++cases;
    int32_t actual = exec_anomalous_vesper_radeon_resize_entry();
    if (actual != result || strcmp(bus.trace, trace) != 0) {
        fprintf(stderr, "case %u expected %x/%s, received %x/%s\n",
                cases, (unsigned)result, trace, (unsigned)actual, bus.trace);
        assert(0);
    }
    if (result == resize_committed || result == resize_restored) {
        assert(bus.sealed == (result == resize_committed ? resize_seal_target : resize_seal_original));
        assert(result == resize_committed ? target() : original());
        assert(bus.live[resize_command] == 0x0402);
        bus.held = 0;
    }
    if (result == resize_quarantine) assert(bus.held);
}

static void invalid(unsigned field, int64_t value) {
    reset();
    bus.request[field] = bus.live[field] = value;
    expect(resize_refused, "");
}

int main(void) {
    extern int32_t __ny_entry(void);
    assert(__ny_entry() == 0);
    reset();
    expect(resize_committed, "01020307");
    // A consumed one-shot approval cannot reach a second owner operation.
    memset(bus.trace, 0, sizeof bus.trace);
    bus.length = 0;
    expect(resize_refused, "0");
    reset();
    bus.request[resize_approved_base] = bus.live[resize_approved_base] = initial[resize_assigned_base];
    expect(resize_committed, "01020307");
    for (int bit = 0; bit < 12; ++bit) invalid(resize_guards, 0xfff ^ (1 << bit));
    invalid(resize_guards, 0x1fff);
    invalid(resize_identity, 0x11111234);
    invalid(resize_command, 0x0406);
    invalid(resize_command, 2);
    invalid(resize_bar, 2);
    invalid(resize_programmed, -1);
    invalid(resize_approved_base, initial[resize_approved_base] + 4096);
    invalid(resize_assigned_base, initial[resize_assigned_base] + 4096);
    invalid(resize_hardware_base, initial[resize_approved_base]);
    invalid(resize_parent_bytes, initial[resize_parent_bytes] - 0x100000);
    invalid(resize_parent_bytes, INT64_MAX);
    invalid(resize_approved_bytes, INT64_MAX);
    invalid(resize_required_bytes, 1);
    invalid(resize_required_bytes, 0x20000000);
    invalid(resize_binding, 0);
    invalid(resize_generation, -1);
    invalid(resize_approval, 0);
    for (unsigned field = 0; field < resize_word_count; ++field) {
        reset();
        bus.changed_field = field;
        bus.changed_read = 1;
        expect(resize_refused, "0");
        reset();
        bus.changed_field = field;
        bus.changed_read = 3;
        expect(resize_quarantine, "01020");
    }
    const char *reads[] = {"", "0", "010", "01020", "0102030"};
    for (unsigned n = 1; n <= 4; ++n) {
        reset();
        bus.failed_read = n;
        expect(n == 1 ? resize_refused : resize_quarantine, reads[n]);
    }
    for (unsigned n = 1; n <= 2; ++n) {
        reset();
        bus.partial = n;
        expect(resize_restored, "0102050608");
    }
    const char *lost[] = {"", "010608", "0102050608", "01020304050608"};
    const char *ignored[] = {"", "0108", "01020608", "010203050608"};
    for (unsigned n = 1; n <= 3; ++n) {
        reset();
        bus.lost = 1u << n;
        expect(resize_restored, lost[n]);
        reset();
        bus.ignored = n;
        expect(resize_restored, ignored[n]);
        reset();
        bus.rejected = n;
        expect(resize_restored, ignored[n]);
    }
    const char *failed[] = {"01020304", "0102030405", "010203040506"};
    const char *unverified[] = {"010203040", "01020304050", "0102030405060"};
    for (unsigned n = 4; n <= 6; ++n) {
        reset();
        bus.lost = (1u << resize_enable_target) | (1u << n);
        expect(resize_quarantine, failed[n - 4]);
        reset();
        bus.lost = 1u << resize_enable_target;
        bus.ignored = n;
        expect(resize_quarantine, unverified[n - 4]);
        reset();
        bus.lost = 1u << resize_enable_target;
        bus.failed_read = n + 1;
        expect(resize_quarantine, unverified[n - 4]);
    }
    reset();
    bus.retire_before = resize_apply_target;
    expect(resize_quarantine, "01020");
    assert(original() && bus.live[resize_command] == 0x0400);
    reset();
    bus.retire_before = resize_seal_target;
    expect(resize_quarantine, "01020307");
    assert(target() && !bus.sealed);
    reset();
    bus.lost = 1u << resize_seal_target;
    expect(resize_quarantine, "01020307");
    reset();
    bus.lost = (1u << resize_enable_target) | (1u << resize_seal_original);
    expect(resize_quarantine, "01020304050608");
    printf("Radeon resize entry passed %u simulated owner transactions\n", cases);
    return 0;
}
