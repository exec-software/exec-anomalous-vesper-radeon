# Vesper Radeon

Radeon is the AMD display driver in the Vesper family for [Anomalous](https://github.com/exec-software/exec-anomalous).
Driver repositories use `exec-anomalous-vesper-<project>`. The first target is the integrated
Radeon 8060S. This pre-alpha provides native **device discovery** and
a **hosted GPU compositor** for the Uniscreen desktop. On Linux, it can
render either the linked desktop or a live scene from Anomalous in QEMU.
The [Ember tide canvas](docs/adr/0019-render-ember-tide-as-a-canvas-source.md)
uses the same paint pass as the other desktop layers. For queued scenes
the final paint shader packs the RGB8 frame the guest consumes.

The [freestanding Ny classifier](code/vesper/radeon.ny) accepts a bounded PCI
observation from the kernel. A QEMU guest can identify its virtual display
even on a host with a Radeon. CPU composition remains the default in
Anomalous. The guest continues to use the framebuffer handed over by
Threshold for scanout, including when the host renders its scene.

The guest driver has no port, MMIO, DMA, firmware or display-control access.
Device discovery alone gives no evidence of rendering or display ownership.

## Package the driver

Use an external [Execute starter kit](https://github.com/exec-software/exec/blob/925ae6aa0307f48cfb05fc502fb34730ae0de5f4/docs/projects.md)
with project-unit support. Set `KIT` to its absolute path and `NIL_SDK`
to a compatible SDK. Install GNU binutils. SDKs without the
`nilassembler --general-regs-only` option also require `clang-18` for the
[scalar aperture objects](docs/adr/0028-select-the-nil-scalar-assembler-profile.md).
Run in the Git checkout with the source files and manifest staged or
committed.

```sh
djinn="$KIT/.execute/djinn.an"
"$djinn" check --project "$PWD"
"$djinn" package --project "$PWD"
"$djinn" build --project "$PWD"
"$djinn" test --project "$PWD"
```

The [source package](docs/adr/0014-package-the-radeon-source-unit.md)
lands in `.execute/djinn-void/packages/`. Build produces freestanding
`radeon-sdma.o`, `radeon-rebar.o` and `radeon-resize.o` in
`.execute/djinn-void/`. Test checks the policies, simulated resize owner,
guest commands and Linux observation fixtures without a GPU. Repeat build
and test in the extracted package using the external kit. The checkout
also includes an older kit for the audit below.

## Run the evidence checks

Use x86-64 Linux, Bash, GNU coreutils, awk, binutils, a C11 compiler,
Clang 18 and a NIL SDK. Set `NIL_SDK` to
the directory containing `nilcompiler`, `nilinterpreter` and `nilstd/`.
The default is `.execute/djinn-runtime/nil-sdk/bin`. The kit includes Djinn.
The NIL toolchain is a separate installation.

```sh
sh setup.sh --name radeon
.execute/djinn.an inspect
.execute/djinn.an audit --config djinn.radeon.nildata
export NIL_SDK=/path/to/nil-sdk/bin
./scripts/amd-display.sh smoke
```

The smoke suite runs without a GPU. It exercises device variants, ambiguous
observations, PCI header validation, harvested IP blocks and panel estimates.

On a Linux development machine with the reference GPU bound to `amdgpu`,
use the following optional checks as a normal user.

```sh
./scripts/amd-display.sh probe
./scripts/amd-display.sh pci-words
```

The collector reads Linux sysfs. It requires a unique match for unharvested
GC 11.5.1 and DMU 3.5.1 and checks the PCI identity through the same Ny
classifier as the guest. The first mode listed for an enabled eDP panel
gives a size estimate only. The second command prints five PCI words for
local replay. Keep host reports and captures out of source control.

## Check the Radeon memory aperture

Run `./scripts/amd-display.sh rebar` on the reference x86-64 Linux host.
The collector double-checks the live BAR0 assignment, the supported size
bitmap, total VRAM and CPU-visible VRAM. Success emits one
[measurement event](docs/adr/0025-check-the-radeon-memory-aperture.md#linux-observation).
A failed or inconsistent observation exits nonzero without an event.
A smaller BAR2 contributes no framebuffer bytes. Linux retains the device
throughout. The collector never writes PCI configuration or sysfs.

With `NIL_SDK` set, `./scripts/rebar-policy.sh smoke` exercises the Ny
decision in the strict VM and a freestanding native fixture. To build the
standalone object, run `./scripts/rebar-policy.sh build /tmp/radeon-rebar.o`.
The [private interface](docs/adr/0025-check-the-radeon-memory-aperture.md#private-interface)
can evaluate a host size request and ceiling when an independent PCIe
control readback agrees with the assigned resource. This is a proposed
size only. Native resizing and display handoff still require exclusive
device ownership and verified recovery.

## Verify a BAR0 change with a simulated owner

Run `./scripts/resize-policy.sh smoke` to exercise the
[freestanding transaction](docs/adr/0026-retain-both-apertures-through-recovery.md)
through a stateful fake PCI owner. The transaction requires a detached,
idle device and two pinned reservations in a common parent window. It
checks independent hardware and resource readback and can restore a known
partial assignment. Uncertain ownership, unsuccessful recovery or a lost
final result keeps both reservations fenced.

Use the package or the component build scripts for both aperture objects.
The scripts select the scalar NIL assembler option when available and
retain the older LLVM IR and Clang 18 path for earlier SDKs. A failed
scalar assembly stops the build. Test the selection with
`./scripts/radeon-scalar-test.sh`. Both paths inspect the generated
instructions. Apply the same check to the final guest link.

The [private callback contract](code/host/resize.h) is for a future kernel
owner. The standalone build command is `./scripts/resize-policy.sh build
/tmp/radeon-resize.o`. The package contains no hardware adapter for changing
the live GPU. All Linux aperture checks remain read-only.

## Render Uniscreen on Linux

Use the assembled Anomalous tree with its matching Oculus and workspace
service revisions. Install the guest build prerequisites, a C11 compiler,
Rust 2024, pkg-config, libepoxy, SDL 2.0.18 or newer and the development
headers. The renderer requires desktop OpenGL 4.5 with
`GL_ARB_gpu_shader_int64`. Headless comparison uses Mesa surfaceless EGL.
Run these targets in the Anomalous root.

```sh
./djinn run -- uniscreen-radeon-smoke
./djinn run -- uniscreen-radeon-run
./djinn run -- uniscreen-radeon-reference
```

The first two commands require a Radeon GL context. The last explicitly
selects Mesa software for comparison. Each builds the checked Ny guest,
then links the same object into an isolated build directory for this run.
Only use trusted builds. Linux owns the GPU and monitor throughout.
**Settings → Display** identifies the renderer and the scanout owner.
Press **Q** on the desk to exit.

Press **C**, select **Ember tide**, press **Enter**, then **Esc**.
**M** toggles motion and **T** switches between light and dark. The
[three palettes](docs/adr/0020-select-ember-tide-colours-in-the-paint-pass.md)
are **Copper**, **Lagoon** and **Iris**. Older Ember tide scenes use
Copper. Oculus supplies the phase, theme and palette so the CPU can
replay the same pattern if a queue retires. This command selects a
built-in effect. Use the matching workspace service and Oculus revisions.

To replay a [Canvas profile](docs/adr/0021-replay-an-applied-canvas-profile.md)
in the linked desktop, pass its decimal word in `ANOMALOUS_RADEON_CANVAS`.
This example starts on dark Iris at phase 511 with motion paused.

```sh
ANOMALOUS_RADEON_CANVAS=1128344574 ./djinn run -- uniscreen-radeon-reference
```

With only a Canvas seed, the linked smoke and reference checks run a focused
three-frame sequence. They restore the profile, flip the theme and flip
it back. Leave the variable unset for the full desktop sequence. The
interactive linked host also accepts a seed. It reports applied changes
on standard output and retains no preferences on disk.

The checks compare every rendered pixel with the guest CPU rasterizer.
Use an empty existing directory in `ANOMALOUS_RADEON_CAPTURE` to retain
the readbacks as PPM files. Compare `cards-stage`, `cards-reverse`,
`cards-free` and `cards-enabled` with the same frames from
`ANOMALOUS_UNISCREEN_CAPTURE` in a separate QEMU run. For a refusal check,
run `LIBGL_ALWAYS_SOFTWARE=1 ./djinn run -- uniscreen-radeon-smoke`.
It must fail instead of reporting hardware success.
[ADR 0008](docs/adr/0008-render-uniscreen-on-a-hosted-radeon.md) describes
the host boundary and command encoding.

### Replay a saved arrangement

The [linked host](docs/adr/0022-replay-both-uniscreen-desks.md) can also
restore both desks. Pass the four decimal words from a
`workspace.desks_applied` record, in order, with commas between them.
The example opens four cards at different sizes and positions.

```sh
desks=4804406534186,378346330664,156622760586355,434234372603
ANOMALOUS_RADEON_DESKS="$desks" ./djinn run -- uniscreen-radeon-reference
ANOMALOUS_RADEON_DESKS="$desks" ./djinn run -- uniscreen-radeon-smoke
```

The check switches to Input, presses **Shift+Right**, undoes the edit
and returns to Workspace. It compares all five frames and checks the
free card rectangles and their stacking order. For this example,
frames three and four are the only edits. The same variable works with
`uniscreen-radeon-run` for interactive use. A valid desk seed selects
this five-frame check even when a Canvas seed is present. Leave both
variables unset for the full desktop check.

### Inspect the last rendered scene

The linked Session dial can read [scene usage](docs/adr/0024-report-linked-scene-usage.md)
from the previous completed frame. The two counters measure draw commands
and explicit compositor layers. Their limits come from Workspace. The dial
does not sample the graphics processor.

### Replay named Reactor views

The [linked Views adapter](docs/adr/0023-replay-named-reactor-views.md)
reads 24 decimal words from `ANOMALOUS_RADEON_VIEWS`. To replay a saved
collection, copy the numbers from a `workspace.views_applied` record
in order, separated by commas. This example seeds a Workspace child
named **Zz** and leaves all other slots empty.

```sh
views=4804406534186,378346330664,1690,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
ANOMALOUS_RADEON_VIEWS="$views" ./djinn run -- uniscreen-radeon-run
```

Press **R**, type `zz` and press **Enter** to recall it. Resizing a card
changes the live desk. Replacing the saved view publishes the full
collection after presentation. The linked renderer writes no profile
files. Booted guests use their own launch records.

## Render a booted Uniscreen guest

Use the same Linux requirements, Python 3 with memfd support and x86-64
QEMU with Q35 and ivshmem-plain. Install the GTK display backend to run
interactively. Run the following in the assembled Anomalous root.

```sh
./djinn run -- uniscreen-queue-smoke
./djinn run -- uniscreen-queue-run
./djinn run -- uniscreen-queue-reference
```

The first two targets require a Radeon. The last requests software Mesa.
The separate `uniscreen-queue-image` target builds the guest image alone.
Without a matching renderer the guest keeps its CPU path.

Input and desktop state live in QEMU. The kernel submits a scene over a
private, size-sealed 4 MiB shared region. The Linux renderer returns
1024 × 768 RGB8 pixels to the guest. The host retains the physical GPU
and the guest retains its virtual display. Close the QEMU window to stop.

The [final paint pass](docs/adr/0016-pack-queue-rgb-in-the-paint-shader.md)
writes RGB8 in queue order and stores alpha separately for verification.
The host can publish the checked RGB words without a second pixel buffer.
Blur inputs and the linked desktop keep their interleaved RGBA format.
The private readback remains 3 MiB. Only the 2.25 MiB RGB prefix enters
the shared region.

The Linux launcher can pass a private [completion socket](docs/adr/0017-hint-queue-completion.md)
to `queue FD --wake-fd N` or `queue-reference FD --wake-fd N`.
Use the sealed queue descriptor for `FD` and one end of an unnamed
Unix stream socketpair for `N`. The renderer attempts one byte after
publishing each success or refusal. The guest always checks the shared
result and retains a timer deadline. Omitting `--wake-fd N` keeps the
original timer-only path. The socket carries no pixels or device access.

Both headless targets check startup and refusals, compare each result with
the CPU rasterizer, then check QEMU scanout and recovery from a paused
renderer. The interactive target omits the CPU comparison. See
[ADR 0009](docs/adr/0009-render-queued-uniscreen-scenes.md) for the wire
format, work limits and withdrawal behavior.

## Use the 8060S copy engine

To check the active EGL render node before starting QEMU, run
`./scripts/sdma-probe.sh probe` with `NIL_SDK` set and the renderer and
libdrm development packages installed. The [preflight](docs/adr/0018-check-the-active-sdma-profile.md)
checks the live PCI header twice, SDMA version, ring zero and buffer
alignment. It opens the render node read-only for inspection and makes no
SDMA submissions. The ordinary surfaceless GL context is temporary.

| Exit | Meaning |
| --- | --- |
| 0 | Eligible for a fresh attempt. Startup checks the device again. |
| 3 | Ny declined the observed profile and teardown succeeded. |
| Other | Build, invocation, collection or release failed. |

For example, `pci_subsystem_unavailable` means the live subsystem word
read as all ones. Linux can still display a board ID recorded earlier.
Vesper requires live evidence. Use `./djinn run -- uniscreen-sdma-prefer-run`
in Anomalous to select regular OpenGL readback on a clean refusal. The
strict SDMA targets always require their requested transfer mode.

The [SDMA path](docs/adr/0010-submit-radeon-sdma-copies.md) replaces GL
readback in the queued renderer. The booted workspace builds
[two logical copy packets](docs/adr/0011-bind-guest-sdma-requests-to-private-slots.md)
in freestanding Ny and selects one per scene. The Linux helper checks
each selection against a [guarded address layout](docs/adr/0012-scope-radeon-mappings-to-a-copy.md)
planned by Ny. For each copy, only the source, selected destination and
selected command page are mapped for SDMA. The
[freestanding Ny transfer policy](docs/adr/0015-drive-readback-lifetime-in-ny.md)
runs in the Vesper renderer. After a completed fence, an intact context
and three GPU unmaps, it requests temporary CPU access to the selected
destination. Only a successful CPU release allows the renderer to publish
the frame. OpenGL runs the compute shaders. Linux amdgpu owns the physical
GPU and implements the mapping operations.

The [guest VA profile](docs/adr/0013-translate-sdma-addresses-in-the-guest.md)
also resolves the final GPU virtual addresses in the booted workspace.
The adapter reserves the exact range, verifies every word and installs
the guest packet without relocation. A completed frame reports the
submitted command page as `sdma_ib`. If that reservation is unavailable,
use the original SDMA target with host-selected addresses.

With `NIL_SDK` set, run `./scripts/sdma-policy.sh smoke` for the strict VM
and native packet and memory layout checks. With libdrm and libdrm_amdgpu development
headers installed, run `./scripts/sdma-test.sh` for simulated failures.
Neither command requires a GPU.

On the reference machine use the QEMU prerequisites above, plus libdrm,
libdrm_amdgpu, readable PCI identification, a writable amdgpu render node
and EGL device queries with GL external memory object FD support.
Run these commands from the assembled OS root.

```sh
./djinn run -- vesper-sdma-policy-smoke
./djinn run -- vesper-sdma-smoke
./djinn run -- vesper-sdma-probe
./djinn run -- uniscreen-sdma-smoke
./djinn run -- uniscreen-sdma-run
./djinn run -- uniscreen-sdma-va-smoke
./djinn run -- uniscreen-sdma-va-run
```

Each SDMA smoke target checks recovery with three separate test renderers.
They withhold the fence, final GPU unmap and CPU unmap results in turn.
Each expected error must be followed by five matching CPU scanouts.
The ordinary renderer then verifies two full copies before guest startup.
The launcher refuses unsupported hardware. A failed submission during a session retires
the renderer and the guest recovers through the standard queue deadline.

## Integrate with Anomalous

Pin this repository at `vesper/radeon`. The ordinary guest uses
`code/vesper/radeon.ny`. The queued build also compiles the separate
`sdma_guest.ny` entry and `sdma.ny` from the driver directory. The [decision record](docs/adr/0006-vesper-discovery.md) describes
the private input and how to interpret the result.

[Roadmap](docs/roadmap.md) · [Execute Starter Kit](https://github.com/exec-software/exec) ·
[Contributing](docs/agents.md) · [MIT license](license)
