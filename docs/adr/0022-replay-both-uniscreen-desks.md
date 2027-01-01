# ADR 0022 — Replay both Uniscreen desks

Accepted 2026-12-31 for the linked Uniscreen host. Extends
[ADR 0021](0021-replay-an-applied-canvas-profile.md).

## Context

A linked Oculus object can restore its saved cards before the first
presentation. Both rasterizers could agree on every pixel while drawing
the factory arrangement, swapping the two desks or losing the hidden
card when an edit is made. A driver test needs evidence of the initial
geometry as well as the edits the desktop publishes.

## Decision

Use the existing Rust [host adapter](../../code/host/main.rs) for the
private Ny import and the completion handshake. The adapter owns both
sides of the link to the freestanding guest. The Ny desktop continues
to decide what is an edit.

Read `ANOMALOUS_RADEON_DESKS` once as four comma-separated decimal
integers. Display words 14–17 carry Workspace's snapshot and right
rectangle followed by Input's snapshot and right rectangle. Each
rectangle has ten bits apiece for x, y, width and height. Snapshot bits
40–43 hold the two instrument kinds, bits 44–45 the layout, bit 46 Home,
bit 47 the selected instrument and bits 48–57 the split position.
The [validator](../../code/host/desks.rs) rejects either desk's
out-of-bounds cards, duplicate instrument kinds, inconsistent divider
or Home state, and unused high bits. An invalid pair restores neither
desk. The Canvas seed and renderer metadata occupy independent slots.

`exec_anomalous_vessel_workspace_desks_profile` accepts all four words
or returns zero without disturbing an earlier valid edit. A successful
call returns one. After a successful draw and any requested pixel
comparison, publish the last staged change as a single
`workspace.desks_applied` record with the frame sequence and all four
decimal words. A repeated arrangement emits nothing.

## Consequences

This is a replay facility. It has no storage authority. The GPU queue
and scene format stay unchanged. The adapter must track the workspace
service's private validation rules. When both seeds are valid, the
linked check exercises the desks against the supplied Canvas. Run the
Canvas-only and unseeded checks separately to cover their input paths.

## Verification

Run the [linked checks](../../readme.md#replay-a-saved-arrangement)
on Mesa and Radeon. The example positions four cards on two desks. The
[replay](../../code/host/verify.rs) checks the free card layer rectangles
and stacking order before comparing every pixel. Shift+Right changes the
right Input card from 422 to 432 pixels wide on frame three. Ctrl+Z
restores the original pair on frame four. Boot and tab changes emit no
edits. The standalone validation tests also cover truncated input,
rectangle limits and all 8,192 layout, Home and divider combinations.
