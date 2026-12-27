#!/usr/bin/env bash
# Builds the program of the 3DS's sound chip: Source/dsp -> Source/platforms/3ds/sound/game.cdc
#
#   Tools/dsp/build.sh [compiler]      The compiler is OpenDSP's teak-llvm (Documentation/technical/sound.md)
set -eu
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
teak=${1:-$root/Build/teak/OpenDSP/toolchain/teak-llvm/build}
out="$root/Build/dsp"
mkdir -p "$out" "$root/Source/platforms/3ds/sound"
cd "$root/Source/dsp"
flags="--target=teak -march=teak -O2 -ffreestanding -fno-builtin -nostdlib -integrated-as -Wall -Wno-int-to-pointer-cast -I."
narrow=" mixer voice source stats output game "  # 32-bit values: no 40-bit spills
rm -f "$out"/*.o
objects=()
for f in *.s *.c; do
    n=${f%.*} o=$out/${f%.*}.o
    if [[ $f == *.c ]]; then
        extra=
        [[ $narrow == *" $n "* ]] && extra="-mllvm -teak-spill40=false"
        "$teak/bin/clang" $flags $extra -c "$f" -o "$o" 2> "$out/$n.txt" || { cat "$out/$n.txt"; exit 1; }
        grep -A4 "warning:" "$out/$n.txt" || true
    else
        "$teak/bin/clang" --target=teak -march=teak -integrated-as -c "$f" -o "$o"
    fi
    objects+=("$n.o")
done
cd "$out"
"$teak/bin/ld.lld" -T "$root/Source/dsp/link.ld" -Map=game.map "${objects[@]}" "$teak/lib/teak/libteak_rt.a" -o game.elf
python3 "$root/Tools/dsp/mkdsp1.py" game.elf -o "$root/Source/platforms/3ds/sound/game.cdc"
