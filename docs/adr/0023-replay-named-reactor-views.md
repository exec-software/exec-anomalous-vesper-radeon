# ADR 0023 — Replay named Reactor views

Accepted 2027-01-01. Extends [ADR 0022](0022-replay-both-uniscreen-desks.md).

## Context

Oculus can now read a named view before its first presentation and edit
one slot without disturbing either live desk. The linked renderer needs
the same launch words and frame boundary as the booted desktop. Without
a separate Views input, a linked test could exercise only an empty tree.

## Decision

Keep this in the existing Rust host adapter. It supplies the private Ny
imports and knows when both rendering and the optional CPU comparison
have succeeded. The Ny object owns the tree and editing behavior.

Read `ANOMALOUS_RADEON_VIEWS` once as 24 comma-separated decimal words.
Validate the full collection before exposing display words 18–41. Each
slot holds a snapshot and right rectangle from ADR 0022, then two packed
name words. A name contains up to 20 symbols. Each word stores ten
six-bit tokens from the low end. Letters use 1–26, space uses 27 and
digits use 29–38. The rest must be zero. Reject leading, trailing or
repeated spaces and nonzero fields after padding.

Slots 0–1 and 2–3 are the Workspace and Input child pairs. An occupied
second child requires the first and a distinct name within that pair.
Slots 4 and 5 are independent project roots. The same name can occur
under different apps or at different levels. An empty slot has four
zeros. Invalid launch data yields an empty collection without changing
the Canvas or Desks inputs.

`exec_anomalous_vessel_workspace_views_profile` stages one slot and
returns one on success. A second edit before presentation is rejected.
Clearing the first child moves its sibling into the gap. Removing a root
leaves every other slot intact. After presentation publish only a changed
collection in `workspace.views_applied` with the frame sequence and all
24 words. Preserve the immutable launch copy throughout the run.

## Consequences

This provides linked replay without storage rights or new rendering
commands. The host duplicates the supervisor's validation and compaction
rules and must track future changes to them. A QEMU queue renderer
receives a finished scene and has no access to this launch input.

## Verification

Follow the [replay example](../../readme.md#replay-named-reactor-views).
The standalone desk tests check invalid names, holes, duplicate names,
pending edits, compaction and independent roots. In the linked desktop,
recall the example, resize a card and replace the named view. Confirm
one Views event after replacement and no Views event on initial recall.
