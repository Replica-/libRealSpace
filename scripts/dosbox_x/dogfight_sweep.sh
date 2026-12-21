#!/bin/bash
# Fly the original's TRAINING MISSION dogfight (3 enemy MiG-29 aces, 5000 ft) hands-off RUNS times and log who fires
# and who dies with gun_scan.py (needs bridge.py running; screen positions as read from the front end's screenshots).
#   bash scripts/dosbox_x/dogfight_sweep.sh RUNS [SECONDS]        e.g.  10 170
# Results: out/dogfight/orig_N.txt (+ .log)
cd "$(dirname "$0")/../.." || exit 1
runs=$1
secs=${2:-170}
mkdir -p out/dogfight
for r in $(seq 1 "$runs"); do
    python scripts/dosbox_x/start.py --stop > /dev/null 2>&1
    sleep 3
    python scripts/dosbox_x/start.py CAMPAIGN > "out/dogfight/orig_$r.start.log" 2>&1
    sleep 40
    # skip the intro, TRAINING MISSION, DOGFIGHT, 3, MiG-29, ENOUGH, 5000 ft, ACE, ACCEPT
    python -I scripts/dosbox_x/ui.py key:01 wait:2 key:01 wait:5 click:160,92 wait:4 click:230,167 wait:3 \
        click:160,167 wait:3 click:270,141 wait:3 click:200,167 wait:3 click:55,167 wait:3 click:228,167 wait:3 \
        click:158,167 wait:6 > "out/dogfight/orig_$r.ui.log" 2>&1
    GUN_NOKEYS=1 python -I scripts/dosbox_x/gun_scan.py 0 "$secs" "out/dogfight/orig_$r.txt" > "out/dogfight/orig_$r.log" 2>&1 &
    scan=$!
    sleep 1
    python -I scripts/dosbox_x/ui.py click:160,100 > /dev/null 2>&1   # take the jet as loaded
    wait $scan
done
python scripts/dosbox_x/start.py --stop > /dev/null 2>&1
echo "dogfight_sweep done" > out/dogfight/orig_done.txt
