# ADR 0012 — Scope Radeon mappings to a copy

Accepted 2026-12-28 for the hosted Radeon 8060S SDMA renderer.

## Context

[ADR 0011](0011-bind-guest-sdma-requests-to-private-slots.md) gave each
guest scene an alternating destination and a matching receipt. Both
destinations shared one buffer object. The two commands shared another.
Both slots remained mapped for the life of the renderer. A successful
fence established completion but said nothing about removing access.

## Decision

Let the [freestanding Ny policy](../../code/vesper/radeon/sdma.ny) assign
the five ranges in one GPU virtual address reservation. Keep one 4 KiB
guard page unmapped at either end and between neighbours. The entire
reservation must fit below the exclusive 48-bit limit, including its last
guard. A reservation carries no mapping permission.

| Role | Offset | Bytes | Access in the SDMA address space |
| --- | ---: | ---: | --- |
| Composed source | 0x001000 | 0x300000 | Read |
| Destination 0 | 0x302000 | 0x300000 | Write |
| Destination 1 | 0x603000 | 0x300000 | Write |
| Command 0 | 0x904000 | 0x1000 | Read |
| Command 1 | 0x906000 | 0x1000 | Read |

The [host Ny entry](../../code/vesper/radeon/sdma_entry.ny) retains the
profile and single-packet checks in mode zero. Mode one takes the arena
base, exact extent 0x908000, frame size 0x300000 and zero in inputs 10–13.
Input 14 selects the mode. The result contains five four-word records,
then the two eight-word COPY_LINEAR packets. Each record gives the low
and high address halves, size and access (1 for read, 2 for write).

The [Linux adapter](../../code/host/sdma.c) checks all 36 words before
allocating buffer objects. Each slot has its own destination, sealed
command page and three-object submission list. Only the source is shared
between lists. GL keeps its own imported output binding. CPU mappings
of the command pages end before the first submission. An uncertain CPU
unmap during setup stops startup and leaves the reservation for process
exit. Retrying that unmap could release the same mapping twice.

1. Check the guest request and consume the one-use ticket. Startup uses
   the same mapping path for two distinct full-frame clears.
2. Map the source, selected destination and selected command page with
   their exact access bits. If a map fails, unwind the successful prefix
   in reverse order and retire the renderer.
3. Submit once, wait for a fresh fence and confirm the context is intact.
4. Unmap command, destination and source in that order. Only then may the
   CPU read the destination and the renderer publish a new receipt.
5. On uncertain submission, completion, reset or unmap, leave the arena
   and remaining resources with the exiting process for Linux to retire.
   Do not reuse them or retry an uncertain unmap. The guest replays on CPU.

## Consequences

The fixed layout avoids a general allocator and fragmentation within
the reservation. The additional six guard pages cost 24 KiB of virtual
address space. Independent objects and six mapping calls per copy add
overhead. This change makes no throughput claim.

This narrows the lifetime of the SDMA mappings. Linux amdgpu owns the
page tables, physical pages, firmware, scheduling and reset. A successful
unmap is the driver's acknowledgement. This test cannot establish
hardware TLB invalidation independently, isolation between applications
or safe device assignment. The scene queue and guest ABI remain unchanged.

## Verification

Run `scripts/sdma-policy.sh smoke` and `scripts/sdma-test.sh`. Exercise
32-bit carry and the end of the aperture, alter each emitted word, refuse
each stage of allocation and mapping, and inject revocation failures
during rollback and after submission. Both simulated destinations are
inaccessible to the CPU until the last successful unmap.

Run the assembled OS's `uniscreen-sdma-smoke` on the reference 8060S.
Separate smoke executables withhold a fence and the final unmap result.
The [revocation fixture](../../code/host/sdma_revoke_test.c) observes
the order, sizes, addresses and access flags of four real transfers.
Each refusal must leave the previous receipt and pixels intact and match
five CPU scanouts. The production executable has no injection hooks.
