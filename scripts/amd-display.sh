#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Linux supplies only observations. No /dev/dri opens, EDID, BAR mappings,
# register writes, modesets or policy decisions belong in this collector.
set -euo pipefail
export LC_ALL=C
umask 077

die() { printf 'Vesper Radeon host probe failed: %s\n' "$*" >&2; exit 1; }
[[ $# == 1 ]] || die 'expected probe, pci-words, rebar or smoke'
case "$1" in probe|pci-words|rebar|smoke) ;; *) die 'expected probe, pci-words, rebar or smoke' ;; esac

root=$(cd "$(dirname "$0")/.." && pwd)
sdk=${NIL_SDK:-"$root/.execute/djinn-runtime/nil-sdk/bin"}
[[ -x $sdk/nilcompiler && -x $sdk/nilinterpreter && -d $sdk/nilstd ]] ||
    die "set NIL_SDK to the directory containing nilcompiler, nilinterpreter and nilstd/"
source_file=$root/code/main.ny
work=$(mktemp -d "${TMPDIR:-/tmp}/vesper-host.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
"$sdk/nilcompiler" --quiet --no-bundle -I "$sdk/nilstd" -o "$work/evidence.nil" "$source_file" "$root/code/vesper/radeon/host_evidence.ny" \
    "$root/code/vesper/radeon/rebar.ny" "$root/code/vesper/radeon.ny"
vm=("$sdk/nilinterpreter" --no-ai --strict-bounds --memory-mode=safe "$work/evidence.nil" --)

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
    # Count bytes before forming little-endian words. Reading dwords with
    # od can silently pad a 61–63 byte header up to 16 words.
    od -An -v -N64 -tx1 -- "$1/config" |
        awk -v aperture="${2:-0}" '
        function dword(at) { return b[at+3] b[at+2] b[at+1] b[at] }
        { for (i=1; i<=NF; i++) b[n++]=$i }
        END {
            if (n!=64) exit 1
            words=dword(0) " " dword(4) " " dword(8) " " dword(12) " " dword(44)
            if (aperture) words=words " " dword(16) " " dword(20)
            print words
        }'
}

# The two raw samples must match, including the address. No address
# enters the Ny adapter or the public event.
aperture_sample() {
    local device=$1 row header
    header=$(pci_words "$device" 1) || return 1
    IFS= read -r -n 80 row < "$device/resource" || return 1
    printf '%s\n%s\n%s\n%s\n%s\n' "$header" "$row" "$(attribute "$device/resource0_resize")" \
        "$(attribute "$device/mem_info_vram_total")" "$(attribute "$device/mem_info_vis_vram_total")"
}

aperture_fields() {
    local -a sample pci
    local start end flags bytes
    [[ $1 == "$2" ]] || return 1
    mapfile -t sample <<< "$1"
    [[ ${#sample[@]} == 5 ]] || return 1
    read -r -a pci <<< "${sample[0]}"
    [[ ${#pci[@]} == 7 && ${pci[5]} =~ ^[0-9a-f]{8}$ && ${pci[6]} =~ ^[0-9a-f]{8}$ ]] || return 1
    # x86-64 identity-translated PCI resources only. Restrict the fields
    # before shell arithmetic and keep the inclusive count in signed range.
    local field='(0x[0-7][0-9a-f]{15})'
    [[ ${sample[1]} =~ ^$field" "$field" "$field$ ]] || return 1
    start=${BASH_REMATCH[1]} end=${BASH_REMATCH[2]} flags=${BASH_REMATCH[3]}
    (( start > 0 && end >= start )) || return 1
    bytes=$((end - start + 1))
    # Assigned, enabled MEM_64 | PREFETCH | MEM with PCI attribute nibble C.
    (( (flags & 0x30103f0f) == 0x0010220c && start % bytes == 0 &&
        (start >> 32) == 16#${pci[6]} && ((start & 0xffffffff) | 12) == 16#${pci[5]} &&
        (start & 15) == 0 )) || return 1
    printf '%s\n%s\n%s\n%s\n%s\n' "${pci[*]:0:5}" "${sample[2]}" "$bytes" "${sample[3]}" "${sample[4]}"
}

if [[ $1 == smoke ]]; then
    "${vm[@]}" smoke
    source "$root/scripts/rebar-host-test.sh"
    exit 0
fi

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
    if [[ $1 == rebar ]]; then
        first=$(aperture_sample "$device") || die 'incomplete BAR0 observation'
        second=$(aperture_sample "$device") || die 'cannot repeat BAR0 observation'
        [[ $gc == "$(block "$device" GC)" && $dmu == "$(block "$device" DMU)" &&
           "$device" -ef "$node/device" && "$node" -ef "$device/drm/$card" &&
           "$device" -ef "/sys/bus/pci/devices/$bdf" &&
           $(readlink "$device/driver" || :) == */amdgpu ]] || die 'DRM binding or IP blocks changed'
        fields=$(aperture_fields "$first" "$second") || die 'unstable or invalid BAR0 observation'
        mapfile -t aperture <<< "$fields"
        [[ ${#aperture[@]} == 5 ]] || die 'incomplete BAR0 fields'
        facts+=("$card" "$bdf" "$gc" "$dmu" "${aperture[@]}")
        continue
    fi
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
