# ADR 0028 — Select the NIL scalar assembler profile

Proposed for x86-64 on 2027-01-01. Extends
[the scalar aperture check](0027-build-scalar-radeon-aperture-objects.md).

## Problem

The kernel requires scalar, freestanding code with a large address model
and no red zone. The previous build always passed generated LLVM IR through
Clang 18. New NIL Framework SDKs can produce the required object directly.
Existing installations still have assemblers without that option. A retry
through another compiler after an assembly failure would hide a broken
scalar build and could change the binary reviewed for the guest.

## Decision

Probe the selected SDK's `nilassembler --help` once per policy build.
Read complete option names and require unmanaged, freestanding, no-red-zone
and code-model support. Apply the selected profile to the policy and its
native smoke fixture.

- When the assembler lists `--general-regs-only`, use it with
  `--unmanaged --freestanding --no-red-zone --code-model large`.
  Any failure ends the build. A production build emits only the scalar
  object. The smoke test also emits an unrestricted host comparison.
- An older assembler without the scalar option must list `--emit-llvm`.
  Keep the exact Clang 18 invocation from ADR 0027 for those SDKs. A
  failed or incomplete capability probe rejects the build.

The [common builder](../../scripts/radeon-scalar.sh) retains the independent
instruction check. Both policy scripts rename their entry point, check
the resulting symbols and inspect the complete executable disassembly
before publishing. Their smoke tests run the strict VM and compare both
native routes with the same expected outcomes and callback traces.
The scalar linked fixture must also pass disassembly. The kernel owner
must still inspect its own final executable and qualify the exact policy
object and freestanding runtime pair.

## Tradeoffs

The modern aperture path needs no separate IR compilation. The legacy
path still depends on Clang 18. Parsing option rows makes incompatible
help-format changes visible during qualification. Two valid scalar
toolchains can produce different object bytes. Neither a successful
probe nor a passing fixture changes a consumer pin or authorizes a device
write. This decision leaves SDMA packaging and its comparisons unchanged.

## Verification

Run `./scripts/radeon-scalar-test.sh` to check old, current, unavailable
and failed probes. The test makes each policy's advertised scalar command
fail and requires one attempt with the previous output left intact.

Set `NIL_SDK` to the Linux LLVM SDK under test. Run
`./scripts/rebar-policy.sh smoke`, `./scripts/resize-policy.sh smoke` and
`./scripts/radeon-unit.sh test`. Require all 104 simulated resize-owner
transactions on each native route and rejection of the XMM, vector-state
and x87 controls. Run both policy scripts with `build OUTPUT.o` as well.

For NIL Framework `b2df91e`, compare each resulting object with the
direct scalar assembler output after the same entry rename. For
`7666887` and `75d2384`, compare each with its ADR 0027 build under
the same compiler and binutils. These checks run without a GPU.
