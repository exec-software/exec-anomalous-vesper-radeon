# ADR 0027 — Build scalar Radeon aperture objects

Proposed for x86-64 on 2027-01-01.

## Problem

The Anomalous guest has no SIMD execution profile. Its link gate checks
all executable code, even functions left off the usual boot path. Wide
integer calls can generate XMM stack copies in the direct NIL assembler
output. The initial 7666887 objects passed every hosted behavior test
but disassembly found four such instructions in the measurement object
and 28 in the resize object. Neither was suitable for the scalar guest.

## Decision

Keep the Ny source, public function signatures and private owner callbacks.
Use the SDK to emit LLVM IR for both aperture objects. Use the same
`clang-18` scalar compilation profile already exercised by the SDMA
adapter tests. Require the large code model, no red zone, freestanding
code and general registers only. Missing compiler support fails the build.

Apply the entry rename before checking the exact exported and undefined
symbols and disassembling the resulting object. The build rejects an
empty disassembly, vector registers, mask registers, MMX, x87 and common
implicit state operations. The tests apply the same gate to the scalar
fixture object and linked test executable. The owner must check its
actual final linked image too. This check covers compiler output within
the reviewed build. It is not a general machine-code validator.

## Tradeoffs

The Linux x86-64 builder now requires Clang 18 alongside the NIL SDK and
GNU binutils. Keep the direct assembler result as a separate hosted
comparison. Never publish it as the scalar object. This preserves the
full geometry tests in both builds and avoids maintaining a second
implementation of the placement or recovery rules. No SDK or guest
runtime pin changes here.

## Verification

Run `./scripts/rebar-policy.sh smoke` and `./scripts/resize-policy.sh smoke`.
Require the strict VM fixtures plus the same callback scenarios in the
direct and scalar native builds. Each script assembles negative controls
for an XMM move, a vector state instruction and an x87 reset. None may
pass the disassembly check. Run the [package checks](../../readme.md#package-the-driver)
and compare the extracted object's bytes with each published object.
Repeat on the matching 7666887 and 75d2384 SDKs in separate build trees.
