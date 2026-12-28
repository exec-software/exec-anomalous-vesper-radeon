/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Link only in the second smoke executable. Finish the real GPU work
 * before hiding the completion from the renderer on guest frame two.
 */
#include <amdgpu.h>
#include <stdio.h>

extern int __real_amdgpu_cs_query_fence_status(struct amdgpu_cs_fence *, uint64_t,
                                                uint64_t, uint32_t *);

int __wrap_amdgpu_cs_query_fence_status(struct amdgpu_cs_fence *fence, uint64_t timeout,
                                        uint64_t flags, uint32_t *done) {
    static unsigned completed;
    int result = __real_amdgpu_cs_query_fence_status(fence, timeout, flags, done);
    // Two startup transfers, one accepted scene, then the rejected scene.
    if (!result && *done && ++completed == 4) {
        fprintf(stderr, "Vesper test withheld the fourth completed SDMA fence\n");
        *done = 0;
    }
    return result;
}
