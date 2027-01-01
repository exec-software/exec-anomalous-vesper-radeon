# ADR 0021 — Replay an applied Canvas profile

Accepted 2026-12-31 for the linked Uniscreen host. Extends
[ADR 0020](0020-select-ember-tide-colours-in-the-paint-pass.md).

## Context

The same Ny object drives the booted desktop and the linked Linux
renderer. Oculus can now restore Canvas settings at launch and explicitly
mark applied changes. A preview or animation can produce identical pixels
without changing a preference. Pixel comparison alone cannot verify when
the desktop commits a change.

## Decision

Mirror the private workspace imports in the existing Rust
[host adapter](../../code/host/main.rs). This is the boundary that owns
the linked object's ABI, render completion and test input. Oculus keeps
the policy for applying or discarding settings in Ny.

At startup, read `ANOMALOUS_RADEON_CANVAS` once as a decimal integer.
Return the [validated word](../../code/host/canvas.rs) through display
slot 11. Missing or invalid input returns zero for the desktop defaults.
The high half is `0x4341`. Bits 15 and 14 hold the light and motion flags.
Bits 13–12 and 11–10 carry the source and palette, each in 0 through 2.
Bits 9–1 hold the phase. Bit 0 is zero.

`exec_anomalous_vessel_workspace_canvas_profile` accepts one valid word
for the next presentation and returns 1. Invalid input returns 0 and
leaves any pending word alone. After drawing and any requested pixel
comparison succeed, consume the pending word once and print a
`workspace.canvas_applied` record with the guest frame number and profile.
Fixture renders have no input or guest frame number.

## Consequences

This provides deterministic replay without filesystem access for profile
storage. The linked process forgets its state at exit. The queue renderer
stays independent of the profile format. The linked adapter must keep
its validation in sync with the workspace service. A seeded check uses
a shorter input sequence because the normal scene marks assume factory
settings. Both runs are needed for coverage.

## Verification

Run the [linked smoke and reference checks](../../readme.md#render-uniscreen-on-linux)
with the variable unset and again with `ANOMALOUS_RADEON_CANVAS=1128344574`.
The checks test all 65,536 low halves and refuse invalid tags and wide
values. The [seeded sequence](../../code/host/verify.rs) expects no
event on the first frame, the light bit toggled on the second, then the
original word on the third. Each frame must match the CPU rasterizer.
