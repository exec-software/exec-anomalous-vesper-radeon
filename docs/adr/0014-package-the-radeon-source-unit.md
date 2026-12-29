# ADR 0014 — Package the Radeon source unit

Accepted 2026-12-28 for Vesper Radeon.

## Context

The Anomalous source inventory checks out Radeon as a separately versioned
guest project. Its original starter kit can inspect and audit the tree.
The external Execute kit also needs a project driver and an explicit file
list to produce a repeatable source package. The new kit's full-tree
scan found a fictitious password in a sample URL in an old Matrix comment.

## Decision

Keep the existing `radeon` identity, version file and starter policy.
Declare the external `project-unit` driver in the same project manifest.
Build the freestanding SDMA policy object and test both guest profiles
with the existing scripts. Keep the standalone PCI and simulated DRM
checks available. Describe the URL pattern in words in the old comment.
Retain the detector implementation and both kits' checks.

Package the indexed sources, scripts, NIL project file, documentation,
attribution, license and version. Exclude the bootstrap kit, SDK,
temporary products and machine observations. The assembled OS continues
to pin the repository commit and to supply the other desktop components.

## Tradeoffs

The source archive needs an external starter kit and NIL SDK for the
declared recipes. This keeps the package independent of a particular
installed compiler or development board. A passing package check covers
its inputs. Hardware qualification still requires the assembled QEMU
image and the reference adapter.

## Verification

Follow the [package instructions](../../readme.md#package-the-driver).
Run the bundled audit in the checkout. Check that two independent indexed
checkouts produce identical archives with the same external kit. Extract
one and repeat the build and test recipes, the PCI smoke check and the
simulated DRM check. Compare its policy object with the checkout build.
