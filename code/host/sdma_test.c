/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Link in place of libdrm. The adapter, headers, and Ny policy are real.
 * Each resource moves up one stage per acquisition and down one per release.
 */
#define _GNU_SOURCE
#include "sdma.h"
#include <amdgpu.h>
#include <amdgpu_drm.h>
#include <xf86drm.h>
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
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

int __wrap_open(const char *path, int flags, ...) {
    if (!strcmp(path, node)) {
        assert(!render && flags == (O_RDWR | O_CLOEXEC | O_NOFOLLOW));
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
    const uint32_t words[16] = {0x15861002, 2, 0x038000d1, 0, [11] = 0x8d01103c};
    assert(config && fd == config_fd && count == sizeof(words) && !offset);
    memcpy(out, words, count);
    ++reads;
    return count;
}

int __wrap_close(int fd) {
    if (fd == config_fd) {
        assert(config && reads == 2);
        config = reads = 0;
    } else {
        assert(fd == render_fd && render && !config);
        render = 0;
    }
    return 0;
}

int drmGetNodeTypeFromFd(int fd) { assert(fd == render_fd); return DRM_NODE_RENDER; }
drmVersionPtr drmGetVersion(int fd) { assert(fd == render_fd); return &version; }
void drmFreeVersion(drmVersionPtr v) { assert(v == &version); }

static struct amdgpu_device { int live; } device;
static struct amdgpu_context { int live; } context;
static struct amdgpu_bo_list { int live; } list;
enum stage { empty, allocated, reserved, mapped, cpu };
enum slot { source, destination, commands };
static struct amdgpu_bo {
    enum stage stage;
    uint64_t address, size;
    struct amdgpu_va { struct amdgpu_bo *owner; } range;
} slots[] = {
    [source]      = {.address = 0x100001000, .size = bytes},
    // The second destination crosses a 32-bit boundary.
    [destination] = {.address = 0x2fff00000, .size = 2 * bytes},
    [commands]    = {.address = 0x400003000, .size = 2 * page},
};
static int next_slot, acquisition, fail_at;
static int refuse(void) { return ++acquisition == fail_at; }
static uint8_t *readback;
static _Alignas(page) uint32_t packet[2][page / 4];
static uint32_t pixels[bytes / 4];
static enum fault { good, submit_error, stale, timeout, fence_error, reset_error, reset,
                    release_error } fault;
static unsigned maps, submits, fences, resets;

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
    ip->ip_discovery_version = 0x060101;
    ip->available_rings = 1;
    ip->ib_start_alignment = 256;
    ip->ib_size_alignment = 32;
    return 0;
}

int amdgpu_cs_ctx_create(amdgpu_device_handle dev, amdgpu_context_handle *out) {
    assert(dev == &device && device.live && !context.live);
    if (refuse()) return -1;
    *out = &context;
    context.live = 1;
    return 0;
}

int amdgpu_bo_alloc(amdgpu_device_handle dev, struct amdgpu_bo_alloc_request *r,
                    amdgpu_bo_handle *out) {
    assert(dev == &device && device.live && next_slot <= commands);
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
    amdgpu_bo_handle b = &slots[next_slot - 1];
    assert(dev == &device && type == amdgpu_gpu_va_range_general && !base && !flags);
    assert(b->stage == allocated && size == b->size && align == page);
    if (refuse()) return -1;
    b->stage = reserved;
    b->range.owner = b;
    *out = &b->range;
    *address = b->address;
    return 0;
}

int amdgpu_bo_va_op_raw(amdgpu_device_handle dev, amdgpu_bo_handle b, uint64_t offset,
                        uint64_t size, uint64_t address, uint64_t flags, uint32_t op) {
    assert(dev == &device && device.live && !offset && size == b->size && address == b->address);
    if (op == AMDGPU_VA_OP_MAP) {
        assert(b->stage == reserved);
        ++maps;
        assert(flags == (b == &slots[destination] ? AMDGPU_VM_PAGE_WRITEABLE : AMDGPU_VM_PAGE_READABLE));
        if (refuse()) return -1;
        b->stage = mapped;
    } else {
        assert(op == AMDGPU_VA_OP_UNMAP && b->stage == mapped && !flags);
        b->stage = reserved;
    }
    return 0;
}

int amdgpu_bo_cpu_map(amdgpu_bo_handle b, void **out) {
    assert(b->stage == mapped && b != &slots[source]);
    if (refuse()) return -1;
    if (b == &slots[destination]) {
        // Any premature destination read, even one discarded later, faults the test.
        readback = mmap(NULL, 2 * bytes, PROT_NONE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
        assert(readback != MAP_FAILED);
        *out = readback;
    } else {
        assert(!mprotect(packet, sizeof(packet), PROT_READ | PROT_WRITE));
        memset(packet, 0xcd, sizeof(packet));
        *out = packet;
    }
    b->stage = cpu;
    return 0;
}

int amdgpu_bo_list_create(amdgpu_device_handle dev, uint32_t count, amdgpu_bo_handle *handles,
                          uint8_t *priorities, amdgpu_bo_list_handle *out) {
    assert(dev == &device && !list.live && count == 3 && !priorities);
    for (int i = 0; i < 3; ++i) {
        assert(handles[i] == &slots[i] && slots[i].stage == (i == destination ? cpu : mapped));
    }
    if (refuse()) return -1;
    *out = &list;
    list.live = 1;
    return 0;
}

int amdgpu_bo_export(amdgpu_bo_handle b, enum amdgpu_bo_handle_type type, uint32_t *out) {
    assert(b == &slots[source] && list.live && type == amdgpu_bo_handle_type_dma_buf_fd);
    if (refuse()) return -1;
    *out = export_fd;
    return 0;
}

int amdgpu_cs_submit(amdgpu_context_handle ctx, uint64_t flags, struct amdgpu_cs_request *r,
                     uint32_t count) {
    const uint32_t expected[2][8] = {
        {1, bytes - 1, 0, 0x1000, 1, 0xfff00000, 2, 0},
        {1, bytes - 1, 0, 0x1000, 1, 0x00200000, 3, 0},
    };
    unsigned slot = submits & 1;
    assert(ctx == &context && context.live && count == 1 && !flags && !r->flags);
    assert(r->ip_type == AMDGPU_HW_IP_DMA && !r->ip_instance && !r->ring);
    assert(r->resources == &list && list.live && !r->number_of_dependencies && !r->dependencies);
    assert(!r->fence_info.handle && !r->fence_info.offset && r->number_of_ibs == 1);
    assert(!r->ibs->flags && r->ibs->size == 8);
    assert(r->ibs->ib_mc_address == slots[commands].address + slot * page);
    for (int i = 0; i < 2; ++i)
        assert(!memcmp(packet[i], expected[i], sizeof(expected[i])));
    ++submits;
    r->seq_no = 100 + submits - (fault == stale);
    return fault == submit_error ? -1 : 0;
}

int amdgpu_cs_query_fence_status(struct amdgpu_cs_fence *f, uint64_t ns, uint64_t flags,
                                 uint32_t *done) {
    assert(f->context == &context && f->ip_type == AMDGPU_HW_IP_DMA && !f->ip_instance && !f->ring);
    assert(f->fence == 100 + submits && ns == 250000000 && !flags);
    assert(++fences == submits);
    *done = fault != timeout;
    return fault == fence_error ? -1 : 0;
}

int amdgpu_cs_query_reset_state2(amdgpu_context_handle ctx, uint64_t *flags) {
    assert(ctx == &context && ++resets == fences);
    *flags = fault == reset;
    if (fault == reset_error) return -1;
    if (!*flags) {
        // Only the current slot becomes readable, and only after the fence
        // and reset check. Reading the previous slot faults the fixture.
        uint8_t *current = readback + ((submits - 1) & 1) * bytes;
        assert(!mprotect(current, bytes, PROT_READ | PROT_WRITE));
        memset(current, submits, bytes);
        assert(!mprotect(current, bytes, PROT_READ));
    }
    return 0;
}

int amdgpu_bo_cpu_unmap(amdgpu_bo_handle b) {
    assert(b->stage == cpu);
    if (b == &slots[destination]) assert(!munmap(readback, 2 * bytes));
    else assert(!mprotect(packet, sizeof(packet), PROT_READ));
    b->stage = mapped;
    return 0;
}

int amdgpu_va_range_free(amdgpu_va_handle range) {
    assert(range->owner->stage == reserved);
    range->owner->stage = allocated;
    return 0;
}

int amdgpu_bo_free(amdgpu_bo_handle b) {
    assert(b->stage == allocated);
    b->stage = empty;
    return 0;
}

int amdgpu_bo_list_destroy(amdgpu_bo_list_handle l) {
    assert(l == &list && list.live);
    list.live = 0;
    return fault == release_error ? -1 : 0;
}

int amdgpu_cs_ctx_free(amdgpu_context_handle ctx) {
    assert(ctx == &context && context.live);
    context.live = 0;
    return 0;
}

int amdgpu_device_deinitialize(amdgpu_device_handle dev) {
    assert(dev == &device && device.live && !list.live && !context.live);
    device.live = 0;
    return 0;
}

static void check_released(void) {
    assert(!device.live && !context.live && !list.live && !render && !config);
    for (int i = 0; i < 3; ++i) assert(slots[i].stage == empty);
}

static void check_bad_range(enum slot slot, uint64_t address) {
    uint64_t saved = slots[slot].address;
    slots[slot].address = address;
    next_slot = 0;
    assert(exec_anomalous_vesper_radeon_sdma_open(node, bytes) == -1);
    assert(!maps && !submits);
    check_released();
    slots[slot].address = saved;
}

// Refuse each acquisition in order, from device discovery through DMA-BUF export.
static void check_open(void) {
    // Cross-slot aliases that independent per-packet checks would miss.
    check_bad_range(commands, slots[destination].address - page);
    check_bad_range(commands, slots[destination].address + 2 * bytes - page);
    check_bad_range(destination, slots[source].address - 2 * bytes + page);
    check_bad_range(source, slots[commands].address + page);
    check_bad_range(source, 0);
    check_bad_range(source, slots[source].address + 1);
    check_bad_range(destination, (UINT64_C(1) << 48) - bytes);
    check_bad_range(commands, UINT64_MAX - page + 1);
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
    assert(!mprotect(readback, 2 * bytes, PROT_NONE));
}

static void check_ticket(unsigned sequence) {
    unsigned slot = (sequence - 1) & 1;
    uint32_t words[8];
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
}

static void check_copy(enum fault failure) {
    assert(exec_anomalous_vesper_radeon_sdma_open(node, bytes) == export_fd);
    assert(!exec_anomalous_vesper_radeon_sdma_copy(NULL, bytes));
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes - 4));
    for (unsigned i = 0; i < 2; ++i) {
        assert(!exec_anomalous_vesper_radeon_sdma_prepare(1, 0, logical[0]));
        assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
        check_pixels(i + 1);
    }
    check_ticket(1);
    assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    check_pixels(3);
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(1, 0, logical[0]));
    check_ticket(2);
    fault = failure;
    int complete = fault == good || fault == release_error;
    assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes) == complete);
    check_pixels(complete ? 4 : 3);
    assert(fences == (fault == submit_error || fault == stale ? 3u : 4u));
    assert(resets == (complete || fault == reset_error || fault == reset ? 4u : 3u));
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(1, 0, logical[0]));
    assert(!exec_anomalous_vesper_radeon_sdma_prepare(2, 1, logical[1]));
    assert(submits == 4);
    if (complete) {
        check_ticket(3);
        assert(exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
        check_pixels(5);
    }
    exec_anomalous_vesper_radeon_sdma_close();
    if (complete) check_released();
    else {
        // An uncertain submission stays pinned until process exit.
        assert(render && device.live && context.live && list.live);
        assert(slots[source].stage == mapped && slots[destination].stage == cpu && slots[commands].stage == mapped);
    }
    assert(exec_anomalous_vesper_radeon_sdma_stopping() == (fault == release_error));
    assert(!exec_anomalous_vesper_radeon_sdma_copy(pixels, bytes));
    if (fault != good) assert(exec_anomalous_vesper_radeon_sdma_open(node, bytes) == -1);
}

int main(void) {
    // A pending fence or failed teardown deliberately poisons the renderer.
    // Start the next case with a fresh copy of the production static state.
    const char *names[] = {"open", "success", "submit error", "stale fence", "timeout",
                           "fence error", "reset error", "reset", "teardown error"};
    for (int i = -1; i <= release_error; ++i) {
        pid_t pid = fork();
        assert(pid >= 0);
        if (!pid) {
            if (i < 0) check_open();
            else check_copy(i);
            _exit(0);
        }
        int status;
        assert(waitpid(pid, &status, 0) == pid);
        if (!WIFEXITED(status) || WEXITSTATUS(status)) {
            fprintf(stderr, "SDMA fixture %s failed (wait status %d)\n", names[i + 1], status);
            return 1;
        }
    }
    return 0;
}
