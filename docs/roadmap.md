# Vesper Radeon roadmap

## Available

- Freestanding Ny classification of one redacted PCI observation.
- A [Resizable BAR policy](adr/0023-check-the-radeon-memory-aperture.md)
  that checks the assigned BAR0 range against the supported sizes and
  any independent control readback. Linux can report the measured BAR0
  and visible VRAM through a double-sampled, read-only collector.
  A sizing query can suggest growth within a host ceiling.
- A [freestanding resize transaction](adr/0024-retain-both-apertures-through-recovery.md)
  with independently checked readback, rollback and quarantine. The only
  adapter is a simulated owner. Physical changes require a kernel resource
  manager that can fence and reconcile a real device and both reservations.
- A Linux evidence collector and deterministic hardware-independent tests.
- Separate outcomes for a virtual display, an AMD family match, the
  reference board, disabled memory decode and ambiguous observations.
- [Hosted Uniscreen composition](adr/0008-render-uniscreen-on-a-hosted-radeon.md)
  with a Radeon compute path, an explicit Mesa reference, and full-frame
  comparisons against the guest CPU rasterizer.
- [Queued QEMU scenes](adr/0009-render-queued-uniscreen-scenes.md) from
  the booted desktop. A size-sealed Linux transport returns RGB8 to the
  guest, which can retire the queue and keep presenting through the CPU.
- [SDMA 6.1.1 readback](adr/0010-submit-radeon-sdma-copies.md) on the 8060S
  using a freestanding Ny packet and Linux-managed GPU resources.
- [Guest copy selection](adr/0011-bind-guest-sdma-requests-to-private-slots.md)
  with two immutable private command buffers and per-scene receipts.
- [Per-copy mappings](adr/0012-scope-radeon-mappings-to-a-copy.md)
  planned by freestanding Ny. Five separate objects share one guarded VA
  reservation. The host removes all three active mappings before readback.
- [Guest address translation](adr/0013-translate-sdma-addresses-in-the-guest.md)
  with exact GPU virtual addresses, verbatim packet installation and
  command-page receipts in the optional SDM2 profile.
- [Ny transfer sequencing](adr/0015-drive-readback-lifetime-in-ny.md)
  for both SDMA profiles. Each CPU readback mapping lasts one copy.
  A lost CPU release acknowledgement retires the renderer before publication.
- [GPU packing for queued scenes](adr/0016-pack-queue-rgb-in-the-paint-shader.md)
  in the final paint pass. The renderer publishes the RGB8 prefix of
  private staging directly after validation. SDMA still copies 3 MiB.
- [Optional completion hints](adr/0017-hint-queue-completion.md) from
  the Linux renderer. A guest can recheck a published result before its
  next timer tick. Lost hints leave the existing recovery path intact.

## Before native GPU rendering

Continue measuring submission, fence waits, mapping, staging and
publication separately. Measure the cost of moving the private alpha
plane before changing the guest packet or its guarded ranges. The hosted
proof observes amdgpu acknowledgements and keeps one transfer outstanding.
Prove hardware isolation and revocation, a bounded submission
queue, completion and timeout recovery on dedicated hardware. Reuse the
hosted comparison scenes for native readback. Preserve CPU presentation
until recovery and device withdrawal have both been demonstrated.

## Before the first display handoff

1. Bind the selected PCI function to the actual boot surface. Verify the
   mapped extent, format, stride, firmware state and display IP revision.
2. Establish revocable access and memory isolation. Keep the inherited
   output available for recovery. Verify register reads on a dedicated rig.
3. Validate connector state, timing and a test-only plane description.
   Prove a bounded flip and rollback before taking over a visible output.

Both Linux transports leave all three native handoff steps open. The
QEMU queue exercises deadlines and stale completions on a virtual device.
Native qualification still requires real device isolation and recovery.

See [ADR 0006](adr/0006-vesper-discovery.md) and the
[upstream kit roadmap](https://github.com/exec-software/exec/blob/610ead39ee131492a4c01c27546c0d43852876f5/docs/roadmap.md).

## SDK compatibility

The [aperture builds](adr/0026-select-the-nil-scalar-assembler-profile.md)
use the NIL assembler's general-registers-only profile when available.
Older SDKs still use Clang 18 on generated LLVM IR. Keep the independent
instruction checks and qualify each exact object and runtime pair at
the final guest link.

The pinned freestanding SDK can build the packet policy today. Compiling
Ny logical expressions also exposed a missing checked Boolean helper.
The [runtime repair](https://github.com/exec-software/exec-nilf-runtime-freestanding/pull/1)
includes a high-address link test. Repeat the symbol and policy checks
when the assembled OS adopts that runtime.
