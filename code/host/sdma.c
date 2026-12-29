/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Single-owner Linux adapter for the freestanding Vesper packet builder.
 * Linux owns the GPU VM, scheduling and reset. Only driver-allocated virtual
 * addresses enter the host Ny entry. A logical guest request cannot change a physical IB.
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

enum { page = 4096, packet_words = 8, slot_count = 2, frame_size = 1024 * 768 * 4 };
struct allocation {
    amdgpu_bo_handle bo;
    amdgpu_va_handle range;
    uint64_t address;
    uint32_t bytes;
    void *cpu;
    int mapped;
};

static struct {
    int fd, ready, pending;
    amdgpu_device_handle gpu;
    amdgpu_context_handle context;
    amdgpu_bo_list_handle resources;
    struct allocation source, destination, commands;
    uint64_t last, copies;
    int64_t input[14];
    uint32_t packet[packet_words], frozen[slot_count][packet_words];
    uint32_t ticket;
    unsigned emitted;
    int building;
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
    if (!sdma.building || index < 0 || index >= 14) return -1;
    return sdma.input[index];
}

int64_t exec_anomalous_vesper_radeon_sdma_emit(int64_t index, int64_t value) {
    if (!sdma.building || index != sdma.emitted || index >= packet_words ||
        value < 0 || value > UINT32_MAX) return 0;
    sdma.packet[sdma.emitted++] = (uint32_t)value;
    return 1;
}

static int sdma_policy(unsigned expected_words) {
    sdma.emitted = 0;
    sdma.building = 1;
    int32_t result = __ny_entry();
    sdma.building = 0;
    return result == 0 && sdma.emitted == expected_words;
}

static int sdma_profile(void) {
    struct stat info;
    if (fstat(sdma.fd, &info) || !S_ISCHR(info.st_mode) ||
        drmGetNodeTypeFromFd(sdma.fd) != DRM_NODE_RENDER) return 0;
    drmVersionPtr version = drmGetVersion(sdma.fd);
    if (!version) return 0;
    int driver = version->name && !strcmp(version->name, "amdgpu");
    drmFreeVersion(version);
    if (!driver) return 0;
    // Bind the observation to the opened render node, independent of bus
    // numbering. Compare only the five words consumed by the Ny classifier.
    char path[96];
    int len = snprintf(path, sizeof(path), "/sys/dev/char/%u:%u/device/config",
                       major(info.st_rdev), minor(info.st_rdev));
    if (len < 0 || (size_t)len >= sizeof(path)) return 0;
    int config = open(path, O_RDONLY | O_CLOEXEC);
    if (config < 0) return 0;
    uint32_t a[16], b[16];
    int valid = pread(config, a, sizeof(a), 0) == sizeof(a) &&
                pread(config, b, sizeof(b), 0) == sizeof(b);
    close(config);
    if (!valid) return 0;
    const unsigned offsets[] = {0, 1, 2, 3, 11};
    for (unsigned i = 0; i < 5; ++i) {
        if (a[offsets[i]] != b[offsets[i]]) return 0;
        sdma.input[i] = a[offsets[i]];
    }
    uint32_t api_major, api_minor;
    struct drm_amdgpu_info_hw_ip ip = {0};
    if (amdgpu_device_initialize(sdma.fd, &api_major, &api_minor, &sdma.gpu) ||
        amdgpu_query_hw_ip_info(sdma.gpu, AMDGPU_HW_IP_DMA, 0, &ip)) return 0;
    sdma.input[5] = 1;
    sdma.input[6] = ip.ip_discovery_version;
    sdma.input[7] = ip.available_rings;
    sdma.input[8] = ip.ib_start_alignment;
    sdma.input[9] = ip.ib_size_alignment;
    return sdma_policy(0);
}

static int sdma_allocate(struct allocation *slot, uint32_t bytes, uint32_t domain) {
    int cpu = domain == AMDGPU_GEM_DOMAIN_GTT;
    struct amdgpu_bo_alloc_request request = {
        .alloc_size = bytes, .phys_alignment = page, .preferred_heap = domain,
        .flags = cpu ? AMDGPU_GEM_CREATE_CPU_ACCESS_REQUIRED : AMDGPU_GEM_CREATE_NO_CPU_ACCESS,
    };
    slot->bytes = bytes;
    if (amdgpu_bo_alloc(sdma.gpu, &request, &slot->bo) ||
        amdgpu_va_range_alloc(sdma.gpu, amdgpu_gpu_va_range_general, bytes, page,
                              0, &slot->address, &slot->range, 0)) return 0;
    return 1;
}

// Validate each complete allocation before installing any mapping. Per-copy
// Ny checks alone would miss a second command page aliasing the first frame.
static int sdma_ranges(void) {
    const struct allocation *ranges[] = {&sdma.source, &sdma.destination, &sdma.commands};
    for (unsigned i = 0; i < 3; ++i) {
        const struct allocation *a = ranges[i];
        if (!a->address || a->address % page ||
            a->address > (UINT64_C(1) << 48) - a->bytes) return 0;
        for (unsigned j = 0; j < i; ++j) {
            const struct allocation *b = ranges[j];
            if (a->address < b->address + b->bytes && b->address < a->address + a->bytes)
                return 0;
        }
    }
    return 1;
}

static int sdma_map(struct allocation *slot, uint64_t permissions) {
    // Use the raw API to preserve the requested access bits exactly.
    if (amdgpu_bo_va_op_raw(sdma.gpu, slot->bo, 0, slot->bytes, slot->address,
                            permissions, AMDGPU_VA_OP_MAP)) return 0;
    slot->mapped = 1;
    return slot == &sdma.source || !amdgpu_bo_cpu_map(slot->bo, &slot->cpu);
}

static int sdma_release(struct allocation *slot) {
    if (slot->cpu && amdgpu_bo_cpu_unmap(slot->bo)) return 0;
    if (slot->mapped && amdgpu_bo_va_op_raw(sdma.gpu, slot->bo, 0, slot->bytes,
                                           slot->address, 0, AMDGPU_VA_OP_UNMAP)) return 0;
    if (slot->range && amdgpu_va_range_free(slot->range)) return 0;
    if (slot->bo && amdgpu_bo_free(slot->bo)) return 0;
    return 1;
}

void exec_anomalous_vesper_radeon_sdma_close(void) {
    if (sdma.fd < 0) return;
    sdma.ready = 0;
    // The queue helper exits after a failed submission or fence. Let DRM
    // hold pending resources until retirement instead of recycling a VA.
    if (sdma.pending) {
        fprintf(stderr, "Vesper SDMA outstanding submission, deferring cleanup to process exit\n");
        return;
    }
    int clean = 1;
    if (sdma.resources && amdgpu_bo_list_destroy(sdma.resources)) clean = 0;
    if (sdma.context && amdgpu_cs_ctx_free(sdma.context)) clean = 0;
    clean &= sdma_release(&sdma.commands);
    clean &= sdma_release(&sdma.destination);
    clean &= sdma_release(&sdma.source);
    if (sdma.gpu && amdgpu_device_deinitialize(sdma.gpu)) clean = 0;
    if (close(sdma.fd)) clean = 0;
    sdma.fd = -1;
    if (!clean) stopping = 1;
    fprintf(stderr, "Vesper SDMA completed %llu copies\n", (unsigned long long)sdma.copies);
    fprintf(stderr, "Vesper SDMA teardown %s\n", clean ? "complete" : "failed");
}

int exec_anomalous_vesper_radeon_sdma_open(const char *node, uint32_t bytes) {
    if (sdma.fd >= 0 || stopping || !node || bytes != frame_size) return -1;
    memset(&sdma, 0, sizeof(sdma));
    sdma.fd = open(node, O_RDWR | O_CLOEXEC | O_NOFOLLOW);
    if (sdma.fd < 0) return -1;
    const char *stage = "profile";
    if (!sdma_profile()) goto failed;

    stage = "GPU allocation";
    if (amdgpu_cs_ctx_create(sdma.gpu, &sdma.context) ||
        !sdma_allocate(&sdma.source, bytes, AMDGPU_GEM_DOMAIN_VRAM) ||
        !sdma_allocate(&sdma.destination, slot_count * bytes, AMDGPU_GEM_DOMAIN_GTT) ||
        !sdma_allocate(&sdma.commands, slot_count * page, AMDGPU_GEM_DOMAIN_GTT) ||
        !sdma_ranges()) goto failed;

    stage = "GPU mapping";
    if (!sdma_map(&sdma.source, AMDGPU_VM_PAGE_READABLE) ||
        !sdma_map(&sdma.destination, AMDGPU_VM_PAGE_WRITEABLE) ||
        !sdma_map(&sdma.commands, AMDGPU_VM_PAGE_READABLE)) goto failed;

    stage = "Ny packet";
    sdma.input[10] = sdma.source.address;
    sdma.input[12] = bytes;
    for (unsigned slot = 0; slot < slot_count; ++slot) {
        sdma.input[11] = sdma.destination.address + slot * bytes;
        sdma.input[13] = sdma.commands.address + slot * page;
        if (!sdma_policy(packet_words)) goto failed;
        memcpy(sdma.frozen[slot], sdma.packet, sizeof(sdma.packet));
        memcpy((uint8_t *)sdma.commands.cpu + slot * page, sdma.packet, sizeof(sdma.packet));
    }
    if (amdgpu_bo_cpu_unmap(sdma.commands.bo)) goto failed;
    sdma.commands.cpu = NULL;

    stage = "resource list";
    amdgpu_bo_handle handles[] = {sdma.source.bo, sdma.destination.bo, sdma.commands.bo};
    if (amdgpu_bo_list_create(sdma.gpu, 3, handles, NULL, &sdma.resources)) goto failed;
    struct sigaction action = { .sa_handler = sdma_stop };
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGTERM, &action, NULL)) goto failed;
    stage = "output export";
    uint32_t fd;
    if (amdgpu_bo_export(sdma.source.bo, amdgpu_bo_handle_type_dma_buf_fd, &fd)) goto failed;
    sdma.ready = 1;
    return (int)fd;
failed:
    fprintf(stderr, "Vesper SDMA refused %s\n", stage);
    exec_anomalous_vesper_radeon_sdma_close();
    return -1;
}

int exec_anomalous_vesper_radeon_sdma_prepare(uint32_t sequence, uint32_t slot, const uint32_t *words) {
    // Only completed transfers count. The two clear probes are independent
    // of guest numbering. A 64-bit comparison also rules out sequence wrap.
    if (!sdma.ready || sdma.pending || sdma.ticket || !words || !sequence ||
        sdma.copies < slot_count || sequence != sdma.copies - slot_count + 1 ||
        slot != ((sequence - 1) & 1)) return 0;
    const uint32_t logical[packet_words] = {
        1, frame_size - 1, 0, 0x10000000, 0, 0x20000000 + slot * 0x00400000, 0, 0
    };
    uint32_t relocated[packet_words];
    memcpy(relocated, words, sizeof(relocated));
    if (memcmp(relocated, logical, sizeof(logical))) return 0;

    // Relocate only in this private scratch. The command BO has already
    // been unmapped from the CPU and contains only host-generated packets.
    uint64_t src = sdma.source.address, dst = sdma.destination.address + slot * frame_size;
    relocated[3] = (uint32_t)src;
    relocated[4] = (uint32_t)(src >> 32);
    relocated[5] = (uint32_t)dst;
    relocated[6] = (uint32_t)(dst >> 32);
    if (memcmp(relocated, sdma.frozen[slot], sizeof(relocated))) return 0;
    sdma.ticket = sequence;
    return 1;
}

int exec_anomalous_vesper_radeon_sdma_copy(uint32_t *pixels, uint32_t bytes) {
    uint32_t ticket = sdma.ticket;
    sdma.ticket = 0;
    if (!sdma.ready || sdma.pending || !pixels || bytes != frame_size ||
        (sdma.copies >= slot_count && !ticket)) return 0;
    uint32_t slot = ticket ? (ticket - 1) & 1 : (uint32_t)sdma.copies;
    sdma.ready = 0;
    struct amdgpu_cs_ib_info ib = {
        .ib_mc_address = sdma.commands.address + slot * page, .size = packet_words,
    };
    struct amdgpu_cs_request request = {
        .ip_type = AMDGPU_HW_IP_DMA, .resources = sdma.resources,
        .number_of_ibs = 1, .ibs = &ib,
    };
    sdma.pending = 1;
    if (amdgpu_cs_submit(sdma.context, 0, &request, 1) || request.seq_no <= sdma.last) {
        fprintf(stderr, "Vesper SDMA submission failed or returned a stale sequence\n");
        return 0;
    }
    struct amdgpu_cs_fence fence = {
        .context = sdma.context, .ip_type = request.ip_type, .ip_instance = request.ip_instance,
        .ring = request.ring, .fence = request.seq_no,
    };
    uint32_t complete = 0;
    uint64_t reset = 0;
    if (amdgpu_cs_query_fence_status(&fence, UINT64_C(250000000), 0, &complete) || !complete) {
        fprintf(stderr, "Vesper SDMA fence failed or timed out\n");
        return 0;
    }
    if (amdgpu_cs_query_reset_state2(sdma.context, &reset) || reset) {
        fprintf(stderr, "Vesper SDMA could not confirm an intact context\n");
        return 0;
    }
    sdma.pending = 0;
    sdma.last = request.seq_no;
    ++sdma.copies;
    memcpy(pixels, (uint8_t *)sdma.destination.cpu + slot * frame_size, bytes);
    sdma.ready = 1;
    return 1;
}
