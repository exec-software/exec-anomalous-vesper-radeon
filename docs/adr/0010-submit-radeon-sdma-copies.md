# ADR 0010 — Submit Radeon SDMA copies for Uniscreen

Accepted on 2026-12-28 for Linux development on the reference 8060S.

## Context

The [queued renderer](0009-render-queued-uniscreen-scenes.md) uses OpenGL
for both compute and readback. We need to exercise a driver-built command
against real silicon while Linux still manages isolation, scheduling,
firmware, device reset and the monitor. Guest requests must remain scenes.
A wrong transfer address can affect other work in the renderer's GPU VM.

## Decision

Keep this path opt-in. Bind to the render node reported by the active EGL
device, check the amdgpu driver and read the identifying PCI words twice.
The [freestanding Ny policy](../../code/vesper/radeon/sdma.ny) requires the
reference board, SDMA discovery version 6.1.1, ring zero and compatible
indirect buffer alignment. The all-zero transfer tuple tests admission
before allocation. The second call gets the actual owned mappings.

The [Linux adapter](../../code/host/sdma.c) requests three buffer objects
and page-aligned GPU virtual ranges through libdrm. It maps the source
readable, the destination writable and the command page readable by SDMA.
Use the raw VA operation to preserve those permission bits. The source
prefers VRAM. The destination and commands prefer CPU-accessible GTT.
These are placement requests. Linux controls actual residency.

Ny checks that all three positive 48-bit ranges fit and are disjoint.
It emits one COPY_LINEAR with byte count minus one and a padding NOP.
Only a 4 KiB fixture or a full 3 MiB output fits this contract. The adapter
accepts exactly eight consecutive words and drops its CPU mapping of the
command page before submission. No GPU address, handle or packet crosses
the guest queue.

Import the exported source into the existing GL output buffer. GL owns
the descriptor after a successful import. Verify two distinct whole-buffer
clears by copying and checking every word before publishing readiness.
For each scene, finish the GL producer with a barrier and a fence, submit
the same command on DMA ring zero, require an advancing sequence, wait
for its fence and check context reset state before reading the destination.
Both fence waits use 250 ms timeouts. They do not bound unrelated driver
calls. The guest keeps its independent deadline.

On uncertain submission or completion, publish no pixels and exit without
reusing the mappings. Linux retires outstanding resources on process exit.
Normal shutdown releases allocations in reverse order. The existing Rust
queue loop checks a C signal flag between requests to let an active copy
finish before teardown. C binds EGL, libdrm and process signals. Ny owns
packet policy and encoding independently of these Linux interfaces.

## Consequences

The queue still copies to CPU memory and packs RGB8 for Threshold. The
extra waits and copies need measurement before any performance claim.
This tests an SDMA command on real hardware. Native device initialization,
VM isolation, revocation, reset recovery and display handoff remain open.
The original GL, Mesa and guest CPU paths keep their existing dependencies.

## Verification

Run `scripts/sdma-policy.sh smoke` with NIL_SDK pointing to the SDK bin
directory. Run `scripts/sdma-test.sh` with the same SDK and libdrm headers
for simulated allocation, submission, timeout, reset and cleanup errors.
In the assembled OS run `./djinn run -- uniscreen-sdma-smoke`. Require
both clear patterns, CPU equality, queue retirement on a late reply and
clean teardown. Repeat with software GL forced and require startup refusal.

## Hardware references

- Linux 6.17 [IP selection](https://github.com/torvalds/linux/blob/v6.17/drivers/gpu/drm/amd/amdgpu/amdgpu_discovery.c#L2218-L2228),
  [copy encoding](https://github.com/torvalds/linux/blob/v6.17/drivers/gpu/drm/amd/amdgpu/sdma_v6_0.c#L1715-L1730)
  and [packet definitions](https://github.com/torvalds/linux/blob/v6.17/drivers/gpu/drm/amd/amdgpu/sdma_v6_0_0_pkt_open.h#L26-L48).
- [libdrm 2.4.125](https://dri.freedesktop.org/libdrm/libdrm-2.4.125.tar.xz),
  AMDGPU buffer, VA and command submission interfaces.
- Khronos [external object descriptor ownership](https://github.com/KhronosGroup/OpenGL-Registry/blob/main/extensions/EXT/EXT_external_objects_fd.txt#L111-L124).

## Reproducing an uncertain completion

The SDMA smoke target additionally links a separate test executable that
waits for the real fence, then withholds its completion from the adapter
on the second guest scene. The production executable has no fault switch.
A passing run must observe the injected event, an explicit refusal, the
previous RGB payload unchanged, renderer exit, and five full scanouts
matching a CPU-only boot. This checks the response to uncertainty without
resetting the GPU or leaving work in flight deliberately.
