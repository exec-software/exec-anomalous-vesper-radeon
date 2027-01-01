#!/usr/bin/env bash
# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Exercise selection failures without changing an installed SDK or using a GPU.
set -euo pipefail
export LC_ALL=C
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/radeon-profile.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
source "$root/scripts/radeon-scalar.sh"
export NIL_SDK="$work" trace="$work/trace"
# The failure cases stop before the assembler reads any bytecode.
printf '#!/usr/bin/env bash\nexit 0\n' >"$work/nilcompiler"
cat >"$work/nilassembler" <<'PROBE'
#!/usr/bin/env bash
set -eu
if [[ $1 == --help ]]; then
    printf '  %s\n' --unmanaged --freestanding --no-red-zone --code-model
    case $advertised in
        both) printf '  %s\n' --emit-llvm --general-regs-only ;;
        scalar) echo '  --general-regs-only' ;;
        old) printf '  %s\n' --emit-llvm --general-regs-only-extra ;;
        missing) echo '  --unavailable' ;;
        failed) echo '  --emit-llvm'; exit 1 ;;
    esac
    exit 0
fi
printf '%s\n' "$*" >>"$trace"
exit 1
PROBE
chmod +x "$work/nilcompiler" "$work/nilassembler"

export advertised=old
[[ $(radeon_scalar_profile "$work") == clang ]]
advertised=scalar
[[ $(radeon_scalar_profile "$work") == assembler ]]
for advertised in failed missing; do
    if radeon_scalar_profile "$work" >"$work/out" 2>"$work/error"; then
        echo "Accepted a $advertised profile probe" >&2
        exit 1
    fi
    [[ ! -s "$work/out" && -s "$work/error" ]]
done

# The scalar option wins even with an available IR route. Fail the
# advertised invocation and verify neither policy retries or publishes.
advertised=both
for policy in rebar resize; do
    : >"$trace"
    echo retained >"$work/existing.o"
    if "$root/scripts/$policy-policy.sh" build "$work/existing.o"; then
        echo "Published a failed $policy policy" >&2
        exit 1
    fi
    [[ $(<"$work/existing.o") == retained && $(wc -l <"$trace") == 1 ]]
    grep -q '^--unmanaged --freestanding --no-red-zone --general-regs-only --code-model large -o ' "$trace"
done
echo 'Radeon scalar profile selection and failure checks passed'
