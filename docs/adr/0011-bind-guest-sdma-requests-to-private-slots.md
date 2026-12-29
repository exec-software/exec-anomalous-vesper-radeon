# ADR 0011 — Bind guest SDMA requests to private readback slots

Accepted 2026-12-28 for the booted 8060S development profile.

## Context

[ADR 0010](0010-submit-radeon-sdma-copies.md) qualifies one physical copy
packet built and selected on Linux. We need to move copy planning into
the unprivileged Anomalous workspace without giving it a physical mapping,
a DRM handle or the ability to run an arbitrary instruction stream.

## Decision

Compile the [guest entry](../../code/vesper/radeon/sdma_guest.ny) against
the same Ny encoder as the Linux helper. Generate two complete eight-word
COPY_LINEAR templates. The logical source is 0x10000000. The logical
destinations are 0x20000000 and 0x20400000. A pair of logical command
pages starts at 0x30000000. These constants describe a layout in Ny only.
No machine reserves those addresses. No guest pointer is submitted to DRM.

Extend the [VRQ1 control area](0009-render-queued-uniscreen-scenes.md) as
follows. Number all offsets in bytes. Words are little-endian u32.

| Offset | Writer | Meaning |
| --- | --- | --- |
| 28 | Host | ASCII `SDM1` for this profile, zero for ordinary GL and Mesa |
| 48, 52 | Guest supervisor | Scene generation and zero-based slot |
| 56–87 | Guest supervisor | Eight logical packet words |
| 88, 92 | Host | Last successful generation and one-based slot, both initially zero |

Publish the tag before the original ready flag. Only Radeon provider 3
can use this mode. A peer requiring the old zero word cannot claim this
profile. Each generation starts after the preceding response. Generation
one uses slot zero, then the slots alternate until withdrawal or exhaustion.
The supervisor checks every chunk before releasing the request. The host
acquires the request, takes a private snapshot, checks the preceding receipt
and requires the same generation and exact eight words. The packet length
must cover the full 3 MiB frame. The 4 KiB encoder fixture is inadmissible.

The adapter owns a 3 MiB source, a 6 MiB CPU-readable destination and two
command pages. Validate complete, disjoint ranges before mapping any BO.
Build a private Ny packet per slot at startup, then unmap command storage
from the CPU. Each startup clear tests a distinct slot. For later copies,
relocate the four address words of the validated snapshot in private
scratch and require exact equality with the corresponding frozen packet.
Only that prebuilt private packet can run. A single authorization is
consumed on the next copy attempt. Physical fence sequences stay private.

Before publishing RGB and the receipt, recheck the logical request. A
refusal publishes failure without updating either pixels or the previous
successful receipt. A late success can reach shared memory after timeout.
The guest retires the queue permanently and ignores it. The supervisor
checks the receipt before staging and again before presentation.

## Consequences

The second slot costs one 3 MiB destination and one 4 KiB command page.
There is still one outstanding request and no pipelining claim. The guest
directs readback and owns its logical lifetime. Linux owns GPU virtual
memory, scheduling and reset. Two slots share the same GPU address space.
This supplies no physical isolation between untrusted applications.

## Verification

Run `scripts/sdma-policy.sh smoke` for both Ny entries and every refused
callback. Run `scripts/sdma-test.sh` for range overlap, high-word carry,
slot selection, stale generations, repeated authorization and uncertain
completion. The assembled OS's `uniscreen-sdma-smoke` checks malformed
requests, both slots, CPU equality, withheld fences and stale replies.
The [workspace protocol](https://github.com/exec-software/exec-anomalous-vessels-workspace-service/blob/4b659e36f6f4d3087cabcdf6a4dae44b138671d3/docs/adr/0003-select-logical-copy-slots.md)
describes the private 76-byte mailbox header.
