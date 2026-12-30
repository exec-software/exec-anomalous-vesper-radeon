/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Link in place of libdrm. The adapter, headers, and Ny policy are real.
 * Check that CPU readback and SDMA mappings never overlap.
 */
#define _GNU_SOURCE
#include "sdma.h"
#include <amdgpu.h>
#include <amdgpu_drm.h>
#include <xf86drm.h>
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef NDEBUG
#error "The SDMA lifecycle test needs assertions"
#endif

enum { page = 4096, bytes = 1024 * 768 * 4, render_fd = 51, config_fd, export_fd };
static const char node[] = "/fixture/render";
static int render, config, reads;
static drmVersion version = {.name = "amdgpu"};
static enum profile_fault {
    reference, missing_subsystem, other_subsystem, changed_header, short_first, short_second, lost_config,
    bad_ip, no_ring_zero, bad_start_alignment, bad_size_alignment, lost_device, lost_render
} profile;
static int probing, admission_only, snapshots, reject_before_release;
static unsigned changed_word;

int __wrap_open(const char *path, int flags, ...) {
    if (!strcmp(path, node)) {
        int access = probing ? O_RDONLY : O_RDWR;
        assert(!render && flags == (access | O_CLOEXEC | O_NOFOLLOW));
        render = 1;
        return render_fd;
    }
    assert(render && !config && !strcmp(path, "/sys/dev/char/226:128/device/config"));
    assert(flags == (O_RDONLY | O_CLOEXEC));
    config = 1;
    return config_fd;
}

int __wrap_fstat(int fd, struct stat *info) {
    assert(render && fd == render_fd);
    *info = (struct stat){.st_mode = S_IFCHR, .st_rdev = makedev(226, 128)};
    return 0;
}

ssize_t __wrap_pread(int fd, void *out, size_t count, off_t offset) {
    uint32_t words[16] = {0x15861002, 0x48100407, 0x038000d1, 0x00800000, [11] = 0x8d01103c};
    assert(config && fd == config_fd && count == sizeof(words) && !offset && reads < 2);
    ++reads;
    if (profile == missing_subsystem || reject_before_release) words[11] = UINT32_MAX;
    if (profile == other_subsystem) words[11] ^= 0x10000;
    if (profile == changed_header && reads == 2) words[changed_word] ^= 1;
    if ((profile == short_first && reads == 1) || (profile == short_second && reads == 2))
        --count;
    memcpy(out, words, count);
    return count;
}

int __wrap_close(int fd) {
    if (fd == config_fd) {
        assert(config && reads == (profile == short_first ? 1 : 2));
        ++snapshots;
        config = reads = 0;
        if (profile == lost_config) return -1;
    } else {
        assert(fd == render_fd && render && !config);
        render = 0;
        if (profile == lost_render) return -1;
    }
    return 0;
}

int drmGetNodeTypeFromFd(int fd) { assert(fd == render_fd); return DRM_NODE_RENDER; }
drmVersionPtr drmGetVersion(int fd) { assert(fd == render_fd); return &version; }
void drmFreeVersion(drmVersionPtr v) { assert(v == &version); }

static struct amdgpu_device { int live; } device;
static struct amdgpu_context { int live; } context;
static struct amdgpu_bo_list { int live; } lists[2];
// The two destination addresses straddle 4 GiB. The independent offsets
// leave one guard page at each end and between every pair of objects.
static struct amdgpu_va { int live; uint64_t address; } arena = {.address = 0x2ffa00000};
enum { extent = 0x908000 };
static const uint64_t guest_base = UINT64_C(0x200000000);
static int guest_va, refuse_fixed, fixed_requests;
// Wire images independent of the adapter and its host Ny plan.
static const uint32_t guest[2][20] = {
    {1, bytes - 1, 0, 0x1000, 2, 0x302000, 2, 0,
     0x1000, 2, bytes, 1, 0x302000, 2, bytes, 2, 0x904000, 2, page, 1},
    {1, bytes - 1, 0, 0x1000, 2, 0x603000, 2, 0,
     0x1000, 2, bytes, 1, 0x603000, 2, bytes, 2, 0x906000, 2, page, 1},
};
enum stage { empty, allocated, cpu, sealed };
enum slot { source, destination0, destination1, commands0, commands1, count };
static struct amdgpu_bo {
    enum stage stage;
    uint32_t offset, size;
} slots[count] = {
    [source]       = {.offset = 0x001000, .size = bytes},
    [destination0] = {.offset = 0x302000, .size = bytes},
    [destination1] = {.offset = 0x603000, .size = bytes},
    [commands0]    = {.offset = 0x904000, .size = page},
    [commands1]    = {.offset = 0x906000, .size = page},
};

static amdgpu_bo_handle member(unsigned slot, unsigned role) {
    assert(slot < 2 && role < 3);
    const unsigned ids[] = {source, destination0 + slot, commands0 + slot};
    return &slots[ids[role]];
}

static int next_slot, acquisition, fail_at;
static int refuse(void) { return ++acquisition == fail_at; }
static uint8_t *readback;
static unsigned cpu_attempts, cpu_maps, cpu_unmaps;
static _Alignas(page) uint32_t packet[2][page / 4];
static uint32_t pixels[bytes / 4];
static enum fault { good, submit_error, stale, timeout, fence_error, reset_error, reset,
                    map_source, map_destination, map_commands, rollback_source, rollback_destination,
                    unmap_commands, unmap_destination, unmap_source, release_error,
                    readback_map, readback_unmap, null_map, null_unmap } fault;
static unsigned bound, active, maps, unmaps, submits, fences, resets;
static int refused_map, refused_unmap, in_flight;
static int failed_seal = -1;
static int refuse_install, install_attempts[2], install_seals[2];
static uint32_t *guest_input;

// A receipt names only the most recent completed guest transfer. In
// particular, callbacks during the next transfer must see neither address.
static void check_receipt(unsigned sequence) {
    for (unsigned i = 0; i <= 5; ++i) {
        uint64_t expected = guest_va && i && i == sequence
            ? guest_base + guest[(i - 1) & 1][16] : 0;
        assert(exec_anomalous_vesper_radeon_sdma_receipt_va(i) == expected);
    }
    assert(!exec_anomalous_vesper_radeon_sdma_receipt_va(UINT32_MAX));
}

int amdgpu_device_initialize(int fd, uint32_t *major, uint32_t *minor, amdgpu_device_handle *out) {
    assert(fd == render_fd && render && !config && !device.live);
    if (refuse()) return -1;
    *major = 3;
    *minor = 0;
    *out = &device;
    device.live = 1;
    return 0;
}

int amdgpu_query_hw_ip_info(amdgpu_device_handle dev, unsigned type, unsigned instance,
                            struct drm_amdgpu_info_hw_ip *ip) {
    assert(dev == &device && device.live && type == AMDGPU_HW_IP_DMA && !instance);
    if (refuse()) return -1;
    ip->ip_discovery_version = profile == bad_ip ? 0x060100 : 0x060101;
    ip->available_rings = profile == no_ring_zero ? 2 : 1;
    ip->ib_start_alignment = profile == bad_start_alignment ? 8192 : 256;
    ip->ib_size_alignment = profile == bad_size_alignment ? 64 : 32;
    return 0;
}

int amdgpu_cs_ctx_create(amdgpu_device_handle dev, amdgpu_context_handle *out) {
    assert(!admission_only && dev == &device && device.live && !context.live);
    if (refuse()) return -1;
    *out = &context;
    context.live = 1;
    return 0;
}

int amdgpu_bo_alloc(amdgpu_device_handle dev, struct amdgpu_bo_alloc_request *r,
                    amdgpu_bo_handle *out) {
    assert(dev == &device && device.live && arena.live && next_slot < count);
    amdgpu_bo_handle b = &slots[next_slot++];
    assert(b->stage == empty && r->alloc_size == b->size && r->phys_alignment == page);
    int vram = b == &slots[source];
    assert(r->preferred_heap == (vram ? AMDGPU_GEM_DOMAIN_VRAM : AMDGPU_GEM_DOMAIN_GTT));
    assert(r->flags == (vram ? AMDGPU_GEM_CREATE_NO_CPU_ACCESS : AMDGPU_GEM_CREATE_CPU_ACCESS_REQUIRED));
    if (refuse()) return -1;
    b->stage = allocated;
    *out = b;
    return 0;
}

int amdgpu_va_range_alloc(amdgpu_device_handle dev, enum amdgpu_gpu_va_range type, uint64_t size,
                          uint64_t align, uint64_t base, uint64_t *address, amdgpu_va_handle *out,
                          uint64_t flags) {
    assert(dev == &device && device.live && context.live && !arena.live && !next_slot);
    assert(type == amdgpu_gpu_va_range_general && !flags && size == extent && align == page);
    assert(base == (guest_va ? guest_base : 0));
    if (guest_va) {
        ++fixed_requests;
        if (refuse_fixed) return -1;
    }
    if (refuse()) return -1;
    arena.live = 1;
    *out = &arena;
    *address = arena.address;
    return 0;
}

int amdgpu_bo_va_op_raw(amdgpu_device_handle dev, amdgpu_bo_handle b, uint64_t offset,
                        uint64_t size, uint64_t address, uint64_t flags, uint32_t op) {
    check_receipt(0);
    assert(dev == &device && device.live && arena.live && context.live && !refused_unmap);
    assert(lists[0].live && lists[1].live && !in_flight);
    assert(!readback && slots[destination0].stage == allocated && slots[destination1].stage == allocated);
    assert(!offset && size == b->size && address == arena.address + b->offset);
    if (op == AMDGPU_VA_OP_MAP) {
        assert(!refused_map && cpu_maps == submits && cpu_unmaps == submits);
        if (!bound) active = submits & 1;
        assert(b == member(active, bound));
        assert(flags == (bound == 1 ? AMDGPU_VM_PAGE_WRITEABLE : AMDGPU_VM_PAGE_READABLE));
        if ((fault == map_source && bound == 0) ||
            ((fault == map_destination || fault == rollback_source) && bound == 1) ||
            ((fault == map_commands || fault == rollback_destination) && bound == 2)) {
            refused_map = 1;
            return -1;
        }
        ++maps;
        ++bound;
        return 0;
    }
    // A partial bind unwinds the acquired prefix. A submitted job can only
    // unwind after a successful fence and a clean context check.
    assert(op == AMDGPU_VA_OP_UNMAP && !flags && bound && b == member(active, bound - 1));
    assert(refused_map || (submits && submits == fences && fences == resets));
    if ((fault == unmap_commands && bound == 3) ||
        ((fault == unmap_destination || fault == rollback_destination) && bound == 2) ||
        ((fault == unmap_source || fault == rollback_source) && bound == 1)) {
        refused_unmap = 1;
        return -1;
    }
    ++unmaps;
    --bound;
    return 0;
}

int amdgpu_bo_cpu_map(amdgpu_bo_handle b, void **out) {
    assert(b != &slots[source] && !bound && !in_flight && !readback);
    if (b->size == bytes) {
        check_receipt(0);
        assert(b == member(active, 1) && b->stage == allocated);
        assert(member(active ^ 1, 1)->stage == allocated);
        assert(submits && submits == fences && fences == resets);
        assert(maps == 3 * submits && unmaps == maps && !refused_map && !refused_unmap);
        assert(cpu_maps == cpu_unmaps && cpu_maps + 1 == submits);
        assert(++cpu_attempts == submits);
        if (fault == readback_map) return -1;

        // Give even the same slot a fresh address on reuse. Its previous
        // address stays inaccessible for the rest of this isolated case.
        readback = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
        assert(readback != MAP_FAILED);
        memset(readback, submits, bytes);
        assert(!mprotect(readback, bytes, PROT_READ));
        *out = fault == null_map || fault == null_unmap ? NULL : readback;
        ++cpu_maps;
        b->stage = cpu;
        return 0;
    }
    if (b->stage == sealed) {
        assert(guest_va && guest_input && b->size == page);
        unsigned slot = b - &slots[commands0];
        assert(slot < 2 && submits == 2 + slot && resets == submits && !in_flight);
        assert(maps == unmaps && lists[0].live && lists[1].live);
        assert(++install_attempts[slot] == 1);
        check_receipt(0);
        if (refuse_install) return -1;
        // Change the caller's memory after validation and discard the probe
        // contents below. Only the private ticket snapshot can be installed.
        memset(guest_input, 0, sizeof(guest[slot]));
    } else {
        assert(b->stage == allocated);
    }
    if (refuse()) return -1;
    unsigned slot = b - &slots[commands0];
    assert(!mprotect(packet[slot], page, PROT_READ | PROT_WRITE));
    memset(packet[slot], 0xcd, page);
    *out = packet[slot];
    b->stage = cpu;
    return 0;
}

static void check_packet(unsigned slot) {
    uint64_t src = arena.address + slots[source].offset;
    uint64_t dst = arena.address + slots[destination0 + slot].offset;
    const uint32_t expected[] = {1, bytes - 1, 0, (uint32_t)src, src >> 32,
                                 (uint32_t)dst, dst >> 32, 0};
    assert(!memcmp(packet[slot], expected, sizeof(expected)));
}

int amdgpu_bo_list_create(amdgpu_device_handle dev, uint32_t count, amdgpu_bo_handle *handles,
                          uint8_t *priorities, amdgpu_bo_list_handle *out) {
    unsigned slot = lists[0].live;
    assert(dev == &device && !lists[slot].live && count == 3 && !priorities && !bound);
    for (unsigned i = 0; i < 3; ++i) {
        assert(handles[i] == member(slot, i));
        assert(handles[i]->stage == (i == 2 ? sealed : allocated));
    }
    check_packet(slot);
    if (refuse()) return -1;
    *out = &lists[slot];
    lists[slot].live = 1;
    return 0;
}

int amdgpu_bo_export(amdgpu_bo_handle b, enum amdgpu_bo_handle_type type, uint32_t *out) {
    assert(b == &slots[source] && lists[0].live && lists[1].live && !maps);
    assert(type == amdgpu_bo_handle_type_dma_buf_fd);
    if (refuse()) return -1;
    *out = export_fd;
    return 0;
}

int amdgpu_cs_submit(amdgpu_context_handle ctx, uint64_t flags, struct amdgpu_cs_request *r,
                     uint32_t count) {
    check_receipt(0);
    assert(!in_flight && bound == 3 && active == (submits & 1) && !refused_map);
    assert(maps == (submits + 1) * 3 && unmaps == submits * 3);
    assert(ctx == &context && context.live && count == 1 && !flags && !r->flags);
    assert(r->ip_type == AMDGPU_HW_IP_DMA && !r->ip_instance && !r->ring);
    assert(r->resources == &lists[active] && lists[active].live);
    assert(!r->number_of_dependencies && !r->dependencies);
    assert(!r->fence_info.handle && !r->fence_info.offset && r->number_of_ibs == 1);
    assert(!r->ibs->flags && r->ibs->size == 8);
    assert(r->ibs->ib_mc_address == arena.address + slots[commands0 + active].offset);
    if (guest_va && submits >= 2) {
        assert(install_seals[active] == 1 && slots[commands0 + active].stage == sealed);
        assert(!memcmp(packet[active], guest[active], 8 * sizeof(uint32_t)));
    }
    for (unsigned i = 0; i < 2; ++i) check_packet(i);
    in_flight = 1;
    ++submits;
    r->seq_no = 100 + submits - (fault == stale);
    return fault == submit_error ? -1 : 0;
}

int amdgpu_cs_query_fence_status(struct amdgpu_cs_fence *f, uint64_t ns, uint64_t flags,
                                 uint32_t *done) {
    check_receipt(0);
    assert(f->context == &context && f->ip_type == AMDGPU_HW_IP_DMA && !f->ip_instance && !f->ring);
    assert(f->fence == 100 + submits && ns == 250000000 && !flags);
    assert(in_flight && ++fences == submits);
    *done = fault != timeout;
    return fault == fence_error ? -1 : 0;
}

int amdgpu_cs_query_reset_state2(amdgpu_context_handle ctx, uint64_t *flags) {
    check_receipt(0);
    assert(ctx == &context && in_flight && ++resets == fences);
    *flags = fault == reset;
    if (fault == reset_error) return -1;
    if (!*flags) in_flight = 0;
    return 0;
}

int amdgpu_bo_cpu_unmap(amdgpu_bo_handle b) {
    assert(b->stage == cpu && !bound && !in_flight);
    if (b->size == bytes) {
        check_receipt(0);
        assert(readback && b == member(active, 1) && cpu_maps == submits);
        assert(member(active ^ 1, 1)->stage == allocated);
        assert(++cpu_unmaps == cpu_maps);
        if (fault != null_map && fault != null_unmap) assert(!memcmp(pixels, readback, bytes));
        // Revoke before returning, including when the result is lost.
        assert(!mprotect(readback, bytes, PROT_NONE));
        assert(!madvise(readback, bytes, MADV_DONTNEED));
        readback = NULL;
        b->stage = allocated;
        if (fault == readback_unmap || fault == null_unmap) return -1;
    } else {
        unsigned slot = b - &slots[commands0];
        if (install_attempts[slot]) {
            assert(guest_input && ++install_seals[slot] == 1);
            assert(!memcmp(packet[slot], guest[slot], 8 * sizeof(uint32_t)));
            // The mapping records following the IB are never instructions.
            for (unsigned i = 8; i < 20; ++i) assert(packet[slot][i] == 0xcdcdcdcd);
            check_receipt(0);
        }
        assert(!mprotect(packet[slot], page, PROT_READ));
        b->stage = sealed;
        // The CPU mapping has ended, but its acknowledgement was lost.
        // A second attempt would fail the stage assertion above.
        if (failed_seal >= 0 && b == &slots[commands0] + failed_seal) return -1;
    }
    return 0;
}

int amdgpu_va_range_free(amdgpu_va_handle range) {
    assert(range == &arena && arena.live && !bound && !in_flight);
    arena.live = 0;
    return 0;
}

int amdgpu_bo_free(amdgpu_bo_handle b) {
    assert(!bound && (b->stage == allocated || b->stage == sealed));
    b->stage = empty;
    return 0;
}

int amdgpu_bo_list_destroy(amdgpu_bo_list_handle l) {
    assert((l == &lists[0] || l == &lists[1]) && l->live && !bound);
    l->live = 0;
    return fault == release_error ? -1 : 0;
}

int amdgpu_cs_ctx_free(amdgpu_context_handle ctx) {
    assert(ctx == &context && context.live && !bound);
    context.live = 0;
    return 0;
}

int amdgpu_device_deinitialize(amdgpu_device_handle dev) {
    assert(dev == &device && device.live && !lists[0].live && !lists[1].live && !context.live);
    device.live = 0;
    return profile == lost_device ? -1 : 0;
}

static void check_released(void) {
    assert(!device.live && !context.live && !render && !config && !arena.live);
    assert(!readback && cpu_maps == cpu_unmaps);
    assert(!lists[0].live && !lists[1].live && !bound && maps == unmaps);
    for (int i = 0; i < count; ++i) assert(slots[i].stage == empty);
}

// Probe and startup share the same board decision. A refusal must occur
// before context creation, even if a later cleanup could hide the attempt.
static void check_admission(enum profile_fault issue) {
    profile = issue;
    admission_only = 1;
    int eligible = issue == reference && !fail_at;
    int incompatible = issue == missing_subsystem || issue == other_subsystem || issue == bad_ip ||
                       issue == no_ring_zero || issue == bad_start_alignment || issue == bad_size_alignment;
    int probe_only = eligible || issue == lost_device || issue == lost_render;
    for (int mode = 0; mode < (probe_only ? 1 : 3); ++mode) {
        probing = mode == 0;
        acquisition = snapshots = 0;
        if (probing) {
            assert(exec_anomalous_vesper_radeon_sdma_probe(node) == (eligible ? 1 : incompatible ? 0 : -1));
        } else if (mode == 1) {
            assert(exec_anomalous_vesper_radeon_sdma_open(node, bytes) == -1);
        } else {
            assert(exec_anomalous_vesper_radeon_sdma_open_va(node, bytes) == -1);
        }
        assert(snapshots == 1);
        if (issue == changed_header || issue == short_first || issue == short_second || issue == lost_config)
            assert(!acquisition);
        else
            assert(acquisition == (fail_at ? fail_at : 2));
        assert(!fixed_requests && !next_slot && !maps && !cpu_attempts && !submits);
        check_released();
    }
    admission_only = probing = 0;
    profile = reference;
}

static void check_discovery(void) {
    check_admission(reference);
    check_admission(missing_subsystem);
    check_admission(other_subsystem);
    const unsigned offsets[] = {0, 1, 2, 3, 11};
    for (unsigned i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        changed_word = offsets[i];
        check_admission(changed_header);
    }
    check_admission(short_first);
    check_admission(short_second);
    check_admission(lost_config);
    check_admission(bad_ip);
    check_admission(no_ring_zero);
    check_admission(bad_start_alignment);
    check_admission(bad_size_alignment);
    for (fail_at = 1; fail_at <= 2; ++fail_at) check_admission(reference);
    fail_at = 0;
    check_admission(reference);

    // A failed release may retire the process. Isolate it from other cases.
    for (int i = 0; i < 4; ++i) {
        pid_t pid = fork();
        assert(pid >= 0);
        if (!pid) {
            reject_before_release = i >= 2;
            check_admission((i & 1) ? lost_render : lost_device);
            _exit(0);
        }
        int status;
        assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status));
    }
}

// Closing again must not retry an uncertain release or free any part
// of the reservation. Only process exit can retire the renderer now.
static void check_retained(void) {
    exec_anomalous_vesper_radeon_sdma_close();
    assert(render && device.live && context.live && arena.live);
    assert(lists[0].live && lists[1].live && slots[source].stage == allocated);
    for (unsigned i = 0; i < 2; ++i) {
        assert(slots[destination0 + i].stage == allocated && slots[commands0 + i].stage == sealed);
    }
    assert(exec_anomalous_vesper_radeon_sdma_open(node, bytes) == -1);
    assert(exec_anomalous_vesper_radeon_sdma_open_va(node, bytes) == -1);
}

// Change one word between the actual Ny producer and the adapter at a
// time. No corrupted descriptor or command may reach BO allocation.
static int corrupt = -1;
extern int64_t __real_exec_anomalous_vesper_radeon_sdma_emit(int64_t, int64_t);

int64_t __wrap_exec_anomalous_vesper_radeon_sdma_emit(int64_t index, int64_t value) {
    return __real_exec_anomalous_vesper_radeon_sdma_emit(index, value ^ (index == corrupt));
}

static void check_bad_range(uint64_t address) {
    arena.address = address;
    next_slot = 0;
    assert(exec_anomalous_vesper_radeon_sdma_open(node, bytes) == -1);
    assert(!next_slot && !maps && !submits);
    check_released();
}

// Refuse each acquisition in order, from device discovery through DMA-BUF export.
static void check_open(void) {
    const uint64_t limit = UINT64_C(1) << 48;
    check_bad_range(0);
    check_bad_range(1);
    check_bad_range(limit - extent + page); // Only the final guard would overflow.
    check_bad_range(limit);
    check_bad_range(UINT64_MAX - page + 1);
    for (corrupt = 0; corrupt < 36; ++corrupt) check_bad_range(limit - extent);
    corrupt = -1;
    arena.address = limit - extent;
    for (fail_at = 1; ; ++fail_at) {
        next_slot = acquisition = 0;
        int fd = exec_anomalous_vesper_radeon_sdma_open(node, bytes);
        if (fd == export_fd) {
            assert(acquisition + 1 == fail_at);
            exec_anomalous_vesper_radeon_sdma_close();
            check_released();
            break;
        }
        assert(fd == -1 && acquisition == fail_at && !submits);
        check_released();
    }
}

static const uint32_t logical[2][8] = {
    {1, bytes - 1, 0, 0x10000000, 0, 0x20000000, 0, 0},
    {1, bytes - 1, 0, 0x10000000, 0, 0x20400000, 0, 0},
};

static void check_pixels(unsigned value) {
    for (size_t i = 0; i < bytes / 4; ++i) assert(pixels[i] == value * 0x01010101u);
    assert(!readback && cpu_maps == value && cpu_unmaps == value);
}

static int prepare_guest(unsigned sequence) {
    unsigned slot = (sequence - 1) & 1;
    uint32_t words[20];
    memcpy(words, guest[slot], sizeof(words));
    guest_input = words;
    int accepted = exec_anomalous_vesper_radeon_sdma_prepare_va(sequence, slot, words);
    guest_input = NULL;
    memset(words, 0, sizeof(words));
    check_receipt(0);
    assert(!bound && maps == unmaps && maps == 3 * submits);
    return accepted;
}

static void check_ticket_va(unsigned sequence) {
    unsigned slot = (sequence - 1) & 1;
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(sequence, slot, logical[slot]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(0, slot, guest[slot]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(sequence, slot, NULL));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(sequence + 2, slot, guest[slot]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(UINT32_MAX, slot, guest[slot]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(sequence, slot ^ 1, guest[slot ^ 1]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(sequence, UINT32_MAX, guest[slot]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(sequence, slot, guest[slot ^ 1]));
    if (sequence > 2)
        assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(sequence - 2, slot, guest[slot]));
    for (unsigned i = 0; i < 20; ++i) {
        uint32_t words[20];
        memcpy(words, guest[slot], sizeof(words));
        words[i] ^= 1;
        assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(sequence, slot, words));
    }
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    assert(submits == sequence + 1 && prepare_guest(sequence));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(sequence, slot, guest[slot]));
    assert(install_attempts[slot] == 1 && install_seals[slot] == 1);
    // Losing the current ticket to a malformed copy must not resurrect
    // the previous receipt. A replacement ticket reuses the sealed page.
    if (sequence == 2) {
        assert(!exec_anomalous_vesper_radeon_sdma_copy(NULL, bytes));
        check_receipt(0);
        assert(prepare_guest(sequence));
        assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes - 4));
        check_receipt(0);
        assert(prepare_guest(sequence));
    }
}

static void check_ticket(unsigned sequence) {
    if (guest_va) {
        check_ticket_va(sequence);
        return;
    }
    unsigned slot = (sequence - 1) & 1;
    uint32_t words[8];
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(sequence, slot, guest[slot]));
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(0, slot, logical[slot]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(sequence, slot, NULL));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(sequence + 2, slot, logical[slot]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(sequence, slot ^ 1, logical[slot ^ 1]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(sequence, UINT32_MAX, logical[slot]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(sequence, slot, logical[slot ^ 1]));
    for (unsigned i = 0; i < 8; ++i) {
        memcpy(words, logical[slot], sizeof(words));
        words[i] ^= 1;
        assert(!exec_anomalous_vesper_radeon_sdma_prepare(sequence, slot, words));
    }
    memcpy(words, logical[slot], sizeof(words));
    words[1] = page - 1;
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(sequence, slot, words));
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    assert(submits == sequence + 1);
    memcpy(words, logical[slot], sizeof(words));
    assert(exec_anomalous_vesper_radeon_sdma_prepare(sequence, slot, words));
    memset(words, 0, sizeof(words));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(sequence, slot, logical[slot]));
    assert(!bound && maps == 3 * submits && unmaps == maps);
}

static void check_open_ready(void) {
    int fd = guest_va ? exec_anomalous_vesper_radeon_sdma_open_va(node, bytes)
                      : exec_anomalous_vesper_radeon_sdma_open(node, bytes);
    assert(fd == export_fd);
    check_receipt(0);
    assert(!exec_anomalous_vesper_radeon_sdma_copy(NULL, bytes));
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes - 4));
    assert(!cpu_attempts && !readback);
}

static void check_startup(void) {
    check_open_ready();
    for (unsigned i = 0; i < 2; ++i) {
        assert(!exec_anomalous_vesper_radeon_sdma_prepare(1, 0, logical[0]));
        assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(1, 0, guest[0]));
        assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
        check_pixels(i + 1);
        check_receipt(0);
        assert(!install_attempts[0] && !install_attempts[1]);
    }
}

static void check_copy(enum fault failure) {
    check_startup();
    check_ticket(1);
    assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    check_pixels(3);
    check_receipt(1);
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(1, 0, logical[0]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(1, 0, guest[0]));
    check_ticket(2);
    // A probe cannot take over the active renderer or invalidate its ticket.
    assert(exec_anomalous_vesper_radeon_sdma_probe(node) == -1);
    assert(render && device.live && context.live && !exec_anomalous_vesper_radeon_sdma_stopping());
    fault = failure;
    int complete = fault == good || fault == release_error;
    assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes) == complete);
    check_pixels(complete ? 4 : 3);
    assert(cpu_attempts == cpu_maps);
    check_receipt(complete ? 2 : 0);
    int bind_failure = fault >= map_source && fault <= rollback_destination;
    int revoke_failure = fault >= rollback_source && fault <= unmap_source;
    assert(refused_map == bind_failure && refused_unmap == revoke_failure);
    assert(submits == (bind_failure ? 3u : 4u));
    assert(fences == (fault == submit_error || fault == stale ? 3u : submits));
    assert(resets == (fault == timeout || fault == fence_error ? 3u : fences));
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(1, 0, logical[0]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(2, 1, logical[1]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(2, 1, guest[1]));
    if (complete || (bind_failure && !revoke_failure)) {
        assert(!bound && maps == unmaps);
    } else {
        assert(bound && bound == maps - unmaps);
    }
    if (complete) {
        check_ticket(3);
        assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
        check_pixels(5);
        check_receipt(3);
        if (guest_va) {
            check_ticket(4);
            assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
            check_pixels(6);
            check_receipt(4);
        }
    }
    exec_anomalous_vesper_radeon_sdma_close();
    check_receipt(0);
    if (complete || (bind_failure && !revoke_failure)) {
        check_released();
    } else {
        assert(bound);
        check_retained();
    }
    assert(exec_anomalous_vesper_radeon_sdma_stopping() == (fault == release_error));
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    if (fault == release_error) assert(exec_anomalous_vesper_radeon_sdma_open(node, bytes) == -1);
}

static void check_failed_seal(int slot) {
    failed_seal = slot;
    assert(exec_anomalous_vesper_radeon_sdma_open(node, bytes) == -1);
    assert(slots[commands0 + slot].stage == sealed);
    assert(!maps && !submits && !lists[0].live && !lists[1].live);
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    exec_anomalous_vesper_radeon_sdma_close();
    assert(arena.live && device.live && context.live && render);
    assert(exec_anomalous_vesper_radeon_sdma_open(node, bytes) == -1);
}

static void check_fixed_open(void) {
    refuse_fixed = 1;
    assert(exec_anomalous_vesper_radeon_sdma_open_va(node, bytes) == -1);
    assert(fixed_requests == 1 && !next_slot && !maps && !submits);
    check_released();
    refuse_fixed = 0;
    arena.address = guest_base + page; // Aligned, otherwise usable, but relocated.
    assert(exec_anomalous_vesper_radeon_sdma_open_va(node, bytes) == -1);
    assert(fixed_requests == 2 && !next_slot && !maps && !submits);
    check_released();
    // Even a coincidental match of the host arena and every packet word
    // does not authorize the VA protocol on a logical renderer.
    arena.address = guest_base;
    guest_va = 0;
    check_startup();
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(1, 0, guest[0]));
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    check_receipt(0);
    exec_anomalous_vesper_radeon_sdma_close();
    check_released();
}

static void check_install_failure(int slot, int lost_unmap) {
    check_startup();
    if (slot) {
        assert(prepare_guest(1));
        assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
        check_pixels(3);
        check_receipt(1);
    }
    if (lost_unmap) failed_seal = slot;
    else refuse_install = 1;
    assert(!prepare_guest(slot + 1));
    assert(install_attempts[slot] == 1 && install_seals[slot] == lost_unmap);
    assert(slots[commands0 + slot].stage == sealed);
    assert(!prepare_guest(slot + 1));
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    assert(submits == 2u + slot && maps == 3 * submits && unmaps == maps);
    check_pixels(submits);
    check_receipt(0);
    exec_anomalous_vesper_radeon_sdma_close();
    exec_anomalous_vesper_radeon_sdma_close();
    if (lost_unmap) check_retained();
    else check_released();
    check_receipt(0);
}

// Fail at each startup probe and each guest slot. A failed CPU map
// leaves staging intact. A lost unmap result leaves new bytes in private
// staging but never yields a successful copy or a receipt.
static void check_readback_failure(enum fault failure, unsigned transfer) {
    check_open_ready();
    for (unsigned i = 1; i <= transfer; ++i) {
        if (i > 2) check_ticket(i - 2);
        if (i == transfer) fault = failure;
        assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes) == (i < transfer));
        if (fault == null_map || fault == null_unmap) {
            // A successful mapping still owes a release even with no address.
            assert(!readback && cpu_maps == i && cpu_unmaps == i);
            for (size_t j = 0; j < bytes / 4; ++j) assert(pixels[j] == (i - 1) * 0x01010101u);
        } else {
            check_pixels(i - (fault == readback_map));
        }
        check_receipt(i > 2 && i < transfer ? i - 2 : 0);
    }
    assert(cpu_attempts == transfer && submits == transfer);
    assert(!bound && maps == 3 * submits && unmaps == maps);
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    unsigned sequence = transfer > 2 ? transfer - 2 : 1;
    unsigned slot = (sequence - 1) & 1;
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(sequence, slot, logical[slot]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare_va(sequence, slot, guest[slot]));
    exec_anomalous_vesper_radeon_sdma_close();
    if (failure == readback_unmap || failure == null_unmap) check_retained();
    else check_released();
    check_receipt(0);
}

static int check_profile(int va, unsigned transfer) {
    // A pending fence or failed teardown deliberately poisons the renderer.
    // Start the next case with a fresh copy of the production static state.
    const char *names[] = {"install map first", "install map second", "seal first", "seal second",
                           "open", "success", "submit error", "stale fence", "timeout",
                           "fence error", "reset error", "reset", "map source", "map destination",
                           "map commands", "rollback source", "rollback destination", "unmap commands",
                           "unmap destination", "unmap source", "teardown error",
                           "CPU map", "CPU unmap", "null CPU address", "null address release"};
    int first = transfer ? readback_map : (va ? -5 : -3);
    int last = transfer ? null_unmap : release_error;
    for (int i = first; i <= last; ++i) {
        pid_t pid = fork();
        assert(pid >= 0);
        if (!pid) {
            guest_va = va;
            if (va) arena.address = guest_base;
            if (va && i < -1) check_install_failure((i + 5) & 1, i >= -3);
            else if (i < -1) check_failed_seal(i + 3);
            else if (va && i < 0) check_fixed_open();
            else if (i < 0) check_open();
            else if (transfer) check_readback_failure(i, transfer);
            else check_copy(i);
            _exit(0);
        }
        int status;
        assert(waitpid(pid, &status, 0) == pid);
        if (!WIFEXITED(status) || WEXITSTATUS(status)) {
            fprintf(stderr, "SDM%d fixture %s failed (transfer %u, wait status %d)\n",
                    va + 1, names[i + 5], transfer, status);
            return 1;
        }
    }
    return 0;
}

// Test the adapter independently of the Ny producer. Only this simulated
// executable can issue an incomplete or reordered sequence and claim success.
extern int32_t __real___ny_entry(void);
extern int64_t exec_anomalous_vesper_radeon_sdma_operate(int64_t, int64_t);
static unsigned interrupt_at;
static enum alteration { truncate_steps, change_slot, change_action } alteration;

int32_t __wrap___ny_entry(void) {
    if (!interrupt_at) return __real___ny_entry();
    for (unsigned i = 1; i < interrupt_at; ++i)
        assert(exec_anomalous_vesper_radeon_sdma_operate(i, 0) == 1);
    if (alteration != truncate_steps) {
        int64_t action = alteration == change_action ? interrupt_at - 1 : interrupt_at;
        assert(!exec_anomalous_vesper_radeon_sdma_operate(action, alteration == change_slot));
        // Correcting the next operation cannot revive a malformed transaction.
        assert(!exec_anomalous_vesper_radeon_sdma_operate(interrupt_at, 0));
    }
    return 0;
}

static void check_protocol(unsigned step, enum alteration change) {
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        guest_va = 1;
        arena.address = guest_base;
        check_startup();
        check_ticket(1);
        interrupt_at = step;
        alteration = change;
        assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
        assert(!exec_anomalous_vesper_radeon_sdma_operate(1, 0));
        check_receipt(0);
        assert(submits == 2u + (step > 4));
        assert(cpu_maps == 2u + (step > 10) && cpu_unmaps == 2u + (step > 12));
        assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
        unsigned gpu_held = bound, released = cpu_unmaps;
        uint8_t *cpu_held = readback;
        exec_anomalous_vesper_radeon_sdma_close();
        if (gpu_held || cpu_held) {
            assert(arena.live && context.live && device.live);
            assert(bound == gpu_held && readback == cpu_held && cpu_unmaps == released);
        } else {
            check_released();
        }
        _exit(0);
    }
    int status;
    assert(waitpid(pid, &status, 0) == pid);
    if (!WIFEXITED(status) || WEXITSTATUS(status)) {
        fprintf(stderr, "SDMA protocol fixture failed at step %u, change %d\n", step, change);
        abort();
    }
}

int main(void) {
    check_discovery();
    for (unsigned step = 1; step <= 13; ++step) {
        if (step <= 12) check_protocol(step, truncate_steps);
        check_protocol(step, change_action);
        check_protocol(step, change_slot);
    }
    for (unsigned transfer = 0; transfer <= 4; ++transfer) {
        if (check_profile(0, transfer) || check_profile(1, transfer)) return 1;
    }
    return 0;
}
