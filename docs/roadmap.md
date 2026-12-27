# Vesper Radeon roadmap

## Available

- Freestanding Ny classification of one redacted PCI observation.
- A Linux evidence collector and deterministic hardware-independent tests.
- Separate outcomes for a virtual display, an AMD family match, the
  reference board, disabled memory decode and ambiguous observations.

## Before the first display handoff

1. Bind the selected PCI function to the actual boot surface. Verify the
   mapped extent, format, stride, firmware state and display IP revision.
2. Establish revocable access and memory isolation. Keep the inherited
   output available for recovery. Verify register reads on a dedicated rig.
3. Validate connector state, timing and a test-only plane description.
   Prove a bounded flip and rollback before taking over a visible output.

Rendering acceleration and compute require separate qualification.

See [ADR 0006](adr/0006-vesper-discovery.md) and the
[upstream kit roadmap](https://github.com/exec-software/exec/blob/610ead39ee131492a4c01c27546c0d43852876f5/docs/roadmap.md).
