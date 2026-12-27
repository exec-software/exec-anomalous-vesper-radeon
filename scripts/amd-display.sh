#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Linux supplies only observations. No /dev/dri opens, EDID, BAR mappings,
# register writes, modesets or policy decisions belong in this collector.
set -euo pipefail
export LC_ALL=C
umask 077

die() { printf 'Vesper Radeon host probe failed: %s\n' "$*" >&2; exit 1; }
[[ $# == 1 ]] || die 'expected probe, pci-words or smoke'
case "$1" in probe|pci-words|smoke) ;; *) die 'expected probe, pci-words or smoke' ;; esac

root=$(cd "$(dirname "$0")/.." && pwd)
sdk=${NIL_SDK:-"$root/.execute/djinn-runtime/nil-sdk/bin"}
[[ -x $sdk/nilcompiler && -x $sdk/nilinterpreter && -d $sdk/nilstd ]] ||
    die "set NIL_SDK to the directory containing nilcompiler, nilinterpreter and nilstd/"
source_file=$root/code/main.ny
work=$(mktemp -d "${TMPDIR:-/tmp}/vesper-host.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
"$sdk/nilcompiler" --quiet --no-bundle -I "$sdk/nilstd" -o "$work/evidence.nil" "$source_file" "$root/code/vesper/radeon/host_evidence.ny" "$root/code/vesper/radeon.ny"
vm=("$sdk/nilinterpreter" --no-ai --strict-bounds --memory-mode=safe "$work/evidence.nil" --)
if [[ $1 == smoke ]]; then
    "${vm[@]}" smoke
    exit 0
fi

# sysfs reports a nominal page size even for two-byte attributes. Read
# one bounded line rather than requiring a file-sized text snapshot.
attribute() {
    local line
    if [[ -r $1 ]] && IFS= read -r -n 64 line < "$1" && (( ${#line} < 64 )); then
        printf '%s' "$line"
    else
        printf '%s' '-'
    fi
}
block() {
    local ip=$1/ip_discovery/die/0/$2/0
    printf '%s/%s.%s.%s/%s' "$(attribute "$ip/hw_id")" "$(attribute "$ip/major")" \
        "$(attribute "$ip/minor")" "$(attribute "$ip/revision")" "$(attribute "$ip/harvest")"
}
pci_words() {
    # Require the full common 64-byte header. Retain just the dwords at
    # 00, 04, 08, 0c and 2c for replay by the native PCI classifier.
    od -An -v -N64 -tx4 --endian=little -- "$1/config" |
        awk '{ for (i=1; i<=NF; i++) { n++; if (n<=4 || n==12) w[n]=$i } }
             END { if (n!=16) exit 1; print w[1], w[2], w[3], w[4], w[12] }'
}

shopt -s nullglob
facts=()
for node in /sys/class/drm/card[0-9]*; do
    card=${node##*/}
    [[ $card =~ ^card[0-9]+$ ]] || continue
    device=$(realpath -e "$node/device") || continue
    [[ $(readlink "$device/driver" || :) == */amdgpu ]] || continue
    bdf=${device##*/}
    [[ $bdf =~ ^[0-9a-f]{4}:[0-9a-f]{2}:[01][0-9a-f]\.[0-7]$ ]] || continue
    [[ "$device" -ef "/sys/bus/pci/devices/$bdf" && "$node" -ef "$device/drm/$card" ]] ||
        die 'unstable PCI to DRM association'
    (( ${#facts[@]} < 16 * 9 )) || die 'too many AMD controllers'
    gc=$(block "$device" GC)
    dmu=$(block "$device" DMU)
    words=$(pci_words "$device") || die "cannot read the PCI header for $bdf"
    panel=- status=- enabled=- mode=-
    for connector in "$device/drm/$card/$card"-eDP-[0-9]*; do
        name=${connector##*/}
        [[ $name =~ ^$card-eDP-[0-9]+$ ]] || continue
        [[ $panel == - ]] || die 'multiple embedded panels on one controller'
        panel=${name#"$card-"}
        status=$(attribute "$connector/status")
        enabled=$(attribute "$connector/enabled")
        mode=$(attribute "$connector/modes")
        [[ $status == "$(attribute "$connector/status")" && $enabled == "$(attribute "$connector/enabled")" ]] ||
            die 'panel state changed during observation'
    done
    [[ "$device" -ef "$node/device" && "$node" -ef "$device/drm/$card" &&
       $(readlink "$device/driver" || :) == */amdgpu ]] || die 'DRM device changed during observation'
    facts+=("$card" "$bdf" "$gc" "$dmu" "$words" "$panel" "$status" "$enabled" "$mode")
done
"${vm[@]}" "$1" "${facts[@]}"
