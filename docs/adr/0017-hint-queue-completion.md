# ADR 0017 — Hint at queue completion over a private socket

Accepted 2026-12-29 for the Linux Uniscreen queue.

## Context

The [VRQ1 guest](0009-render-queued-uniscreen-scenes.md) can spend part
of a timer interval waiting for a frame that is already in shared memory.
The hosted test path needs a way to wake that guest while preserving the
single outstanding request, existing receipt checks and CPU recovery.

## Decision

Allow either Linux queue mode to take `--wake-fd N` after the inherited
queue descriptor. The launcher creates an unnamed Unix stream socketpair
for this session. It passes one endpoint to the renderer and the other to
QEMU. The [Linux adapter](../../code/host/queue.c) checks that the optional
descriptor is above standard I/O and refers to a connected stream with
two unnamed Unix addresses. Invalid input fails before GPU setup and
before the queue announces itself.

Keep the [Rust queue adapter](../../code/host/queue.rs) as the owner of
the shared atomic stores. Its single completion path writes status and
release-stores the completed sequence after any pixel and receipt writes.
Only then does it ask the Linux adapter to send one `0x01` byte with
`MSG_DONTWAIT | MSG_NOSIGNAL`. Success and refusal use the same byte.
There is no send at startup and no retry. The renderer reads no commands
from this socket. The VRQ1 layout and Ny transfer policy stay unchanged.

## Tradeoffs

An enabled session spends one system call per result. The receiver can
see delayed or combined hints, and a full socket can lose one. The byte
carries no sequence or authority. The guest must still check the shared
completion, status and applicable SDMA receipts, and enforce its deadline.
An absent socket preserves the original command line. A closed peer
cannot interrupt teardown. This transport covers a hosted QEMU wakeup
only. Native Radeon interrupts and scanout require separate qualification.

## Verification

Run the [queued desktop checks](../../readme.md#render-a-booted-uniscreen-guest)
and both [SDMA profiles](../../readme.md#use-the-8060s-copy-engine) on a
matching device. The [renderer tests](../../code/host/queue_test.py)
cover malformed arguments and descriptors, startup silence, publication
before notification, refusal with retained pixels, and the original
command line. Keep the peer closed or the send buffer full across two
requests and a refusal. Confirm that the renderer publishes both frames
and exits through the expected refusal path. In the assembled OS compare
scanouts with and without the channel and exercise early and lost hints.
