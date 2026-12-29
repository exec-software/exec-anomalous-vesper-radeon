# ADR 0015 — Drive Radeon readback lifetime in freestanding Ny

Accepted 2026-12-28 for the hosted Radeon 8060S renderer.

## Context

The [guarded layout](0012-scope-radeon-mappings-to-a-copy.md) restricted
GPU access to one transfer. Both destinations kept CPU mappings for the
entire session. Correctness depended on waiting before dereferencing
those pointers. Linux adapter code also controlled ordering and rollback.

## Decision

The hosted Vesper renderer runs one [freestanding Ny policy](../../code/vesper/radeon/sdma_transfer.ny)
for the two startup probes and all subsequent SDM1 and SDM2 copies.
The QEMU guest still selects the slot and, for [SDM2](0013-translate-sdma-addresses-in-the-guest.md),
supplies the final packet and mapping records.

In mode 2, input words 10 through 13 carry completed copies, ticket, frame
size and slot. The first two copies have ticket zero. Later tickets equal
the completed count minus one and fit a nonzero 32-bit word. The low bit
of the completed count selects the slot. Require a 3 MiB frame.

The entry calls `exec_anomalous_vesper_radeon_sdma_operate` synchronously
with a step and slot. Only a return of one acknowledges the operation.

| Step | Operation |
| --- | --- |
| 1–3 | Map the source, selected destination and command page for SDMA |
| 4–6 | Submit, wait for the fresh fence and check for reset |
| 7–9 | Unmap the command page, destination and source in reverse order |
| 10 | Map only the selected destination for CPU access |
| 11 | Copy into private renderer staging |
| 12 | Release the CPU mapping |

The adapter retains the handles, pointers and fence. It independently
checks the slot and admissible operation at each call. Command pages have
separate short CPU mappings during installation. A successful Ny return
alone cannot advance a receipt. Require a complete trace, no failed
operation and no outstanding ownership before publishing pixels.

A failed GPU map releases only the acquired prefix in reverse order.
A failed staging operation still requires a single CPU release. Neither
rollback can publish a result. Uncertain submission, completion or
release leaves final reclamation to Linux at process exit. Even if
staging succeeded before an unmap error, the shared pixels and receipt
must remain at the previous frame. The guest retires its queue and replays
the affected scene locally.

## Tradeoffs

Per-copy CPU mapping adds calls and can incur page faults. It removes
long-lived destination pointers and makes the transfer policy testable
outside Linux. The C checks deliberately duplicate the legal step order
at the device boundary. Both sides must evolve together. These checks
observe libdrm results. They cannot certify physical isolation or native
display takeover.

## Verification

Follow the [SDMA instructions](../../readme.md#use-the-8060s-copy-engine).
Run the strict VM and native policy smoke, then simulated DRM. Cover
malformed callbacks, incomplete traces, both slots, null CPU addresses,
rollback and lost release results. On the reference board run both
profiles. Three test renderers withhold a fence, final GPU unmap and CPU
unmap acknowledgement on the second guest scene. Each must preserve the
first result and recover through five matching CPU scanouts. The ordinary
renderer must still match the reference desktop and ignore a late reply.
