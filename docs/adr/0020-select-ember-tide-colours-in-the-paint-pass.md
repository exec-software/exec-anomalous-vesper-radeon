# ADR 0020 — Select Ember tide colours in the paint pass

Accepted 2026-12-30 for both hosted Uniscreen renderers. Extends
[ADR 0019](0019-render-ember-tide-as-a-canvas-source.md).

## Context

The original effect has one colour treatment for each theme. A desk
should be able to switch palettes without changing the animation phase,
loading shader code, or losing the selected colours during CPU replay.
Existing Ember tide scenes must retain their appearance.

## Decision

Give the third signed coordinate of tag 4 a meaning. Bytes 4 and 5 of
the 12-byte record encode a little-endian selector. Copper is 0, Lagoon
is 1 and Iris is 2. The phase and light flag keep their positions.
The last coordinate and the colour bytes remain zero. The background
still occupies slot zero of the implicit base only.

The [linked host](../../code/host/main.rs) retains the original two-argument
import for Copper and passes new three-argument calls to the workspace
constructor. Out-of-range local choices fall back to Copper. The workspace
decoder rejects noncanonical queue records, including invalid selectors.

The [paint shader](../../code/host/paint.comp) evaluates the same field
for all three palettes. The selector in `pos.z` only changes the signed
RGB coefficients applied before dithering and clamping. Motion, blur,
tile references and readback keep their previous behavior.

## Consequences

The selector costs no extra bytes, texture or render pass. Existing
zero-filled records still produce Copper. An earlier queue decoder
refuses the new nonzero selectors. Deploy the corresponding workspace
and Vesper updates together. Each palette adds coefficients in both the
GPU shader and the reference implementation, with exact pixel agreement
required for both themes.

## Verification

Run the [linked checks](../../readme.md#render-uniscreen-on-linux) and
[queued checks](../../readme.md#render-a-booted-uniscreen-guest) on
Radeon and Mesa. At phases 0 and 511, the three palettes and two themes
produce twelve distinct RGB images. Compare every pixel and alpha with
the CPU reference. The queue test repeats the first Copper frame after
Iris, checks byte equality and rejects negative and unknown selectors
and a nonzero reserved coordinate. Compare the four original Copper
captures against the previous driver with the same guest object.
