/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Smoke executables only. All operations run on the real adapter.
 * Hide the final GPU or CPU unmap of guest frame two after it succeeds.
 */
#include <amdgpu.h>
#include <amdgpu_drm.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

extern int __real_amdgpu_bo_va_op_raw(amdgpu_device_handle, amdgpu_bo_handle, uint64_t,
                                      uint64_t, uint64_t, uint64_t, uint32_t);
extern int __real_amdgpu_cs_submit(amdgpu_context_handle, uint64_t,
                                   struct amdgpu_cs_request *, uint32_t);
extern int __real_amdgpu_cs_query_fence_status(struct amdgpu_cs_fence *, uint64_t,
                                               uint64_t, uint32_t *);
extern int __real_amdgpu_cs_query_reset_state2(amdgpu_context_handle, uint64_t *);
extern int __real_amdgpu_bo_cpu_map(amdgpu_bo_handle, void **);
extern int __real_amdgpu_bo_cpu_unmap(amdgpu_bo_handle);

enum step { map_source, map_destination, map_command, submit, fence, reset,
            unmap_command, unmap_destination, unmap_source, cpu_map, cpu_unmap };
static enum step step;
static unsigned copies, seals;
static uint64_t base, sequence;
static amdgpu_device_handle gpu;
static amdgpu_context_handle context;
static amdgpu_bo_handle buffers[5], cpu;
static const uint64_t offsets[] = {0x1000, 0x302000, 0x603000, 0x904000, 0x906000};

static void require(int valid) {
    if (!valid || copies >= 4) {
        fprintf(stderr, "Unexpected SDMA operation at copy %u step %u\n", copies + 1, (unsigned)step);
        abort();
    }
}

// Seal both probe commands before the first transfer. SDM2 replaces
// each command once, just before the guest's first use of that slot.
static unsigned expected_seals(void) {
#ifdef VESPER_SDMA_VA
    if (copies >= 2) return copies + 1;
#endif
    return 2;
}

int __wrap_amdgpu_bo_cpu_map(amdgpu_bo_handle bo, void **out) {
    require(bo && out && !cpu);
    if (step == map_source) {
        require(seals < expected_seals());
        unsigned index = 3 + (seals & 1);
        if (!copies) {
            require(bo != buffers[3]);
            buffers[index] = bo;
        }
        require(bo == buffers[index]);
    } else {
        require(step == cpu_map && bo == buffers[1 + (copies & 1)]);
        step = cpu_unmap;
    }
    int result = __real_amdgpu_bo_cpu_map(bo, out);
    require(!result && *out);
    cpu = bo;
    return result;
}

int __wrap_amdgpu_bo_cpu_unmap(amdgpu_bo_handle bo) {
    require(cpu && bo == cpu && (step == map_source || step == cpu_unmap));
    int result = __real_amdgpu_bo_cpu_unmap(bo);
    require(!result);
    cpu = NULL;
    if (step == map_source) {
        ++seals;
    } else {
        step = map_source;
        ++copies;
#ifdef VESPER_TEST_CPU_REVOKE
        if (copies == 4) {
            fprintf(stderr, "Vesper test withheld the fourth completed SDMA CPU revocation\n");
            return -EIO;
        }
#endif
    }
    return result;
}

int __wrap_amdgpu_bo_va_op_raw(amdgpu_device_handle dev, amdgpu_bo_handle bo,
                               uint64_t offset, uint64_t bytes, uint64_t address,
                               uint64_t flags, uint32_t op) {
    // A different page separates each pair of buffers. The two startup
    // clears exercise both slots before the first two guest submissions.
    require(!cpu && seals == expected_seals());
    require(step <= map_command || (step >= unmap_command && step <= unmap_source));
    unsigned role = step <= map_command ? step : unmap_source - step;
    unsigned index = role == 0 ? 0 : (role == 1 ? 1 : 3) + (copies & 1);
    if (!copies && step == map_source) {
        gpu = dev;
        base = address - offsets[0];
        require(base && !(base % 4096) && base <= (UINT64_C(1) << 48) - 0x908000);
#ifdef VESPER_SDMA_VA
        require(base == UINT64_C(0x200000000));
#endif
    }
    require(dev && dev == gpu && bo && !offset && address == base + offsets[index]);
    require(bytes == (role == 2 ? 4096 : 0x300000));
    if (step <= map_command) {
        require(op == AMDGPU_VA_OP_MAP);
        require(flags == (role == 1 ? AMDGPU_VM_PAGE_WRITEABLE : AMDGPU_VM_PAGE_READABLE));
        if (!buffers[index]) {
            for (unsigned i = 0; i < 5; ++i) require(buffers[i] != bo);
            buffers[index] = bo;
        }
    } else {
        require(op == AMDGPU_VA_OP_UNMAP && !flags);
    }
    require(buffers[index] == bo);
    int result = __real_amdgpu_bo_va_op_raw(dev, bo, offset, bytes, address, flags, op);
    require(!result);
#ifndef VESPER_TEST_CPU_REVOKE
    if (step == unmap_source && copies == 3) {
        ++copies;
        fprintf(stderr, "Vesper test withheld the fourth completed SDMA revocation\n");
        return -EIO;
    }
#endif
    ++step;
    return result;
}

int __wrap_amdgpu_cs_submit(amdgpu_context_handle ctx, uint64_t flags,
                            struct amdgpu_cs_request *request, uint32_t count) {
    require(step == submit && ctx && count == 1 && request && request->ip_type == AMDGPU_HW_IP_DMA);
    require(request->number_of_ibs == 1 && request->ibs && request->ibs->size == 8 &&
            request->ibs->ib_mc_address == base + offsets[3 + (copies & 1)]);
    int result = __real_amdgpu_cs_submit(ctx, flags, request, count);
    require(!result && request->seq_no > sequence);
    sequence = request->seq_no;
    context = ctx;
    step = fence;
    return result;
}

int __wrap_amdgpu_cs_query_fence_status(struct amdgpu_cs_fence *f, uint64_t timeout,
                                        uint64_t flags, uint32_t *done) {
    require(step == fence && f && f->context == context && f->ip_type == AMDGPU_HW_IP_DMA &&
            f->fence == sequence);
    int result = __real_amdgpu_cs_query_fence_status(f, timeout, flags, done);
    require(!result && *done);
    step = reset;
    return result;
}

int __wrap_amdgpu_cs_query_reset_state2(amdgpu_context_handle ctx, uint64_t *flags) {
    require(step == reset && ctx == context);
    int result = __real_amdgpu_cs_query_reset_state2(ctx, flags);
    require(!result && !*flags);
    step = unmap_command;
    return result;
}
