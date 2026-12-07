#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
exe=${1:?usage: audit-pe.sh executable [report-dir]}
report=${2:-$(dirname "$exe")}
mkdir -p "$report"
objdump=${OBJDUMP:-i686-w64-mingw32-objdump}
"$objdump" -p "$exe" > "$report/PE-imports.txt"
"$objdump" -f "$exe" > "$report/PE-architecture.txt"
grep -Eq 'file format pei-i386$' "$report/PE-architecture.txt"
grep -Eq '^Magic[[:space:]]+010b[[:space:]]+\(PE32\)' "$report/PE-imports.txt"
for field in MajorOSystemVersion MajorSubsystemVersion; do grep -Eq "^${field}[[:space:]]+5$" "$report/PE-imports.txt"; done
for field in MinorOSystemVersion MinorSubsystemVersion; do grep -Eq "^${field}[[:space:]]+1$" "$report/PE-imports.txt"; done
grep -Eq '^Subsystem[[:space:]]+00000002' "$report/PE-imports.txt"
# All imported names must have been reviewed. New/ordinal imports fail closed.
awk '
 /DLL Name:/ {dll=tolower($3); members=0; next}
 /vma:.*Hint\/Ord/ {members=1; next}
 /^[[:space:]]*$/ {members=0; next}
 members {
  if ($1 ~ /^[[:xdigit:]]+$/ && $2 ~ /^[0-9]+$/ && NF>=3) print dll " " $3
  else print dll " [unrecognized-import]"
 }
' "$report/PE-imports.txt" | LC_ALL=C sort -u > "$report/imports.txt"
test -s "$report/imports.txt"
LC_ALL=C sort -u ci/xp-imports.txt > "$report/allowed-imports.txt"
comm -23 "$report/imports.txt" "$report/allowed-imports.txt" > "$report/unsupported-imports.txt"
if [[ -s "$report/unsupported-imports.txt" ]]; then cat "$report/unsupported-imports.txt" >&2; echo 'Unreviewed/unsupported XP imports.' >&2; exit 1; fi
"$objdump" -d "$exe" > "$report/disassembly.txt"
# Conservative: no SIMD instructions anywhere in linked executable code.
if grep -Ei '\b(xmm[0-9]+|ymm[0-9]+|zmm[0-9]+|mm[0-7])\b' "$report/disassembly.txt" > "$report/SIMD-instructions.txt"; then
 echo 'SIMD instructions found; candidate rejected.' >&2; exit 1
fi
grep -Ei '\b(cmov[a-z]+|cmpxchg8b|cpuid|xadd|bswap)\b' "$report/disassembly.txt" > "$report/CPU-review.txt" || true
# PE delay imports and CLR would bypass or invalidate the native import audit.
if grep -E '^Entry (d|e) ' "$report/PE-imports.txt" | grep -Ev '^Entry (d|e) 00000000 00000000 ' >/dev/null; then echo 'Unexpected delay imports or CLR header.' >&2; exit 1; fi
rm "$report/allowed-imports.txt" "$report/disassembly.txt"
echo "PE32 / NT 5.1 / XP import allowlist / no SIMD checks passed: $exe"
