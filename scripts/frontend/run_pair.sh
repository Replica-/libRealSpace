#!/bin/bash
# Runs one front-end script on the original (DOSBox, plain SCCD.EXE start, sound on) and on the remake
# (frontend_check --realtime --video) at the same time, then writes the side-by-side comparison.
#
#   bash scripts/frontend/run_pair.sh NAME SCRIPT [extra run_original.ps1 args...]
#
# Results: out/frontend/o_NAME (original: *.png, NAME.avi, NAME.wav), out/frontend/r_NAME (remake: *.bmp,
# video_raw.mp4, sound.wav), out/frontend/cmp_NAME_pairs.png/.txt and cmp_NAME_sbs.mp4.
# The script should start the original's captures with "2000 wav" / "2100 video" and stop them with
# "<t> video NAME" / "<t+4000> wav NAME" (the remake records from its start and ignores those lines).
set -e
cd "$(dirname "$0")/../.."
NAME=$1
SCRIPT=$(realpath "$2")
shift 2
ROOT=$(pwd)
OUT=$ROOT/out/frontend
mkdir -p "$OUT"
WIN() { cygpath -w "$1"; }
# START=sc: the Strike Commander front end at once (original SCCD.EXE -g, remake --sc)
OCMD="SCCD.EXE"; RFLAG=""
if [ "$START" = sc ]; then OCMD="SCCD.EXE -g"; RFLAG="--sc"; fi
REL=out/build/windows/src/executables/frontend_check/Release
powershell -ExecutionPolicy Bypass -File scripts/run_original.ps1 -Sound -Command "$OCMD" -Script "$(WIN "$SCRIPT")" \
    -OutDir "$(WIN "$OUT/o_$NAME")" -WorkDir "$LOCALAPPDATA\\Temp\\sc_fe_$NAME" "$@" > "$OUT/o_$NAME.log" 2>&1 &
OPID=$!
(cd "$REL" && SDL_AUDIODRIVER=dummy ./frontend_check.exe "$(WIN "$SCRIPT")" "$(WIN "$OUT/r_$NAME")" --realtime --video $RFLAG \
    > "$OUT/r_$NAME.log" 2>&1) || echo "remake run ended with $?"
wait $OPID || echo "original run ended with $?"
tail -1 "$OUT/o_$NAME.log"
tail -1 "$OUT/r_$NAME.log"
python scripts/frontend/compare.py "$OUT/o_$NAME" "$OUT/r_$NAME" "$OUT/cmp_$NAME" --orig-video "$NAME" --orig-wav "$NAME" --cols 6
ffmpeg -v error -y -i "$OUT/cmp_${NAME}_pairs.png" -vf scale=iw/2:ih/2 "$OUT/cmp_${NAME}_small.png"
