# ADR 0019 — Render Ember tide as a canvas source

Accepted 2026-12-30 for the linked and queued Uniscreen renderers.

## Context

A moving canvas must survive a switch from Radeon to CPU rows, including
a withdrawal during a frame. A separate host animation clock would make
the replayed backdrop jump. Describing each pixel with ordinary primitives
would exceed the bounded display list.

## Decision

Oculus owns source selection, motion and theme in Ny. The existing Rust
[linked adapter](../../code/host/main.rs) forwards the phase and theme
through a private import to the same workspace primitive constructor that
the booted guest uses. For a [queued scene](0009-render-queued-uniscreen-scenes.md),
the shared workspace decoder validates the record before the host prepares
a GPU packet.

Tag 4 is one opaque Ember tide background. The first two signed coordinates
hold a phase from 0 through 511 and a light flag of 0 or 1. Both remaining
coordinates and all three colour bytes must be zero. The command can only
occupy slot zero of the implicit base. The wire record remains 12 bytes.
No shader source, pointer, clock or GPU address crosses this interface.

The [packet builder](../../code/host/scene.rs) assigns the command to all
3,072 tiles, charging each against the usual queue budget. The existing
[paint pass](../../code/host/paint.comp) evaluates the field with integer
arithmetic at each pixel. Layers, blur, RGB8 packing and readback follow
the regular path. No extra texture or pass is needed.

## Consequences

One cheap record still represents a full screen of work. Limiting the
background to one invocation per pixel bounds that cost. The workspace
maintains an integer CPU implementation for immediate replay. Changes
to either implementation must preserve their exact agreement. A host
built with an older command decoder will refuse the new record, so ship
the corresponding workspace, Oculus and Vesper revisions together.

## Verification

Run the [linked checks](../../readme.md#render-uniscreen-on-linux) on
Radeon and Mesa. Compare all RGB bytes and alpha at phases 0 and 511
in both themes. Select Ember tide in Canvas, check the blurred inlay,
advance one tick, pause and switch theme. Verify the first command's
phase and light flag so a missed source change cannot pass on pixel
agreement alone.

Run the [queue checks](../../readme.md#render-a-booted-uniscreen-guest)
with both renderers. Repeat the initial phase after the four edge cases
and require identical pixels. Reject invalid phase, theme, colour, group,
position and duplicate records before publishing a frame.
