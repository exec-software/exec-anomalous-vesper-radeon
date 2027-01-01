# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Shared by the two BAR policy builds under set -euo pipefail.
# Select once for the entire policy, including its native test fixture.
# Only complete option rows count. A broken probe cannot select legacy IR.
radeon_scalar_profile() {
    local options
    if ! options=$("$1/nilassembler" --help 2>&1); then
        echo "Cannot inspect nilassembler options" >&2
        return 1
    fi
    awk '
        $1 == "--unmanaged" { unmanaged = 1 }
        $1 == "--freestanding" { freestanding = 1 }
        $1 == "--no-red-zone" { noredzone = 1 }
        $1 == "--code-model" { model = 1 }
        $1 == "--general-regs-only" { scalar = 1 }
        $1 == "--emit-llvm" { ir = 1 }
        END {
            if (!unmanaged || !freestanding || !noredzone || !model || !(scalar || ir)) {
                print "No supported freestanding Radeon assembler profile" >"/dev/stderr"
                exit 1
            }
            print scalar ? "assembler" : "clang"
        }' <<<"$options"
}

radeon_scalar_build() {
    local sdk=$1 prefix=$2 profile=$3 mode=$4
    local -a flags=(--unmanaged --freestanding --no-red-zone)
    case "$profile" in
        assembler)
            "$sdk/nilassembler" "${flags[@]}" --general-regs-only --code-model large \
                -o "$prefix.o" "$prefix.nil" || return 1
            # Keep the unrestricted host comparison independent of the
            # scalar build. Never publish this second object to the guest.
            if [[ $mode == smoke ]]; then
                "$sdk/nilassembler" "${flags[@]}" --code-model large \
                    -o "$prefix.host.o" "$prefix.nil" || return 1
            fi
            ;;
        clang)
            "$sdk/nilassembler" "${flags[@]}" --code-model large \
                --emit-llvm "$prefix.ll" -o "$prefix.host.o" "$prefix.nil" || return 1
            clang-18 --no-default-config --target=x86_64-pc-linux-gnu -Werror -x ir -Oz -c \
                -ffreestanding -fno-pic -fno-stack-protector -mno-red-zone -mcmodel=large \
                -mgeneral-regs-only -o "$prefix.o" "$prefix.ll" || return 1
            ;;
        *) echo "Unknown scalar Radeon profile" >&2; return 1 ;;
    esac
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
