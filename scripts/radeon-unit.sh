#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# The independently callable artifacts share a source package and SDK.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"
[[ $# == 1 ]] || { echo "usage: $0 build | test" >&2; exit 2; }
case "$1" in
    build)
        output=.execute/djinn-void
        mkdir -p "$output"
        stage=$(mktemp -d "$output/.radeon.XXXXXXXX")
        trap 'rm -r -- "$stage"' EXIT
        ./scripts/sdma-policy.sh build "$stage/radeon-sdma.o"
        ./scripts/rebar-policy.sh build "$stage/radeon-rebar.o"
        ./scripts/resize-policy.sh build "$stage/radeon-resize.o"
        mv -- "$stage/radeon-sdma.o" "$stage/radeon-rebar.o" "$stage/radeon-resize.o" "$output/"
        ;;
    test)
        ./scripts/radeon-scalar-test.sh
        ./scripts/sdma-policy.sh smoke
        ./scripts/rebar-policy.sh smoke
        ./scripts/resize-policy.sh smoke
        ./scripts/amd-display.sh smoke
        ;;
    *) echo "usage: $0 build | test" >&2; exit 2 ;;
esac
