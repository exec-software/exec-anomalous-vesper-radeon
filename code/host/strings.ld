/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT */
/* Admit only the immutable, NUL-terminated strings of the linked Ny image. */
SECTIONS {
    .vesper_strings : {
        exec_anomalous_vesper_radeon_strings_start = .;
        *guest.o(.rodata.str1.1)
        exec_anomalous_vesper_radeon_strings_end = .;
    }
}
INSERT BEFORE .rodata;
