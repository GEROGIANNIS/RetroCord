#!/usr/bin/env bash
set -euo pipefail
# MinGW's default script mixes exception tables into executable .text. Keep
# those tables in read-only .rdata so data bytes cannot masquerade as SIMD in
# the linked-code audit. Preserve all remaining target linker defaults.
"${CROSS:-i686-w64-mingw32}-ld" --verbose | awk '
 /^=+$/ {part++;next}
 part==1 {
  if ($0 ~ /\*\(\.gcc_exc\)/) {removed++;next}
  if ($0 ~ /KEEP \(\*\(\.gcc_except_table\)\)/) {removed++;next}
  print
  if ($0 ~ /^[[:space:]]*\*\(\.rdata\)/) {
   print "    *(.gcc_exc)"
   print "    KEEP (*(.gcc_except_table))"
   placed++
  }
 }
 END {if(removed!=2||placed!=1)exit 1}
'
