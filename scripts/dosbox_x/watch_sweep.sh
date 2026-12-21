#!/bin/bash
# Run m2_watch.py (aircraft positions every PERIOD s) in the original, RUNS times, for one mission (needs bridge.py running).
#   bash scripts/dosbox_x/watch_sweep.sh MISSION RUNS SECONDS PERIOD      e.g.  MISN-13A 3 300 3
# Results: out/gun13/MISSION_rN.txt
cd "$(dirname "$0")/../.." || exit 1
m=$1; runs=$2; secs=$3; period=$4
mkdir -p out/gun13
for r in $(seq 1 "$runs"); do
    python scripts/dosbox_x/start.py --stop > /dev/null 2>&1
    sleep 3
    python scripts/dosbox_x/start.py "$m" > "out/gun13/${m}_r$r.start.log" 2>&1
    sleep 45
    python -I scripts/dosbox_x/m2_watch.py "$secs" "$period" "out/gun13/${m}_r$r.txt" > "out/gun13/${m}_r$r.log" 2>&1
done
python scripts/dosbox_x/start.py --stop > /dev/null 2>&1
echo "watch_sweep done" > "out/gun13/${m}_done.txt"
