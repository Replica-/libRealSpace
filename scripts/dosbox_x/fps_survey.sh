#!/usr/bin/env bash
# The original's frame times through a flight, for several missions: start each one fresh, fly m3c_watch.py's keys
# (take-off, four autopilots; no sampling, so nothing stops the game), and log every frame with fps_log.py.
#   bash scripts/dosbox_x/fps_survey.sh OUTDIR MISSION...     (bridge.py must be running)
set -u
out=${1:?outdir}; shift
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
mkdir -p "$out"
for m in "$@"; do
    python "$here/start.py" --stop > /dev/null
    python "$here/start.py" "$m" > /dev/null
    # m3c_watch waits 55 s for the load, then flies the keys (to ~92 s); SECONDS 0 = no samples
    python -I "$here/m3c_watch.py" 0 1 "$out/$m.keys.txt" > /dev/null 2>&1 &
    keys=$!
    sleep 60
    python -I "$here/fps_log.py" 230 "$out/$m.fps.txt" > "$out/$m.summary.txt" 2>&1
    wait $keys
    echo "$m: $(head -2 "$out/$m.summary.txt" | tr '\n' ' ')"
done
python "$here/start.py" --stop > /dev/null
