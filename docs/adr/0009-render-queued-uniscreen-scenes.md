# ADR 0009 — Render queued Uniscreen scenes from QEMU

Accepted on 2026-12-28 for Linux development.

## Context

The [linked desktop](0008-render-uniscreen-on-a-hosted-radeon.md) exercises
the shaders with a trusted Ny object on Linux. A booted desktop also needs
to exercise the task, supervisor, real guest input, scanout and recovery
when the GPU path stops responding. Physical Radeon resource ownership
and reset are still open gates.

## Decision

Use a private VRQ1 queue between the Q35 development image and a separate
[headless renderer](../../code/host/queue.rs). The launcher passes a fresh
4 MiB Linux memfd to the renderer and to QEMU's ivshmem-plain device. The
[Linux mapper](../../code/host/queue.c) requires a fixed length and seals
against shrinking, growing or changing seals. The renderer has no guest
executable, guest memory handle or QEMU control socket.

The following byte offsets are fixed. Control words are little-endian u32.
All shared accesses use aligned atomic words. Each side writes its payload
before its release store. Its peer acquires that publication before reading.

| Offset | Owner | Value |
| --- | --- | --- |
| 0 | Host | Publish `VRQ1` last, after opening the selected renderer |
| 4, 8, 12 | Host | Version 1, 4,194,304 bytes, provider 3 for Radeon or 4 for explicit software Mesa |
| 16 | Guest | Request sequence, starting at 1, one outstanding request |
| 20 | Host | Completed sequence, published last |
| 24 | Host | Status 1 for a complete frame, 2 for refusal |
| 28 | Neither | Reserved zero |
| 32, 36, 40, 44 | Guest | Operation count, explicit layer count, active blur boundary, payload bytes |
| 4096 | Guest | Explicit layers followed by operations, 12 bytes per record |
| 32768 | Host | Top-first RGB8, 1024 × 768 pixels without row padding |

Start with a zeroed header. Require consecutive sequence numbers without
wrap, 1–1,792 operations, at most 24 layers and a blur index from zero
through the explicit layer count. Zero disables blur. Copy the exact payload
of at most 21,792 bytes into owned memory. The workspace rasterizer's
`composition::decode_scene` rebuilds and checks those records before the
host bins the scene. Coordinates, colours and tags carry no addresses,
shader programs or hardware commands.

Use the [same packet builder](../../code/host/scene.rs) and fixed compute
programs as the linked renderer. Charge each visible operation for the
number of clipped tiles it touches, up to 262,144 references per frame.
Each reference covers at most 256 pixels per paint pass. Blur adds at most
one extra paint pass and two fixed-size filter passes. Charge glyph coverage
even on cache hits, up to 1,048,576 words per frame. Retain at most that
many cached words into the next frame. Reject an over-budget packet before
GL submission. One thread owns the unshared context for the session.

## Consequences

A full frame incurs GPU readback and a 2,359,296-byte shared transfer.
The GPU remains under Linux control. The guest decides when to commit
the returned pixels to its framebuffer. A malformed request, excessive
work, GL failure or comparison mismatch yields refusal and ends this
renderer. The guest can also retire a stalled session and replay its
pending scene locally. A resumed renderer can finish its in-flight work,
but the guest ignores that late completion. Each new session needs a fresh
region. This private development transport establishes no physical Radeon
mapping, DMA isolation, mode setting or hardware reset capability.

## Verification

Run both [headless queue checks](../../readme.md#render-a-booted-uniscreen-guest).
The [host tests](../../code/host/queue_test.py) check missing seals, wrong
size, a used header, software in hardware mode, malformed requests, skipped
and replayed sequences, both work limits and consecutive RGB8 readbacks.
The launcher sets `ANOMALOUS_RADEON_QUEUE_VERIFY=1` for headless runs to
require opaque pixels and exact agreement with the workspace CPU renderer.
Compare the actual QEMU output with a CPU boot, pause the renderer, require
guest recovery and confirm the late frame cannot replace that recovery.
Run the existing hosted checks to cover the linked entry point as well.
