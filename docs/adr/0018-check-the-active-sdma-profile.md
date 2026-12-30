# ADR 0018 — Check the active SDMA profile before launch

Accepted 2026-12-29 for the hosted Linux renderer.

## Context

The 8060S can render a full Uniscreen scene even when its current PCI
subsystem word is unavailable. A previous [host observation](0006-vesper-discovery.md)
and a working GL context do not establish the board identity required by
the [copy policy](0010-submit-radeon-sdma-copies.md). A generic startup
refusal made a missing PCI word indistinguishable from an unusable ring.

## Decision

Inspect the same surfaceless EGL device as the renderer. Use its render
node, check the character device and amdgpu driver, then read the common
64-byte header twice through the open node's device number. Compare the
five dwords used by the freestanding PCI classifier. Never substitute the
Linux enumeration attributes for a failed or all-ones read. Linux
[records the subsystem IDs during discovery](https://github.com/torvalds/linux/blob/v6.17/drivers/pci/probe.c#L1742-L1753).

The driver queries the SDMA IP, rings and indirect buffer alignments.
Ny decides compatibility for the probe, both real opens, planning and
transfer. Private mode 3 requires four zero transfer fields. It returns
zero or a specific rejection code without emitting a word or requesting
an operation. The adapter also requires the existing empty admission
check on success. The packet, plan and transfer modes retain their
existing return values and all their original restrictions.

The [probe](../../scripts/sdma-probe.sh) uses a short-lived GL context
and opens the render node for inspection with `O_RDONLY`. It creates no
SDMA context, address range, buffer, queue or command. It releases the
device and EGL state before reporting eligibility. An unreadable or
changing snapshot, failed query or failed teardown is an error. Only
a completed policy refusal with clean teardown returns exit status 3.

The optional [selector](../../scripts/sdma-select.sh) chooses ordinary
OpenGL readback on 3 and SDM1 on 0. Other exits stop the launch. A new
process opens its own device and repeats admission. No token or old
observation crosses the boundary. After selection there is no automatic
retry. The strict SDM1 and SDM2 modes keep their current semantics.

## Consequences

The optional launch pays for a second EGL initialization. This avoids
retaining device state or carrying a stale decision across startup.
Eligibility cannot guarantee a VA reservation, buffer import, completed
copy or physical scanout. Linux still owns the GPU and output.

## Verification

Run `scripts/sdma-policy.sh smoke`, `scripts/sdma-test.sh` and
`scripts/sdma-probe.sh smoke`. Exercise compatible, missing, changed and
wrong board data, both short reads, ring and alignment mismatches, failed
cleanup of accepted and refused profiles, and each launcher result.
No probe may create a submission context. Check both strict modes and
`scripts/sdma-probe.sh probe` on a real render node. Compare the selected
renderer with CPU scanout in QEMU and check recovery after a stall.
