# ADR 0006 — Vesper starts with a read-only PCI observation

Accepted on 2026-12-27.

Anomalous driver repositories use `exec-anomalous-vesper-<project>`.
The first project in this area is **Radeon**, the AMD display driver. It can be built and checked
independently of the compositor and the kernel.

## Boundary

The private `exec_anomalous_vesper_radeon_probe` function takes five nonnegative 32-bit values
in Ny `i64` arguments and one observation state. Inputs use PCI dwords.

| Offset | Meaning | Required bits |
| --- | --- | --- |
| 00 | Vendor and device | All |
| 04 | Command | Bit 1, memory decode |
| 08 | Class and revision | All |
| 0c | Header type | Bits 16 through 23, multifunction allowed |
| 2c | Subsystem vendor and device | All |

State 0 means no display, 1 a single candidate, 2 multiple candidates.
All other states fail closed. A match requires a type-zero display function
with identity `1002:1586`, class `038000`, revision `d1`, subsystem
`103c:8d01` and memory decode enabled. Identity alone does not distinguish
board variants or establish which display drives the boot surface.

The host can additionally check Linux IP discovery and the connector list.
A guest cannot infer this information from the five words. No positive
result grants access to hardware. No result replaces the boot framebuffer.
The descriptive text is for people. Callers should branch on the named
result constants.

## Consequences

The code runs without a heap or standard library. A later device binding
will require a separate authority, an output association and recovery on
failure. The Linux collector is excluded from this path.

PCI field definitions can be checked against the
[Linux PCI register header](https://github.com/torvalds/linux/blob/master/include/uapi/linux/pci_regs.h).

## Verification

With the host SDK configured as in the [readme](../../readme.md),
run `./scripts/amd-display.sh smoke` for the synthetic cases. On the
reference machine, `./scripts/amd-display.sh probe` also checks the
Linux observation. In the Anomalous guest, `make uniscreen-smoke`
compares the kernel event and the displayed adapter name with one and
two VGA devices. The second boot must report an ambiguous adapter and
keep the inherited framebuffer.
