# ADR 0016 — Pack queue RGB in the paint shader

Accepted 2026-12-28 for the Linux Uniscreen queue.

## Context

The [queue](0009-render-queued-uniscreen-scenes.md) returns a 1024 × 768
RGB8 image. Previously, after each GPU readback the host converted
786,432 RGBA words into a second private 2,359,296-byte vector. It then
read the vector again to publish aligned atomic words. The guest already
specifies the required byte order. Blur and the linked renderer still
need one RGBA word per pixel.

## Decision

Keep the 3 MiB output allocation. In the last queued
[paint pass](../../code/host/paint.comp), store packed RGB8 first and
then a private plane of alpha bytes. Select this layout with a uniform.
The pass before blur and every linked pass keep interleaved RGBA.
SDMA startup clears continue to check all four bytes of each marker.

Each 16 × 16 workgroup stages its pixels in 256 shared words. All lanes
take the same uniform branch before the barrier. After the barrier the
first lane of each horizontal group of four owns three consecutive RGB
words and one alpha word. With four pixels numbered 0 through 3, the
little-endian byte order is as follows.

| Word | Bytes from low to high |
| --- | --- |
| RGB 0 | R0 G0 B0 R1 |
| RGB 1 | G1 B1 R2 G2 |
| RGB 2 | B2 R3 G3 B3 |
| Alpha | A0 A1 A2 A3 |

A row is a multiple of both four and sixteen pixels. Each group stays
within a tile and a row. The RGB prefix occupies words 0 through 589,823.
The 196,608 alpha words follow it. Neither plane needs padding.

Keep the existing Linux Rust adapter for its shared workspace types and
atomic VRQ1 stores. Its [verification path](../../code/host/queue.rs)
compares the actual RGB words against CPU rows and checks every alpha
byte for opacity. Only the RGB prefix reaches the shared queue, after
the existing [Ny release checks](0015-drive-readback-lifetime-in-ny.md)
and request and receipt checks. The shader has no access to the queue.

## Tradeoffs

This removes a full conversion pass and 2.25 MiB of host scratch per
renderer. It adds 1 KiB of shared storage per workgroup and one barrier
in the final queue pass. Folding conversion into host publication also
saves the scratch vector but leaves channel packing on the CPU. The
chosen layout works with both GL and SDMA readback. It preserves the
3 MiB copy and both packet profiles. A shorter transfer would require
separate guest and driver qualification.

## Verification

Run the [queue](../../readme.md#render-a-booted-uniscreen-guest) and
[SDMA](../../readme.md#use-the-8060s-copy-engine) checks. Exercise the
[color and guard checks](../../code/host/queue_test.py) with and without
CPU verification. Check the first and last rows, repeated updates, blur,
unchanged bytes around the payload, refusal and recovery. Also run the
linked Radeon and Mesa comparisons. Time from packet construction to
publication and record the portion after readback separately. Exclude
the CPU reference renderer from timings.

Build the same queue renderer from the standalone and pinned driver paths
with the same toolchain. Compare the binaries. The build maps Rust source
paths for the driver, workspace rasterizer and standard library to stable
diagnostic paths so a different checkout root does not affect these tests.
