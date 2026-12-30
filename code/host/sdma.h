/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT */
#ifndef EXEC_ANOMALOUS_VESPER_RADEON_SDMA_H
#define EXEC_ANOMALOUS_VESPER_RADEON_SDMA_H

#include <stdint.h>

// A fresh read-only observation, never a reusable authorization. No SDMA
// context, address range or buffers. Returns 1 if eligible, 0 for a clean
// policy refusal and -1 if collection or teardown failed.
int exec_anomalous_vesper_radeon_sdma_probe(const char *node);

// One single-threaded Linux renderer. A successful open transfers the
// exported descriptor to the caller. No physical GPU mapping crosses the guest link.
int exec_anomalous_vesper_radeon_sdma_open(const char *node, uint32_t bytes);
// The fixed VA variant never falls back to relocation if reservation fails.
int exec_anomalous_vesper_radeon_sdma_open_va(const char *node, uint32_t bytes);
// The first two copies verify the output binding. Each subsequent copy
// requires one fresh ticket from an eight-word logical packet snapshot.
// Ny drives the three SDMA mappings, submission, fence, revocation and
// temporary CPU read. The caller must discard its private staging buffer
// and retire this renderer on a failed transfer or revocation.
int exec_anomalous_vesper_radeon_sdma_prepare(uint32_t sequence, uint32_t slot, const uint32_t *words);
// VA mode takes 20 words (packet and three four-word mapping records).
// The completed command VA is visible only after successful revocation.
int exec_anomalous_vesper_radeon_sdma_prepare_va(uint32_t sequence, uint32_t slot, const uint32_t *words);
uint64_t exec_anomalous_vesper_radeon_sdma_receipt_va(uint32_t sequence);
// Pixels are private scratch. Publish only on success, after CPU unmap.
int exec_anomalous_vesper_radeon_sdma_copy(uint32_t *pixels, uint32_t bytes);
int exec_anomalous_vesper_radeon_sdma_stopping(void);
void exec_anomalous_vesper_radeon_sdma_close(void);

#endif
