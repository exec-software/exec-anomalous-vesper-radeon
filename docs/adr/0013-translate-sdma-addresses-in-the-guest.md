# ADR 0013 — Translate SDMA addresses in the guest

Accepted 2026-12-28 for the optional hosted Radeon 8060S queue.

## Context

[SDM1](0011-bind-guest-sdma-requests-to-private-slots.md) selects a logical
copy. The adapter relocates the addresses and submits a host-built packet.
To exercise the freestanding driver's address translation on hardware we
need to submit the exact packet built in QEMU. The guest must have no
authority to map memory outside the [five private objects](0012-scope-radeon-mappings-to-a-copy.md).

## Decision

Offer SDM2 only in the dedicated renderer. Require the full 0x908000-byte
GPU virtual reservation at 0x200000000 in the adapter's address space.
Refuse startup if the allocator returns another address. This is a
per-process GPU address, unrelated to guest physical or CPU addresses.

The [Ny entry](../../code/vesper/radeon/sdma_guest.ny) queries the profile
once. For mode 6 it translates each logical range using the selected slot,
role, extent and access. It emits eight COPY_LINEAR words followed by
three four-word descriptors per slot. Each descriptor holds address low,
address high, byte count and access (1 read, 2 write). The source is
0x200001000. Destinations are 0x200302000 and 0x200603000. Command pages
are 0x200904000 and 0x200906000. Both images occupy 3 MiB per buffer.
Each command page is 4 KiB. The six guards remain unmapped.

Use the SDM1 sequence and alternating slot convention. In the shared VRQ1
header use these little-endian fields. End offsets are exclusive.

| Bytes | Owner | Content |
| --- | --- | --- |
| 28–32 | Host | ASCII SDM2 |
| 48–88 | Guest | Sequence, slot, eight packet words |
| 88–96 | Host | Completed sequence and slot plus one |
| 96–144 | Guest | Source, destination and command descriptors |
| 144–152 | Host | Submitted command-page address, initially zero |

The adapter checks a private snapshot against its own validated layout
and packet for that slot. After both startup probes have completed and
all their mappings have been revoked, the first selection of each slot
installs the eight checked words verbatim into its idle command object.
Remove the CPU mapping before submission. Reuse that packet only on an
exact match. The GPU never reads the shared mailbox. Each ticket clears
the adapter's previous result.

Report the command address used in the submission after a fresh fence,
intact context and three successful unmaps. Check the shared request and
previous receipt again before publishing pixels and the new receipt.
A failed transfer leaves the shared receipt and pixels untouched and
retires the queue.

## Tradeoffs

A fixed address makes drift visible and avoids a bootstrap exchange.
An occupied range prevents startup. SDM1 retains allocator-selected
addresses. Limiting SDM2 to two known copies keeps host validation small
and precludes general command submission. Linux still owns allocation,
page tables, scheduling and reset. A receipt records what the adapter
submitted and completed through amdgpu. It cannot attest to physical
memory isolation or replace native device qualification.

## Verification

Run the [copy-engine checks](../../readme.md#use-the-8060s-copy-engine).
The strict VM and native checks cover translation bounds, access and
word order. Simulated DRM covers reservation refusal, each packet and
descriptor word, one installation per slot, failed sealing and stale
receipts. Run both SDMA smoke targets on the 8060S. Verify alternating
pages and compare the guest with CPU scanout. Withholding the fourth
fence result or final unmap result must preserve the first guest receipt
and pixels, including the full command address, through recovery.
