# ADR 0023 — Check the Radeon memory aperture

Proposed for the reference 8060S on 2027-01-01.

## Problem

The existing [PCI observation](0006-vesper-discovery.md) identifies the
board. The supported sizes of a Resizable BAR, its programmed size, the
resource assigned by the platform and the memory currently visible through
it are separate observations. BAR2 can be resizable on the same board.
Counting its bytes as framebuffer memory would give an incorrect limit.

## Decision

Keep the PCI and resource manager in the host. Give freestanding Ny one
immutable, current observation without an address or operation handle.
Only the reference function with memory decode enabled and its 64-bit
prefetchable BAR0 qualify for this measurement. The host verifies resource
identity, assignment, alignment and the complete range before reducing the
observation to a length.

Use the low 28 size bits in the normalized
[Linux PCI ABI](https://github.com/torvalds/linux/blob/v6.17/Documentation/ABI/testing/sysfs-bus-pci#L437-L466).
Bit *n* represents 2^(*n* + 20) bytes. Reject wider masks in this version.
Require an independently assigned length which names an advertised size.
When available, the programmed encoding must agree. An unavailable control
readback permits measurement and keeping a sufficient window only.

An optional sizing query preserves the current window or returns the first
larger supported encoding that fits both request and host ceiling. The
caller must discard this result when the observation changes. No query
authorizes a mapping or configuration change.

## Private interface

Import `vesper.radeon` and `vesper.radeon.rebar`. Pass the result of
`exec_anomalous_vesper_radeon_probe` and words 6 through 10 below to
`exec_anomalous_vesper_radeon_rebar_measure`. The function
`exec_anomalous_vesper_radeon_rebar_plan` also takes words 11 and 12.

The standalone x86-64 object exports
`int32_t exec_anomalous_vesper_radeon_rebar_entry(void)`. It reads each
signed 64-bit word once through a caller-supplied
`int64_t exec_anomalous_vesper_radeon_rebar_input(int64_t index)`.
The caller owns the immutable snapshot and serializes calls through the
matching freestanding NIL runtime.

| Word | Value |
| --- | --- |
| 0–5 | PCI identity, command, class and revision, header, subsystem, observation state from ADR 0006 |
| 6 | BAR index, zero |
| 7 | Normalized size mask |
| 8 | Programmed encoding, or −1 if unknown |
| 9 | Independently assigned resource length in bytes |
| 10 | One for a verified 64-bit prefetchable memory BAR |
| 11–12 | Required bytes and host ceiling in bytes, both zero for measurement |

Results 0 through 27 are encodings, including zero for 1 MiB. Negative
values identify a different device (−1), wrong resource (−2), invalid
mask (−3), invalid assignment (−4), conflicting control (−5), invalid
request (−6), no fit (−7) or missing independent readback for growth (−8).

## Linux observation

The existing Linux collector takes two equal samples of the PCI words,
both halves of BAR0, the first resource row, the normalized size mask and
the amdgpu [total and visible VRAM counters](https://github.com/torvalds/linux/blob/v6.17/Documentation/gpu/amdgpu/driver-misc.rst#L50-L70).
It rechecks the PCI and DRM association and the unharvested IP blocks.
This x86-64 profile requires an enabled, assigned prefetchable memory
resource whose natural alignment and base agree with the PCI header.
It accepts only positive addresses and inclusive ends below 2^63.
A partial last dword in the 64-byte header is a short read.

On success the adapter prints one JSON line. The schema 1 event
`vesper.radeon.aperture` provides `bar` (zero), `supported_sizes`
(the normalized mask), `assigned_bytes`, `programmed_encoding` (−1),
`vram_bytes`, `visible_bytes`, `measured` (true) and `qualified` (false).
Visible memory must be positive and fit both the assignment and total.
The kernel's assigned resource does not independently expose the PCIe
control register. Addresses, identity words and device handles stay
outside the event. No sample is a transferable grant or a promise
that the next sample will match.

## Tradeoffs

This policy cannot infer bridge space or display ownership. It deliberately
refuses to shrink an active resource. Live reconfiguration requires an
exclusive, revocable lease, quiesced display and DMA, reserved bridge
windows, verified readback and rollback on a dedicated platform. Preserve
the inherited display until those gates pass.

## Verification

Run `./scripts/rebar-policy.sh smoke` with the SDK from the
[readme](../../readme.md). The strict VM and freestanding native test walk
all 28 encodings. The native fixture also links the production entry beside
another Ny object, checks its complete input shape and exercises a changed
control, unavailable readback, failed board identity and disabled decode.
Inspect the symbol allowlist before accepting any new runtime dependency.

Run `./scripts/amd-display.sh smoke` to check the Linux path with synthetic
full and partial apertures. Require clean refusals on short PCI headers,
changed samples, mismatched BAR0 addresses, unavailable masks, incorrect
flags, malformed counts, ambiguity and contradictory VRAM totals. Run
`./scripts/amd-display.sh rebar` as an ordinary user on the reference
machine and compare the reported sizes with its resource assignment and
amdgpu counters. This command never opens a resource mapping.

## Package checks

The Djinn source unit builds separately linkable SDMA, measurement and
[transaction](0024-retain-both-apertures-through-recovery.md) objects.
It exercises the policies and the collector without a GPU.
Repeat the [package recipe](../../readme.md#package-the-driver) after
extracting the source archive. Compare all three objects with their counterparts
in the source checkout and rerun the measurement on the reference system.
The Linux collector and simulated tests stay outside the freestanding object.
