# Vesper Radeon

Radeon is the AMD display driver in the Vesper family for [Anomalous](https://github.com/exec-software/exec-anomalous).
Driver repositories use `exec-anomalous-vesper-<project>`. The first target is the integrated
Radeon 8060S. This pre-alpha provides native **device discovery** and
a **hosted GPU compositor** for the Uniscreen desktop on Linux.

The [freestanding Ny classifier](code/vesper/radeon.ny) accepts a bounded PCI
observation from the kernel. A QEMU guest can identify its virtual display
even on a host with a Radeon. Oculus composes the scene on the CPU. Firmware
scanout continues through the framebuffer handed over by Threshold.

The native driver has no port, MMIO, DMA, firmware or display-control access.
Device discovery alone gives no evidence of rendering or display ownership.

## Run the evidence checks

Use x86-64 Linux, Bash, GNU coreutils, awk and a NIL SDK. Set `NIL_SDK` to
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

The checks compare every rendered pixel with the guest CPU rasterizer.
Use an empty existing directory in `ANOMALOUS_RADEON_CAPTURE` to retain
the readbacks as PPM files. Compare `cards-stage`, `cards-reverse`,
`cards-free` and `cards-enabled` with the same frames from
`ANOMALOUS_UNISCREEN_CAPTURE` in a separate QEMU run. For a refusal check,
run `LIBGL_ALWAYS_SOFTWARE=1 ./djinn run -- uniscreen-radeon-smoke`.
It must fail instead of reporting hardware success.
[ADR 0008](docs/adr/0008-render-uniscreen-on-a-hosted-radeon.md) describes
the host boundary and command encoding.

## Integrate with Anomalous

Pin this repository at `vesper/radeon`. Compile only `code/vesper/radeon.ny`
into the freestanding guest. The other Ny sources and shell collector are
host tools. The [decision record](docs/adr/0006-vesper-discovery.md) describes
the private input and how to interpret the result.

[Roadmap](docs/roadmap.md) · [Execute Starter Kit](https://github.com/exec-software/exec) ·
[Contributing](docs/agents.md) · [MIT license](license)
