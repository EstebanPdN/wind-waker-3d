#!/usr/bin/env bash
# Builds mixer_check and compares the port's mixer with the reference's sound chip.
#
#   Tools/mac/mixer_check.sh <trace> [out.wav-like raw file]
#
# A trace: WW_SOUND_TRACE="$PWD/Build/sound/title.trace" Tools/mac/reference.sh trace-title --frames 760
set -eu
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
mkdir -p Build/sound
clang++ -std=gnu++20 -O2 -g -Wall -Wno-c++11-narrowing -Wno-narrowing -Wno-unknown-pragmas -Wno-c99-designator -DTARGET_PC=1 -DVERSION=2 -DWW_3DS=1 -DMTX_USE_PS=1 \
    -include Source/port/include/pc/cos_pc_config.h -include Source/sdk/include/cos_sdk_extras.h \
    -ISource/port/include -ISource/sdk/include -ISource/extern/aurora/include -ISource/game/include \
    Tools/mac/mixer_check.cpp Source/port/src/mixer.cpp -o Build/sound/mixer_check
exec Build/sound/mixer_check "$@"
