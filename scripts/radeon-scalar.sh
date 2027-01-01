# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Shared by the two BAR policy builds under set -euo pipefail.
# The direct assembler product is for hosted differential checks only.
radeon_scalar_build() {
    local sdk=$1 prefix=$2
    "$sdk/nilassembler" --unmanaged --freestanding --no-red-zone --code-model large \
        --emit-llvm "$prefix.ll" -o "$prefix.host.o" "$prefix.nil"
    # Large integer argument lists in direct assembly can still use XMM
    # stack copies. Use the scalar profile already exercised by the SDMA test.
    clang-18 --no-default-config --target=x86_64-pc-linux-gnu -Werror -x ir -Oz -c \
        -ffreestanding -fno-pic -fno-stack-protector -mno-red-zone -mcmodel=large \
        -mgeneral-regs-only -o "$prefix.o" "$prefix.ll"
}

radeon_scalar_check() {
    # Inspect executable instructions including functions outside the hot
    # path. Require a nonempty disassembly. Catch implicit state operations
    # as well as vector, MMX, mask and x87 register operands.
    objdump --disassemble --no-show-raw-insn -M att -- "$1" |
        awk '
        /^[[:space:]]*[0-9a-f]+:/ {
            ++count
            if ($0 ~ /%([xyz]?mm|k)[0-9]|%st([ (]|$)|\(bad\)/ ||
                $2 ~ /^(v|f|xsave|xrstor|ldmxcsr|stmxcsr|emms)/) {
                print "Non-scalar or invalid Radeon instruction: " $0 >"/dev/stderr"
                bad=1
            }
        }
        END { if (bad || !count) exit 1 }'
}

radeon_scalar_controls() {
    local work=$1 instruction
    for instruction in 'movaps %xmm0, %xmm1' 'vzeroupper' 'fninit'; do
        printf '.text\n%s\n' "$instruction" | cc -x assembler -c -o "$work/control.o" -
        if radeon_scalar_check "$work/control.o" 2>"$work/denied" ||
           ! grep -q '^Non-scalar or invalid Radeon instruction:' "$work/denied"; then
            echo "Scalar gate failed to reject $instruction" >&2
            exit 1
        fi
    done
}
