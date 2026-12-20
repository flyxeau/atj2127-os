#!/bin/bash
# Build ATJ2127 (MIPS32) RAM payloads with Homebrew LLVM.
# usage: tools/build_payloads.sh NAME[:LOADADDR] ...   (sources searched in payload/ then vendor/actions_flash/payload)
set -euo pipefail
cd "$(dirname "$0")/.."
LLVM=/opt/homebrew/opt/llvm/bin
LLD=/opt/homebrew/opt/lld/bin/ld.lld
VEND=vendor/actions_flash/payload
T=(--target=mipsel-none-elf -march=mips32r2 -mno-abicalls -fno-pic -msoft-float)
CF=("${T[@]}" -G0 -Os -std=gnu99 -Wall -ffreestanding -fno-builtin -fno-strict-aliasing -Ipayload -I"$VEND")
mkdir -p build

src() { for d in payload "$VEND"; do [ -f "$d/$1" ] && { echo "$d/$1"; return; }; done; echo "introuvable: $1" >&2; exit 1; }

for spec in "$@"; do
  name=${spec%%:*}; addr=0xbfc1e000
  [[ $spec == *:* ]] && addr=${spec#*:}
  objs=()
  if [ "$name" = adfus ]; then
    addr=0xbfc18000
    "$LLVM/clang" "${T[@]}" -c "$(src adfus_asm.s)" -o build/adfus_asm.o; objs+=(build/adfus_asm.o)
  else
    "$LLVM/clang" "${T[@]}" -c "$(src start.s)" -o build/start.o; objs+=(build/start.o)
  fi
  "$LLVM/clang" "${CF[@]}" -c "$(src "$name.c")" -o "build/$name.o"; objs+=("build/$name.o")
  "$LLD" -m elf32ltsmip -T "$([ "$name" = adfus ] && echo "$VEND/simple.ld" || echo payload/payload.ld)" -z notext --defsym IMAGE_START="$addr" \
      "${objs[@]}" -o "build/$name.elf"
  "$LLVM/llvm-objcopy" -O binary -R .bss "build/$name.elf" "build/$name.bin"
  echo "$addr" > "build/$name.addr"
  echo "build/$name.bin  $(wc -c < "build/$name.bin") octets @ $addr"
done
