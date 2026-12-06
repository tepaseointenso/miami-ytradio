#!/bin/bash
# ri.c -> ri.bin (radio inject code that runs in the game, own memory block 0xE802800; station bitmap 0xE802C00) -> ../ri_cave.h
# Homebrew LLVM (clang, ld.lld, llvm-objcopy). The header is generated whole: never patch its bytes by hand (1.0.4 did, and
# a rebuild from this source lost the change).
set -e
cd "$(dirname "$0")"
L=${LLVM_BIN:-/opt/homebrew/opt/llvm/bin}
"$L/clang" --target=x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone \
    -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-math-errno -fno-jump-tables -fno-vectorize \
    -fno-slp-vectorize -mno-avx -mno-sse3 -fcf-protection=none -c ri.c -o ri.o
ld.lld -T link.ld -o ri.elf ri.o
"$L/llvm-objcopy" -O binary -j .text ri.elf ri.bin
python3 - <<'PY'
b = open('ri.bin', 'rb').read()
assert b'\xbf\x00\x1c\x04\x00' in b, 'malloc(0x41C00) missing: the payload fills a 4 KB guard after the ring'
hdr = ("/* radio inject cave v2 (vendor/vipatch/radioinject/ri.c, build.sh):\n"
       "   %d B at RVA 0xE802800 (own memory block); station bitmap 0xE802C00, wave players per tick 0xE802C80.\n"
       "   malloc(0x41C00): the ring + a 4 KB guard checked by the payload (ring_guard, radio_game.c). */\n" % len(b))
open('../ri_cave.h', 'w').write(hdr + '#define RI_CAVE_LEN %d\nstatic const char RI_CAVE_HEX[] = "%s";\n' % (len(b), b.hex()))
PY
rm -f ri.o ri.elf ri.bin
