#!/usr/bin/env bash
# Runs the 15-mission campaign_check sweep in two parallel halves and compares it with an earlier sweep.
#   scripts/sweep.sh NUMBER [PREVIOUS]
# Writes mission_logsNNNa/b(.out) in campaign_check/Release and the compact result list to
# out/sweeps/rNNN.txt; with PREVIOUS (default NUMBER - 1) prints SAME or the differing lines.
# The halves are children of this shell, so `wait` ends exactly when both are done (no process-list polling,
# which once matched its own command line and never returned). Run it in the background; it takes ~30 min.
# Don't relink campaign_check while it runs.
set -u
n=${1:?sweep number}
prev=${2:-$((n - 1))}
root=$(cd "$(dirname "$0")/.." && pwd)
rel="$root/out/build/windows/src/executables/campaign_check/Release"
outdir="$root/out/sweeps"
mkdir -p "$outdir"
cd "$rel" || exit 1
export SDL_AUDIODRIVER=dummy
start=$(date +%s)
powershell -NoProfile -Command "& .\run_missions.ps1 -LogDir mission_logs${n}a -Missions MISN-1A,MISN-1C,MISN-2A,MISN-3A,MISN-3C,MISN-5A,MISN-5BB,MISN-7A" > "mission_logs${n}a.out" 2>&1 &
pa=$!
powershell -NoProfile -Command "& .\run_missions.ps1 -LogDir mission_logs${n}b -Missions MISN-7C,MISN-8A,MISN-8B,MISN-9B,MISN-12B,MISN-13A,MISN-15A" > "mission_logs${n}b.out" 2>&1 &
pb=$!
wait "$pa" "$pb"
echo "sweep $n took $(( ($(date +%s) - start) / 60 )) min"
grep -h "^RESULT" "mission_logs${n}a.out" "mission_logs${n}b.out" | awk '{print $2,$3,$4,$7,$8,$9,$12}' | sort -u > "$outdir/r$n.txt"
echo "$(cat "mission_logs${n}a.out" "mission_logs${n}b.out" | grep -c '^RESULT') RESULT lines, $(wc -l < "$outdir/r$n.txt") distinct"
if [ -f "$outdir/r$prev.txt" ]; then
    if diff "$outdir/r$prev.txt" "$outdir/r$n.txt"; then echo "SAME as sweep $prev"; fi
else
    echo "no out/sweeps/r$prev.txt to compare with"
fi
