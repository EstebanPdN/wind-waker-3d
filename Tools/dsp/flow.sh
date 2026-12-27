#!/usr/bin/env bash
# The sound's way to the chip and back, with threads: see flow.cpp.
#
#   Tools/dsp/flow.sh [seconds] [seed] [again|resume]    abrupt reset or controlled checkpoint
set -eu
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
flags="-std=gnu++20 -O2 -g -Wall ${FLOW_FLAGS:-} -Wno-c++11-narrowing -Wno-narrowing -Wno-unknown-pragmas -Wno-c99-designator -Wno-deprecated-volatile -DTARGET_PC=1 -DVERSION=2 -DWW_3DS=1 -DMTX_USE_PS=1
    -include Source/port/include/pc/cos_pc_config.h -include Source/sdk/include/cos_sdk_extras.h
    -ISource/port/include -ISource/sdk/include -ISource/extern/aurora/include -ISource/game/include -ISource/render/include -IBuild/teak/teakra/include"
out=Build/dsp/flow${FLOW_FLAGS:+-x}
mkdir -p $out
clang++ $flags -c Source/port/src/mixer.cpp -o $out/mixer.o &
clang++ $flags -Dmixer=straight -c Source/port/src/mixer.cpp -o $out/straight.o &
clang++ $flags -c Source/game/src/JSystem/JAudio/JASDriverTables.cpp -o $out/tables.o &
clang++ $flags -c Tools/dsp/flow.cpp -o $out/flow.o
wait
clang++ ${FLOW_FLAGS:-} $out/*.o Build/teak/teakra/build/src/libteakra.a -o $out/flow
exec $out/flow "${DSP_IMAGE:-Source/platforms/3ds/sound/game.cdc}" "$@"
