#!/usr/bin/env bash
# Compares the sound chip's program with the port's own mixer, in Teakra (Build/teak/teakra, see sound.md).
#
#   Tools/dsp/build.sh && Tools/dsp/check.sh <trace> [parts]
set -eu
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
flags="-std=gnu++20 -O2 -g -Wall -Wno-c++11-narrowing -Wno-narrowing -Wno-unknown-pragmas -Wno-c99-designator -DTARGET_PC=1 -DVERSION=2 -DWW_3DS=1 -DMTX_USE_PS=1
    -include Source/port/include/pc/cos_pc_config.h -include Source/sdk/include/cos_sdk_extras.h
    -ISource/port/include -ISource/sdk/include -ISource/extern/aurora/include -ISource/game/include"
out=Build/dsp/check
mkdir -p $out
if [[ ! -x $out/check || -n $(find Tools/dsp/check.cpp Source/port/src/mixer.cpp Source/port/include/port/mixer.hpp Source/dsp/game_protocol.h -newer $out/check) ]]; then
    clang++ $flags -c Source/port/src/mixer.cpp -o $out/mixer.o &
    clang++ $flags -Dmixer=chipside -c Source/port/src/mixer.cpp -o $out/chipside.o &
    clang++ $flags -IBuild/teak/teakra/include -c Tools/dsp/check.cpp -o $out/check.o
    wait
    clang++ $out/*.o Build/teak/teakra/build/src/libteakra.a -o $out/check
fi
exec $out/check Build/dsp/game.elf "$@"
