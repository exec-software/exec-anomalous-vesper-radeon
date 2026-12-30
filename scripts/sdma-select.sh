#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# The only caller is an opt-in launcher. A fresh renderer must still
# perform every admission check on the device it actually opens.
set -euo pipefail
[[ $# == 1 ]] || exit 2
if "$1" >&2; then
    echo 'Vesper selecting SDMA readback' >&2
    echo sdma-run
else
    result=$?
    if [[ $result != 3 ]]; then exit "$result"; fi
    echo 'Vesper SDMA profile unavailable, selecting OpenGL readback' >&2
    echo queue-run
fi
