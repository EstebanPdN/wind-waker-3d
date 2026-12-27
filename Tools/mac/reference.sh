#!/usr/bin/env bash
# Run the Mac reference (the same game built natively, Upstream/SwitchWaker) and keep its pictures.
#
#   Tools/mac/reference.sh <run name> [run.sh options...]
#   Tools/mac/reference.sh title --frames 760 --shot 60,330,560,750
#   Tools/mac/reference.sh outset --stage sea:44:206 --frames 400 --shot 200,400
#
# The pictures are the emulated frame buffer itself, before any window scaling. SCALE=1 (default) is the
# GameCube's 640x480; SCALE=0.5 gives 320x240, the height of the 3DS screen.
#
# The reference turns some original effects off by default; this script turns them back on, because the
# port is compared with the original game. The window opens behind the others and never takes the focus.
# Runs go to Diagnostics/reference/<run name> (ignored by git: they show disc data); an older run with the
# same name is replaced. The exit status is the game's own.
set -u
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
[ $# -ge 1 ] || { sed -n '2,17p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 2; }
name="$1"
shift
case "$name" in */*|.*|'') echo "reference: '$name' is not a run name" >&2; exit 2 ;; esac
parent="${WW_REFERENCE_TMP:-$root/Diagnostics/reference}"
out="$parent/$name"
mkdir -p "$parent"
if [ -d "$out" ]; then
    if [ -n "${WW_REFERENCE_TMP:-}" ]; then
        echo "reference: scratch folder already in use" >&2
        exit 2
    fi
    rm -r "$out"
fi

export SDL_MAC_BACKGROUND_APP=1 SDL_WINDOW_ACTIVATE_WHEN_SHOWN=0 SDL_WINDOW_ACTIVATE_WHEN_RAISED=0
export COS_CAMERA_SHAKE=1 COS_HEAT_HAZE=1 COS_MIST_LOWRES=0 COS_DOF=1
export COS_FB_SCALE="${SCALE:-1}"
disc="${COS_DISC:-$root/The Wind Waker USA.iso}"
if [[ -z "${COS_DISC:-}" && ! -f "$disc" ]]; then disc="$root/The Wind Waker.iso"; fi
exec nice -n 5 bash "$root/Upstream/SwitchWaker/native/tools/run.sh" run --uncapped --timeout "${TIMEOUT:-600}" \
    --disc "$disc" --run-dir "$out" "$@"
