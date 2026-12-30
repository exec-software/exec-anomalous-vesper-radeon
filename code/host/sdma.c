/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Single-owner Linux adapter for the freestanding Vesper packet and transfer policy.
 * Linux owns the GPU VM, scheduling and reset. In guest VA mode the
 * adapter reserves one exact range and checks each unrelocated packet
 * and all three mappings against its own independently verified plan.
 */
#define _GNU_SOURCE
#include "sdma.h"
#include <amdgpu.h>
#include <amdgpu_drm.h>
#include <xf86drm.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

enum {
    page = 4096, packet_words = 8, slot_count = 2, frame_size = 1024 * 768 * 4,
    buffers = 1 + 2 * slot_count, descriptor_words = 4 * buffers,
    plan_words = descriptor_words + packet_words * slot_count,
    arena_size = (1 + slot_count) * frame_size + (slot_count + buffers + 1) * page,
};
static const uint64_t guest_base = UINT64_C(0x200000000);
struct allocation {
    amdgpu_bo_handle bo;
    uint64_t address, permissions;
    uint32_t bytes;
};
struct readback {
    struct allocation destination, commands;
    amdgpu_bo_list_handle resources;
    uint32_t frozen[packet_words];
    int guest_sealed;
};

static struct {
    int fd, ready, guest_va;
    enum { idle, submitting, revoking } pending;
    amdgpu_device_handle gpu;
    amdgpu_context_handle context;
    amdgpu_va_handle arena;
    struct allocation source;
    struct readback slots[slot_count];
    uint64_t last, copies, receipt;
    int64_t input[15];
    uint32_t plan[plan_words], ticket;
    unsigned emitted, expected;
    int building;
    struct transfer *transfer;
} sdma = { .fd = -1 };

static volatile sig_atomic_t stopping;
static void sdma_stop(int signum) {
    (void)signum;
    stopping = 1;
}

int exec_anomalous_vesper_radeon_sdma_stopping(void) {
    return stopping;
}

extern int32_t __ny_entry(void);

int64_t exec_anomalous_vesper_radeon_sdma_input(int64_t index) {
    if (!sdma.building || index < 0 || index >= 15) return -1;
    return sdma.input[index];
}

int64_t exec_anomalous_vesper_radeon_sdma_emit(int64_t index, int64_t value) {
    if (!sdma.building || index != sdma.emitted || index >= sdma.expected || index >= plan_words ||
        value < 0 || value > UINT32_MAX) {
        sdma.building = 0;
        return 0;
    }
    sdma.plan[sdma.emitted++] = (uint32_t)value;
    return 1;
}

static int32_t sdma_evaluate(unsigned expected_words) {
    sdma.emitted = 0;
    sdma.expected = expected_words;
    sdma.building = 1;
    int32_t result = __ny_entry();
    int valid = sdma.building && sdma.emitted == expected_words;
    sdma.building = 0;
    return valid ? result : -1;
}

static int sdma_policy(unsigned expected_words) {
    return sdma_evaluate(expected_words) == 0;
}

static int sdma_profile_failed(const char *reason) {
    fprintf(stderr, "Vesper SDMA profile failed reason=%s\n", reason);
    return -1;
}

static int sdma_profile_refused(const char *reason) {
    fprintf(stderr, "Vesper SDMA profile refused reason=%s\n", reason);
    return 0;
}

static int sdma_profile(void) {
    struct stat info;
    if (fstat(sdma.fd, &info) || !S_ISCHR(info.st_mode) ||
        drmGetNodeTypeFromFd(sdma.fd) != DRM_NODE_RENDER) return sdma_profile_failed("render_node");
    drmVersionPtr version = drmGetVersion(sdma.fd);
    if (!version) return sdma_profile_failed("driver_query");
    int driver = version->name && !strcmp(version->name, "amdgpu");
    drmFreeVersion(version);
    if (!driver) return sdma_profile_failed("driver");
    // Bind the observation to the opened render node, independent of bus
    // numbering. Compare only the five words consumed by the Ny classifier.
    char path[96];
    int len = snprintf(path, sizeof(path), "/sys/dev/char/%u:%u/device/config",
                       major(info.st_rdev), minor(info.st_rdev));
    if (len < 0 || (size_t)len >= sizeof(path)) return sdma_profile_failed("pci_path");
    int config = open(path, O_RDONLY | O_CLOEXEC);
    if (config < 0) return sdma_profile_failed("pci_open");
    uint32_t a[16], b[16];
    int valid = pread(config, a, sizeof(a), 0) == sizeof(a) &&
                pread(config, b, sizeof(b), 0) == sizeof(b);
    if (close(config)) return sdma_profile_failed("pci_close");
    if (!valid) return sdma_profile_failed("pci_read");
    const unsigned offsets[] = {0, 1, 2, 3, 11};
    for (unsigned i = 0; i < 5; ++i) {
        if (a[offsets[i]] != b[offsets[i]]) return sdma_profile_failed("pci_changed");
        sdma.input[i] = a[offsets[i]];
    }
    uint32_t api_major, api_minor;
    struct drm_amdgpu_info_hw_ip ip = {0};
    fprintf(stderr, "Vesper SDMA live PCI render=%u:%u identity=%08x class_revision=%08x "
            "subsystem=%08x\n", major(info.st_rdev), minor(info.st_rdev), a[0], a[2], a[11]);
    if (amdgpu_device_initialize(sdma.fd, &api_major, &api_minor, &sdma.gpu))
        return sdma_profile_failed("device_query");
    if (amdgpu_query_hw_ip_info(sdma.gpu, AMDGPU_HW_IP_DMA, 0, &ip))
        return sdma_profile_failed("sdma_query");
    fprintf(stderr, "Vesper SDMA ip=%06x rings=%08x start_alignment=%u size_alignment=%u\n",
            ip.ip_discovery_version, ip.available_rings, ip.ib_start_alignment, ip.ib_size_alignment);
    sdma.input[5] = 1;
    sdma.input[6] = ip.ip_discovery_version;
    sdma.input[7] = ip.available_rings;
    sdma.input[8] = ip.ib_start_alignment;
    sdma.input[9] = ip.ib_size_alignment;
    // Only the Ny profile decides eligibility. Never replace unavailable
    // PCI data with cached enumeration fields or a result from a prior run.
    sdma.input[14] = 3;
    int32_t reason = sdma_evaluate(0);
    sdma.input[14] = 0;
    switch (reason) {
        case 0: return sdma_policy(0) ? 1 : sdma_profile_failed("policy");
        case 10: return sdma_profile_refused(a[11] == UINT32_MAX ?
                                            "pci_subsystem_unavailable" : "pci_invalid");
        case 11: return sdma_profile_refused("memory_decode");
        case 12: return sdma_profile_refused("board");
        case 13: return sdma_profile_refused("sdma_version");
        case 14: return sdma_profile_refused("ring_zero");
        case 15: return sdma_profile_refused("ib_start_alignment");
        case 16: return sdma_profile_refused("ib_size_alignment");
        default: return sdma_profile_failed("policy");
    }
}

// Reserve address space once. Ny assigns the ranges, permissions and both
// packets. Check the entire plan before allocating or mapping any storage.
static int sdma_plan(void) {
    uint64_t base = 0;
    uint64_t required = sdma.guest_va ? guest_base : 0;
    if (amdgpu_va_range_alloc(sdma.gpu, amdgpu_gpu_va_range_general, arena_size, page,
                              required, &base, &sdma.arena, 0) ||
        (required && base != required) ||
        !base || base % page || base > (UINT64_C(1) << 48) - arena_size) return 0;
    sdma.input[10] = (int64_t)base;
    sdma.input[11] = arena_size;
    sdma.input[12] = frame_size;
    sdma.input[14] = 1;
    if (!sdma_policy(plan_words)) return 0;

    // Walk the complete reservation, including an unmapped page between
    // neighbours and at each end. Validate each role independently of Ny.
    struct allocation *roles[buffers] = {
        &sdma.source, &sdma.slots[0].destination, &sdma.slots[1].destination,
        &sdma.slots[0].commands, &sdma.slots[1].commands,
    };
    uint64_t cursor = base + page;
    for (unsigned i = 0; i < buffers; ++i) {
        const uint32_t *record = sdma.plan + 4 * i;
        uint64_t address = record[0] | ((uint64_t)record[1] << 32);
        int writable = i > 0 && i <= slot_count;
        if (address != cursor || record[2] != (i <= slot_count ? frame_size : page) ||
            record[3] != (writable ? 2u : 1u)) return 0;
        roles[i]->address = address;
        roles[i]->bytes = record[2];
        roles[i]->permissions = writable ? AMDGPU_VM_PAGE_WRITEABLE : AMDGPU_VM_PAGE_READABLE;
        cursor += record[2] + page;
    }
    if (cursor != base + arena_size) return 0;
    for (unsigned i = 0; i < slot_count; ++i) {
        struct readback *slot = &sdma.slots[i];
        const uint32_t *packet = sdma.plan + descriptor_words + packet_words * i;
        uint64_t src = sdma.source.address, dst = slot->destination.address;
        const uint32_t expected[packet_words] = {
            1, frame_size - 1, 0, (uint32_t)src, (uint32_t)(src >> 32),
            (uint32_t)dst, (uint32_t)(dst >> 32), 0,
        };
        if (memcmp(packet, expected, sizeof(expected))) return 0;
        memcpy(slot->frozen, packet, sizeof(slot->frozen));
    }
    return 1;
}

static int sdma_allocate(struct allocation *buffer) {
    int cpu = buffer != &sdma.source;
    struct amdgpu_bo_alloc_request request = {
        .alloc_size = buffer->bytes, .phys_alignment = page,
        .preferred_heap = cpu ? AMDGPU_GEM_DOMAIN_GTT : AMDGPU_GEM_DOMAIN_VRAM,
        .flags = cpu ? AMDGPU_GEM_CREATE_CPU_ACCESS_REQUIRED : AMDGPU_GEM_CREATE_NO_CPU_ACCESS,
    };
    return !amdgpu_bo_alloc(sdma.gpu, &request, &buffer->bo);
}

static int sdma_seal(struct readback *slot, const uint32_t *packet) {
    void *cpu = NULL;
    if (amdgpu_bo_cpu_map(slot->commands.bo, &cpu)) return 0;
    int valid = cpu != NULL;
    if (valid) memcpy(cpu, packet, sizeof(slot->frozen));
    if (amdgpu_bo_cpu_unmap(slot->commands.bo)) {
        // CPU access may already be gone. Never retry this unmap.
        sdma.pending = revoking;
        return 0;
    }
    return valid;
}

static int sdma_buffers(void) {
    if (!sdma_allocate(&sdma.source)) return 0;
    for (unsigned i = 0; i < slot_count; ++i)
        if (!sdma_allocate(&sdma.slots[i].destination)) return 0;
    for (unsigned i = 0; i < slot_count; ++i) {
        struct readback *slot = &sdma.slots[i];
        if (!sdma_allocate(&slot->commands)) return 0;
        if (!sdma_seal(slot, slot->frozen)) return 0;
    }
    for (unsigned i = 0; i < slot_count; ++i) {
        struct readback *slot = &sdma.slots[i];
        amdgpu_bo_handle handles[] = {sdma.source.bo, slot->destination.bo, slot->commands.bo};
        if (amdgpu_bo_list_create(sdma.gpu, 3, handles, NULL, &slot->resources)) return 0;
    }
    return 1;
}

static int sdma_release(struct allocation *buffer) {
    return !buffer->bo || !amdgpu_bo_free(buffer->bo);
}

// The Ny entry drives the transaction. These numbers are the private
// scalar ABI. The adapter accepts only the next operation for its own
// active slot. No pointer, handle or fence is supplied by the policy.
enum action {
    map_source = 1, map_destination, map_commands, submit, wait_fence, check_reset,
    unmap_commands, unmap_destination, unmap_source, map_cpu, stage_cpu, unmap_cpu, finished
};

struct transfer {
    unsigned slot;
    enum action next;
    int failed;
    uint32_t *pixels;
    void *cpu;
    struct amdgpu_cs_fence fence;
    uint64_t command;
};

static int sdma_submit(struct transfer *t, struct readback *active) {
    struct amdgpu_cs_ib_info ib = {
        .ib_mc_address = active->commands.address, .size = packet_words,
    };
    struct amdgpu_cs_request request = {
        .ip_type = AMDGPU_HW_IP_DMA, .resources = active->resources,
        .number_of_ibs = 1, .ibs = &ib,
    };
    sdma.pending = submitting;
    if (amdgpu_cs_submit(sdma.context, 0, &request, 1) || request.seq_no <= sdma.last) {
        fprintf(stderr, "Vesper SDMA submission failed or returned a stale sequence\n");
        return 0;
    }
    t->command = ib.ib_mc_address;
    t->fence = (struct amdgpu_cs_fence){
        .context = sdma.context, .ip_type = request.ip_type, .ip_instance = request.ip_instance,
        .ring = request.ring, .fence = request.seq_no,
    };
    return 1;
}

static int sdma_operation(struct transfer *t, enum action action) {
    struct readback *active = &sdma.slots[t->slot];
    struct allocation *roles[] = {&sdma.source, &active->destination, &active->commands};
    switch (action) {
    case map_source:
    case map_destination:
    case map_commands: {
        struct allocation *b = roles[action - map_source];
        if (amdgpu_bo_va_op_raw(sdma.gpu, b->bo, 0, b->bytes, b->address,
                                b->permissions, AMDGPU_VA_OP_MAP)) {
            fprintf(stderr, "Vesper SDMA mapping failed\n");
            return 0;
        }
        // The arena cannot be freed until all successful maps are undone,
        // even if Ny stops early or a later operation is refused.
        sdma.pending = revoking;
        return 1;
    }
    case submit:
        return sdma_submit(t, active);
    case wait_fence: {
        uint32_t complete = 0;
        if (amdgpu_cs_query_fence_status(&t->fence, UINT64_C(250000000), 0, &complete) || !complete) {
            fprintf(stderr, "Vesper SDMA fence failed or timed out\n");
            return 0;
        }
        return 1;
    }
    case check_reset: {
        uint64_t reset = 0;
        if (amdgpu_cs_query_reset_state2(sdma.context, &reset) || reset) {
            fprintf(stderr, "Vesper SDMA could not confirm an intact context\n");
            return 0;
        }
        sdma.pending = revoking;
        return 1;
    }
    case unmap_commands:
    case unmap_destination:
    case unmap_source: {
        struct allocation *b = roles[unmap_source - action];
        if (amdgpu_bo_va_op_raw(sdma.gpu, b->bo, 0, b->bytes, b->address, 0, AMDGPU_VA_OP_UNMAP)) {
            fprintf(stderr, "Vesper SDMA mapping revocation failed\n");
            return 0;
        }
        if (action == unmap_source) sdma.pending = idle;
        return 1;
    }
    case map_cpu:
        if (amdgpu_bo_cpu_map(active->destination.bo, &t->cpu)) {
            fprintf(stderr, "Vesper SDMA CPU mapping failed\n");
            return 0;
        }
        sdma.pending = revoking;
        return 1;
    case stage_cpu:
        // A successful map with no address must still be released once.
        if (!t->cpu) return 0;
        memcpy(t->pixels, t->cpu, frame_size);
        return 1;
    case unmap_cpu:
        t->cpu = NULL;
        if (amdgpu_bo_cpu_unmap(active->destination.bo)) {
            fprintf(stderr, "Vesper SDMA CPU mapping revocation failed\n");
            return 0;
        }
        sdma.pending = idle;
        return 1;
    case finished:
        break;
    }
    return 0;
}

int64_t exec_anomalous_vesper_radeon_sdma_operate(int64_t action, int64_t slot) {
    struct transfer *t = sdma.transfer;
    if (!sdma.building || !t || slot != t->slot || action != t->next || action >= finished) {
        sdma.building = 0;
        return 0;
    }
    enum action step = t->next;
    t->next = finished;
    if (sdma_operation(t, step)) {
        // Finishing a partial rollback must never permit CPU access.
        if (!(t->failed && step == unmap_source)) t->next = step + 1;
        return 1;
    }
    // On a partial acquisition only the acquired prefix may be released.
    // A failed release must never be retried, even by a subsequent call.
    t->failed = 1;
    if (step == map_destination) t->next = unmap_source;
    if (step == map_commands) t->next = unmap_destination;
    if (step == stage_cpu) t->next = unmap_cpu;
    return 0;
}

void exec_anomalous_vesper_radeon_sdma_close(void) {
    if (sdma.fd < 0) return;
    sdma.ready = 0;
    // An uncertain submission or unmap must never release the arena for
    // reuse. The renderer exits and Linux owns final retirement.
    if (sdma.pending) {
        fprintf(stderr, "Vesper SDMA %s, deferring cleanup to process exit\n",
                sdma.pending == submitting ? "outstanding submission" : "uncertain revocation");
        return;
    }
    int clean = 1;
    for (unsigned i = 0; i < slot_count; ++i) {
        amdgpu_bo_list_handle list = sdma.slots[i].resources;
        if (list && amdgpu_bo_list_destroy(list)) clean = 0;
    }
    if (sdma.context && amdgpu_cs_ctx_free(sdma.context)) clean = 0;
    for (unsigned i = 0; i < slot_count; ++i) {
        clean &= sdma_release(&sdma.slots[i].commands);
        clean &= sdma_release(&sdma.slots[i].destination);
    }
    clean &= sdma_release(&sdma.source);
    if (sdma.arena && amdgpu_va_range_free(sdma.arena)) clean = 0;
    if (sdma.gpu && amdgpu_device_deinitialize(sdma.gpu)) clean = 0;
    if (close(sdma.fd)) clean = 0;
    sdma.fd = -1;
    if (!clean) stopping = 1;
    fprintf(stderr, "Vesper SDMA completed %llu copies\n", (unsigned long long)sdma.copies);
    fprintf(stderr, "Vesper SDMA teardown %s\n", clean ? "complete" : "failed");
}

static int sdma_bind(const char *node, int flags) {
    if (sdma.fd >= 0 || stopping || !node) return sdma_profile_failed("unavailable");
    memset(&sdma, 0, sizeof(sdma));
    sdma.fd = open(node, flags | O_CLOEXEC | O_NOFOLLOW);
    if (sdma.fd < 0) return sdma_profile_failed("render_open");
    int result = sdma_profile();
    if (result != 1) {
        exec_anomalous_vesper_radeon_sdma_close();
        if (stopping) return sdma_profile_failed("teardown");
    }
    return result;
}

int exec_anomalous_vesper_radeon_sdma_probe(const char *node) {
    int result = sdma_bind(node, O_RDONLY);
    if (result != 1) return result;
    exec_anomalous_vesper_radeon_sdma_close();
    if (stopping) return sdma_profile_failed("teardown");
    return 1;
}

static int sdma_open(const char *node, uint32_t bytes, int guest_va) {
    if (bytes != frame_size || sdma_bind(node, O_RDWR) != 1) return -1;
    sdma.guest_va = guest_va;
    const char *stage = "guarded GPU arena";
    if (amdgpu_cs_ctx_create(sdma.gpu, &sdma.context) || !sdma_plan()) goto failed;
    stage = "GPU storage";
    if (!sdma_buffers()) goto failed;
    struct sigaction action = { .sa_handler = sdma_stop };
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGTERM, &action, NULL)) goto failed;
    stage = "output export";
    uint32_t fd;
    if (amdgpu_bo_export(sdma.source.bo, amdgpu_bo_handle_type_dma_buf_fd, &fd)) goto failed;
    fprintf(stderr, "Vesper SDMA guarded arena, per-copy mappings enabled\n");
    fprintf(stderr, "Vesper SDMA Ny lifecycle, per-copy CPU mappings enabled\n");
    if (sdma.guest_va) fprintf(stderr, "Vesper SDMA guest VA reserved, relocation disabled\n");
    sdma.ready = 1;
    return (int)fd;
failed:
    fprintf(stderr, "Vesper SDMA refused %s\n", stage);
    exec_anomalous_vesper_radeon_sdma_close();
    return -1;
}

int exec_anomalous_vesper_radeon_sdma_open(const char *node, uint32_t bytes) {
    return sdma_open(node, bytes, 0);
}

int exec_anomalous_vesper_radeon_sdma_open_va(const char *node, uint32_t bytes) {
    return sdma_open(node, bytes, 1);
}

static int sdma_admit(uint32_t sequence, uint32_t slot) {
    // Only completed transfers count. The two clear probes are independent
    // of guest numbering. A 64-bit comparison also rules out sequence wrap.
    return sdma.ready && !sdma.pending && !sdma.ticket && sequence &&
           sdma.copies >= slot_count && sequence == sdma.copies - slot_count + 1 &&
           slot == ((sequence - 1) & 1);
}

int exec_anomalous_vesper_radeon_sdma_prepare(uint32_t sequence, uint32_t slot, const uint32_t *words) {
    if (sdma.guest_va || !words || !sdma_admit(sequence, slot)) return 0;
    const uint32_t logical[packet_words] = {
        1, frame_size - 1, 0, 0x10000000, 0, 0x20000000 + slot * 0x00400000, 0, 0
    };
    uint32_t relocated[packet_words];
    memcpy(relocated, words, sizeof(relocated));
    if (memcmp(relocated, logical, sizeof(logical))) return 0;

    // Relocate only in this private scratch. The command BO has already
    // been unmapped from the CPU and contains only host-generated packets.
    uint64_t src = sdma.source.address, dst = sdma.slots[slot].destination.address;
    relocated[3] = (uint32_t)src;
    relocated[4] = (uint32_t)(src >> 32);
    relocated[5] = (uint32_t)dst;
    relocated[6] = (uint32_t)(dst >> 32);
    if (memcmp(relocated, sdma.slots[slot].frozen, sizeof(relocated))) return 0;
    sdma.ticket = sequence;
    return 1;
}

int exec_anomalous_vesper_radeon_sdma_prepare_va(uint32_t sequence, uint32_t slot,
                                                 const uint32_t *words) {
    if (!sdma.guest_va || !words || !sdma_admit(sequence, slot)) return 0;
    struct readback *active = &sdma.slots[slot];
    // Validate the same private copy that will populate the command page.
    // The GPU never reads the QEMU transport or a guest-provided pointer.
    uint32_t request[packet_words + 12];
    memcpy(request, words, sizeof(request));
    if (memcmp(request, active->frozen, sizeof(active->frozen))) return 0;
    const unsigned roles[] = {0, 1 + slot, 3 + slot};
    for (unsigned i = 0; i < 3; ++i) {
        if (memcmp(request + packet_words + 4 * i, sdma.plan + 4 * roles[i],
                   4 * sizeof(uint32_t))) return 0;
    }
    // Both startup clears completed and their mappings were revoked. Replace
    // each probe packet once with the validated guest bytes, without fixups.
    // Every later request must match the sealed bytes and plan exactly.
    if (!active->guest_sealed) {
        sdma.ready = 0;
        if (!sdma_seal(active, request)) return 0;
        active->guest_sealed = 1;
        sdma.ready = 1;
    }
    sdma.receipt = 0;
    sdma.ticket = sequence;
    return 1;
}

uint64_t exec_anomalous_vesper_radeon_sdma_receipt_va(uint32_t sequence) {
    if (!sequence || !sdma.guest_va || !sdma.ready || sdma.pending || sdma.ticket ||
        sdma.copies != (uint64_t)sequence + slot_count) return 0;
    return sdma.receipt;
}

int exec_anomalous_vesper_radeon_sdma_copy(uint32_t *pixels, uint32_t bytes) {
    uint32_t ticket = sdma.ticket;
    sdma.ticket = 0;
    if (!sdma.ready || sdma.pending || !pixels || bytes != frame_size ||
        (sdma.copies >= slot_count && !ticket)) return 0;
    uint32_t slot = ticket ? (ticket - 1) & 1 : (uint32_t)sdma.copies;
    sdma.ready = 0;
    struct transfer transfer = { .slot = slot, .next = map_source, .pixels = pixels };
    sdma.input[10] = (int64_t)sdma.copies;
    sdma.input[11] = ticket;
    sdma.input[12] = bytes;
    sdma.input[13] = slot;
    sdma.input[14] = 2;
    // The callback can borrow this stack frame only during the synchronous
    // policy call. Neither the guest nor the Ny object sees the CPU pointer.
    sdma.transfer = &transfer;
    int accepted = sdma_policy(0);
    sdma.transfer = NULL;
    if (!accepted || transfer.failed || transfer.next != finished || sdma.pending) return 0;
    sdma.last = transfer.fence.fence;
    if (ticket && sdma.guest_va) sdma.receipt = transfer.command;
    ++sdma.copies;
    sdma.ready = 1;
    return 1;
}
