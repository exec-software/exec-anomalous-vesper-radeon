# ADR 0008 — Render the Uniscreen display list on a hosted Radeon

Accepted on 2026-12-28 for Linux development.

## Context

The freestanding [PCI classifier](0006-vesper-discovery.md) can identify
a controller. The native kernel has no qualified Radeon submission queue,
memory isolation or recovery path yet. We need to exercise the real desktop
on the reference GPU while keeping firmware scanout available at boot.

## Decision

The opt-in Linux transport links the exact Ny/Matrix object produced by
the Anomalous image build and its pinned freestanding runtime. The host
executes trusted build outputs in its own process. The caller must control
the assembled source tree and build directory. No external display lists,
shader paths or guest binaries are accepted as runtime arguments.

The [Rust adapter](../../code/host/main.rs) implements the same private
imports and uses the [workspace service's own types](https://github.com/exec-software/exec-anomalous-vessels-workspace-service/blob/baeda38b4f95ba81f7129bce348cab578eebd694/src/uniscreen_raster.rs)
for validation, outline coverage and the reference rasterizer. Sharing
those Rust types avoids a second geometry decoder or a new public ABI.
The [C bridge](../../code/host/device.c) owns one host GL context and
SDL events. The Ny presenter still owns commands, gestures, settings,
desks and animation. Its display query at index 12 returns 1 for an active
Radeon context or 2 for the explicit Mesa software run. All PCI and EDID
observations are absent in this transport.

The [packet builder](../../code/host/scene.rs) bins at most 1,792 operations
into 64 × 48 tiles of 16 × 16 pixels. Each tile retains display order.
A 3,073-word offset table includes a sentinel. Each following word selects
one of the 64-byte commands. Each command has four vectors.

| Field | Meaning |
| --- | --- |
| Position | Signed shape geometry in pixels, or the mask bounds of a glyph |
| Ink | RGB8 channels and the workspace tag |
| Clip | Inclusive left and top, exclusive right and bottom |
| Metadata | Group, opacity, a shape argument and a reserved zero |

The shape argument holds radial opacity, the line coverage threshold or
the glyph's word offset. Reuse the session's outline coverage until a new
glyph is needed. Evict between frames above one million words or when a
worst-case frame could exceed the allocation limit. A 96-pixel glyph fits
in 104 × 144 words. An immutable table supplies 193 square roots and
4,096 rounded squared-radius reciprocals.

One [compute invocation](../../code/host/paint.comp) owns each output pixel.
It composites the implicit base and up to 24 explicit groups. It applies
opacity once per group, after overlapping shapes. When requested, run the
background, [two filter axes](../../code/host/blur.comp) and foreground
separately. Match the integer rounding after each axis. Explicit barriers
order buffer reads, presentation and test downloads.

## Consequences

An interactive session transfers the finished GL buffer into a texture
and blits it to SDL. Expose uses the last complete texture. Only verification
reads pixels back for row comparison. The host still bins shapes and
prepares fractional glyph coverage. The fixed 1024 × 768 surface, host
allocations, OpenGL dependencies and lack of process isolation limit this
adapter to trusted development builds. Rendering here provides no authority
to access physical registers, change display mode or replace Threshold.

## Verification

Follow the [hosted checks](../../readme.md#render-uniscreen-on-linux).
Require exact RGB8 agreement for every frame, opaque alpha and the expected
scene landmarks. Exercise an empty frame, extreme clipped geometry, the
last layer, blur, animated reversal, pointer resize, palette, themes and
live particles. Check that forcing software fails the hardware check.
Compare matching card captures with QEMU. Confirm that focus loss cancels
a held drag and expose preserves the last frame without new guest input.
