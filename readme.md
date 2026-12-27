# Vesper

Vesper is the AMD display driver for [Anomalous](https://github.com/exec-software/exec-anomalous).
Anomalous calls a driver a **familiar**. The first target is the integrated
Radeon 8060S. This pre-alpha implements **device discovery**.

The [freestanding Ny classifier](code/vesper.ny) accepts a bounded PCI
observation from the kernel. A QEMU guest can identify its virtual display
even on a host with a Radeon. Oculus composes the scene on the CPU. Firmware
scanout continues through the framebuffer handed over by Threshold.

Vesper has no port, MMIO, DMA, firmware or display-control access. A match
does not establish output ownership, active panel timing, a working page
flip or GPU acceleration.

## Run the evidence checks

Use x86-64 Linux, Bash, GNU coreutils, awk and a NIL SDK. Set `NIL_SDK` to
the directory containing `nilcompiler`, `nilinterpreter` and `nilstd/`.
The default is `.execute/djinn-runtime/nil-sdk/bin`. The kit includes Djinn.
The NIL toolchain is a separate installation.

```sh
sh setup.sh --name vesper
.execute/djinn.an inspect
.execute/djinn.an audit --config djinn.vesper.nildata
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

## Integrate with Anomalous

Pin this repository at `familiar/vesper`. Compile only `code/vesper.ny`
into the freestanding guest. The other Ny sources and shell collector are
host tools. The [decision record](docs/adr/0006-vesper-discovery.md) describes
the private input and how to interpret the result.

[Roadmap](docs/roadmap.md) · [Execute Starter Kit](https://github.com/exec-software/exec) ·
[Contributing](docs/agents.md) · [MIT license](license)
