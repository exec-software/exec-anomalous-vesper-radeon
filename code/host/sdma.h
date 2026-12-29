/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT */
#ifndef EXEC_ANOMALOUS_VESPER_RADEON_SDMA_H
#define EXEC_ANOMALOUS_VESPER_RADEON_SDMA_H

#include <stdint.h>

// One single-threaded Linux renderer. A successful open transfers the
// exported descriptor to the caller. No addresses cross the guest link.
int exec_anomalous_vesper_radeon_sdma_open(const char *node, uint32_t bytes);
int exec_anomalous_vesper_radeon_sdma_copy(uint32_t *pixels, uint32_t bytes);
int exec_anomalous_vesper_radeon_sdma_stopping(void);
void exec_anomalous_vesper_radeon_sdma_close(void);

#endif
