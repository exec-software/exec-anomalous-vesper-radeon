// Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
// SPDX-License-Identifier: MIT
// ADR 0024. Private, synchronous x86-64 owner interface. This header
// supplies no bus, display or programming implementation.
#ifndef EXEC_ANOMALOUS_VESPER_RADEON_RESIZE_H
#define EXEC_ANOMALOUS_VESPER_RADEON_RESIZE_H

#include <stdint.h>

enum radeon_resize_word {
    resize_identity, resize_command, resize_class_revision, resize_header,
    resize_subsystem, resize_observation, resize_bar, resize_sizes,
    resize_programmed, resize_assigned_bytes, resize_prefetch64,
    resize_required_bytes, resize_approved_bytes, resize_approved_base,
    resize_assigned_base, resize_hardware_base, resize_parent_base,
    resize_parent_bytes, resize_binding, resize_generation, resize_guards,
    resize_approval, resize_word_count
};

enum radeon_resize_guard {
    resize_exclusive = 1, resize_display_detached = 2, resize_display_idle = 4,
    resize_dma_idle = 8, resize_submissions_blocked = 16, resize_unmapped = 32,
    resize_dma_fenced = 64, resize_original_pinned = 128,
    resize_target_reserved = 256, resize_parent_pinned = 512,
    resize_interrupts_masked = 1024, resize_fallback_independent = 2048
};

enum radeon_resize_action {
    resize_observe, resize_disable_original, resize_apply_target,
    resize_enable_target, resize_disable_target, resize_restore_original,
    resize_enable_original, resize_seal_target, resize_seal_original
};

// Any other return, trap or missing result also requires quarantine.
enum radeon_resize_result {
    resize_committed = 0x52420001, resize_restored = 0x52420002,
    resize_refused = 0x52420003, resize_quarantine = 0x52420004
};

int32_t exec_anomalous_vesper_radeon_resize_entry(void);
// Source 0 is immutable throughout. Source 1 is frozen by successful observe.
int64_t exec_anomalous_vesper_radeon_resize_word(int64_t source, int64_t index);
// Compare generation, one-shot approval, guards and expected prior state
// under the same exclusion as the operation. Only 1 acknowledges success.
int64_t exec_anomalous_vesper_radeon_resize_step(int64_t action, int64_t generation,
                                                int64_t approval);

#endif
