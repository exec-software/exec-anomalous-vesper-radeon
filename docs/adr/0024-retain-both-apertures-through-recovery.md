# ADR 0024 — Retain both apertures through recovery

Proposed for the private x86-64 Radeon owner contract on 2027-01-01.

## Problem

A [size proposal](0023-check-the-radeon-memory-aperture.md) does not secure
a bridge window, disconnect scanout, fence DMA or preserve the old mapping.
A lost reply can follow a successful write. Reusing either extent before
reconciling the device and the resource manager can corrupt another owner.

## Decision

The freestanding driver decides the sequence. The kernel owner reserves,
fences and revalidates every step. No hardware backend ships in this change.
The Linux collector cannot enter this transaction. Its measured aperture
has no independent programmed encoding or exclusion lease.

### Before entry

Use the private [C interface](../../code/host/resize.h) with the matching
freestanding runtime. Serialize the entire invocation on one binding.
Pin an immutable request and retain a separate readback. The 22 signed
64-bit fields have the following meanings.

| Words | Meaning |
| --- | --- |
| 0–5 | [ADR 0006](0006-vesper-discovery.md) fields with the entire low 16-bit PCI command in word 1 |
| 6–10 | BAR index, supported size mask, independent control encoding, assigned bytes, 64-bit prefetchable memory indicator |
| 11–13 | Required bytes, approved exact bytes and approved bus base |
| 14–15 | Resource manager's assigned base and independent hardware BAR base |
| 16–17 | Parent window bus base and length |
| 18–21 | Positive function incarnation, positive lease generation, guard bits and positive one-shot approval ID |

The owner attests all twelve guards defined in the header. It holds
exclusive access and an independent recovery display. Scanout is detached,
the display and DMA engines are idle, new submissions are blocked, all
clients have unmapped, DMA is fenced and interrupts are masked. The original
extent, approved extent and common parent reservation are held together.
The binding covers the function and parent identities and both reservations.
The approval covers exactly this request and expires after one attempt.
An owner must retain its exclusion across check and effect, including
recovery and the final result. These words belong to a trusted kernel
owner. An application cannot construct authority by supplying them.

Require command `0x0402` before entry. Memory decode is enabled, INTx
is disabled and bus mastering and I/O decode are off. The existing
reference identity, capability and control must agree with the independent
assignment. Require the smallest supported growth meeting the byte request,
at the exact approved base and size. Accept disjoint relocation or growth
at the original base. Both naturally aligned spans must fit the same
1 MiB-aligned window below 2^52. The owner must check actual platform
limits, collision freedom, exclusive bridge ownership and all other
resources independently.

### Transaction

`exec_anomalous_vesper_radeon_resize_word` selects the frozen request
(source 0) or a coherent live snapshot (source 1). The latter must come
from a successful `resize_observe`. The owner must drain all prior effects,
check identity, read back both hardware and resource allocations and freeze
the complete observation. A timeout cannot count as a completed fence.
Only the command, programmed encoding, assigned length and the two bases
may change. All other fields must match exactly.

`exec_anomalous_vesper_radeon_resize_step` receives an action, the lease
generation and one-shot approval. It may operate only on the pinned
endpoints. It must compare the entire current binding, expected prior
state, guard bits and unconsumed approval under the exclusion lock before
each effect. It acknowledges success with 1. All calls must be bounded.
Only the owner knows the actual register sequence.

1. Require an exact fresh original snapshot. Disable memory decode and
   confirm command `0x0400` with the original geometry.
2. While decode is off, request the reserved target. Confirm its control,
   hardware base and independent assigned range together.
3. Enable memory decode alone and confirm the exact target with command
   `0x0402`. Request a final seal of that assignment.

A failed forward acknowledgement never commits. Observe again before
deciding whether rollback is safe. Disable a verified active target before
restoring the original. A partially applied geometry is recoverable only
during the apply step with decode off, when every hardware field belongs
to a pinned endpoint and the resource manager still names one complete
endpoint. Confirm restoration before enabling memory, then confirm the
original state once more and seal it. Never retry an unacknowledged
rollback or terminal seal.

### Receipts and quarantine

| Receipt | Meaning |
| --- | --- |
| `resize_refused` | No mutating step requested |
| `resize_committed` | Exact new endpoint verified and sealed |
| `resize_restored` | Original endpoint verified and sealed after an attempted change |
| `resize_quarantine` | Keep the device fenced and both reservations unavailable |

A seal records a decision under exclusion. It cannot publish the result
or release either reservation. The owner compares the returned receipt
with the seal before any release or change of generation. A lost
acknowledgement may leave a valid seal with an unknown caller outcome.
A missing, conflicting or unrecognized receipt also requires quarantine.
Neither a stale generation nor an inconclusive observation permits
another hardware action. A refusal conveys no right to release an existing
owner's resources. A fresh owner must reconcile quarantined state through
a separately qualified recovery or reset path.

## Tradeoffs

This design excludes bridge reallocation, shrinking, live console takeover,
power transitions and device hotplug. It requires an independent fallback
display and retains scarce address space through uncertainty. The host
callbacks are part of the trusted boundary. A simulation cannot establish
that physical fences, register ordering or reset work. Keep all hardware
access and the DAK observation path independent.

## Verification

Run `./scripts/resize-policy.sh smoke` on x86-64 Linux. The strict VM and
native fixtures exercise the endpoint geometry, address limit and all
sixteen combinations of decode, assignment, base and size. The stateful
fake owner links the actual production entry. It checks the exact action
sequence for relocation, in-place growth, each missing guard, stale
generation, replay, changed observations, partial updates, lost replies,
failed rollback, failed fences and unknown terminal results. No test opens
a device. Live use still requires a kernel resource owner and a dedicated
rig that can prove independent recovery and exclusion.
