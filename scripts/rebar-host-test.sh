# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Sourced only by amd-display.sh smoke. No device or adapter is required.
fixture=$work/device
mkdir "$fixture"
{
    printf '\x02\x10\x86\x15\x02\x00\x00\x00\xd1\x00\x80\x03\x00\x00\x80\x00'
    printf '\x0c\x00\x00\x00\x30\x00\x00\x00'
    printf '%020d' 0 | tr '0' '\0'
    printf '\x3c\x10\x01\x8d'
    printf '%016d' 0 | tr '0' '\0'
} > "$fixture/config"
echo '0x0000003000000000 0x0000003fffffffff 0x000000000014220c' > "$fixture/resource"
echo 000000000001ff00 > "$fixture/resource0_resize"
echo 00000000000001fe > "$fixture/resource2_resize"
echo 68719476736 > "$fixture/mem_info_vram_total"
echo 68719476736 > "$fixture/mem_info_vis_vram_total"
first=$(aperture_sample "$fixture")
second=$(aperture_sample "$fixture")
fields=$(aperture_fields "$first" "$second")
mapfile -t observed <<< "$fields"
run=( "${vm[@]}" rebar )
adapter=( card1 0000:01:00.0 11/11.5.1/0x0 271/3.5.1/0x0 )
expected='{"schema":1,"event":"vesper.radeon.aperture","bar":0,"supported_sizes":130816,"assigned_bytes":68719476736,"programmed_encoding":-1,"vram_bytes":68719476736,"visible_bytes":68719476736,"measured":true,"qualified":false}'
actual=$("${run[@]}" "${adapter[@]}" "${observed[@]}")
[[ $actual == "$expected" ]] || die "unexpected aperture report $actual"
refuse_aperture() {
    local status=0
    "${run[@]}" "${adapter[@]}" "$@" > "$work/refused" 2>"$work/reason" || status=$?
    [[ $status == 1 && ! -s $work/refused ]] && grep -q '^Vesper Radeon host probe failed:' "$work/reason" ||
        die 'expected a controlled refusal without an event'
}
refuse_aperture "${observed[@]}" "${adapter[@]}" "${observed[@]}"
refuse_aperture "${observed[0]/8d01103c/ffffffff}" "${observed[@]:1}"
for invalid in - 00000000000001fe 000000000000ff00 000000000001ff0g 000000001001ff00 100000000001ff00; do
    refuse_aperture "${observed[0]}" "$invalid" "${observed[@]:2}"
done
for invalid in 0 68719476737 068719476736 9223372036854775808 -1; do
    refuse_aperture "${observed[@]:0:4}" "$invalid"
done
refuse_aperture "${observed[@]:0:3}" 268435456 536870912
refuse_aperture "${observed[@]:0:2}" 268435456 68719476736 536870912
partial=$("${run[@]}" "${adapter[@]}" "${observed[@]:0:2}" 268435456 68719476736 268435456)
[[ $partial == *'"assigned_bytes":268435456,'* && $partial == *'"visible_bytes":268435456,'* ]] ||
    die 'expected a partial aperture'
for changed in "${first/0014220c/2014220c}" "${first/0014220c/1014220c}" \
    "${first/0014220c/0014020c}" "${first/0000000c/00000004}" "${first/00000030/00000020}" \
    "${first/0x00000030/0x80000030}" "${first/0000003f/0000002f}"; do
    if aperture_fields "$changed" "$changed" >/dev/null; then die 'accepted a bad BAR0 range'; fi
done
echo 000000000001fe00 > "$fixture/resource0_resize"
if aperture_fields "$first" "$(aperture_sample "$fixture")" >/dev/null; then die 'accepted a changed sample'; fi
for size in 63 62 61 32 0; do
    truncate -s "$size" "$fixture/config"
    if aperture_sample "$fixture" >/dev/null; then die 'accepted a short PCI header'; fi
done
echo 'Radeon aperture collector and refusal checks passed'
