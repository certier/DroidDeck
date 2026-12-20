#!/usr/bin/env bash
set -euo pipefail
D=${1:?asset directory}
here=$(cd "$(dirname "$0")" && pwd)

if [ "$D" = "--host" ]; then
  HOST_OUT=${2:?output path}
  HOST_CC=${HOST_CC:-cc}
  mkdir -p "$(dirname "$HOST_OUT")"
  "$HOST_CC" -std=c11 -O2 -Wall -Wextra -Werror -o "$HOST_OUT" "$here/lse_aot.c"
  exit 0
fi

CC=${CC:-aarch64-linux-gnu-gcc}
STRIP=${STRIP:-aarch64-linux-gnu-strip}
out="$D/usr/local/bin/lse-aot"
mkdir -p "$(dirname "$out")"
"$CC" -std=c11 -O2 -march=armv8-a -mno-outline-atomics -Wall -Wextra -Werror -o "$out" "$here/lse_aot.c"
"$STRIP" --strip-unneeded "$out"
disassembly=$("${OBJDUMP:-aarch64-linux-gnu-objdump}" -d "$out")
if grep -qE $'\t((ld|st)(add|clr|eor|set|smax|smin|umax|umin)|swp|cas)[a-z]*\t' <<<"$disassembly"; then
  echo "::error::lse-aot itself contains LSE instructions"; exit 1
fi
