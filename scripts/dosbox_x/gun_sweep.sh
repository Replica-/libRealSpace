#!/bin/bash
# Run gun_scan.py in the original over several missions, one after the other (needs bridge.py running).
#   bash scripts/dosbox_x/gun_sweep.sh SECONDS MISSION [MISSION ...]     e.g.  300 MISN-1A MISN-2A
# Results: out/gun/MISSION.txt (+ .log); out/gun/summary.txt gets one block per mission.
cd "$(dirname "$0")/../.." || exit 1
secs=$1
shift
mkdir -p out/gun
for m in "$@"; do
    python scripts/dosbox_x/start.py --stop > /dev/null 2>&1
    sleep 3
    python scripts/dosbox_x/start.py "$m" > "out/gun/$m.start.log" 2>&1
    sleep 45  # the game loads; the scan itself waits 55 s more before it touches the debugger
    python -I scripts/dosbox_x/gun_scan.py 0 "$secs" "out/gun/$m.txt" > "out/gun/$m.log" 2>&1
    {
        echo "=== $m"
        sed -n '1,/^--- events/p' "out/gun/$m.txt" 2>/dev/null | grep -v "^objects:" | grep -v "^--- events"
    } >> out/gun/summary.txt
done
python scripts/dosbox_x/start.py --stop > /dev/null 2>&1
echo "gun_sweep done" >> out/gun/summary.txt
