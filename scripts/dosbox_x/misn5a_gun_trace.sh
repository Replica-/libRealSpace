#!/bin/bash
# MISN-5A live gun trace (GAPS 12): fly out, unlimited ammo (DS:5108), gun the MiG wave, wait for the three
# TU-20s (28-30 km north, about 4900 m), gun each; every hit line kept in out/misn5a_gun_trace.txt. Start
# bridge.py and start.py MISN-5A on the dosbox_x3 instance first (ports 5595 / 5596).
# TU20_FLAGS=--astern passes the TU-20s from dead astern (tu20_hits.py); OUT=FILE changes the log.
cd /d/development/librealspace/scripts/dosbox_x
export DBX_WORK='D:\development\librealspace\out\dosbox_x3' DBX_CMD_PORT=5596
OUT=${OUT:-../../out/misn5a_gun_trace.txt}
: > $OUT
sleep 65
python -I keys.py --wait-flight "2:0B" "16:50*2.0" "21:26" "25:11" "30:1E" "50:1E" >> $OUT 2>&1
python -I -c "
import sys; sys.path.insert(0,'.'); import sc
sc.stop_v86(); ds=sc.strike_load()+0x6C4C; sc.ex('SM %X:5108 01'%ds); sc.ex('RUN')"
planes() { python -I objects.py 2>&1 | grep "plane" | grep -v PLAYER | awk '{print substr($1,4,4)}'; }
names() { python -I obj_names.py "$@"; }
mig=$(names $(planes) | grep MIG | awk '{print $1}')
echo "MiGs: $mig" >> $OUT
for o in $mig; do timeout 300 python -I tu20_hits.py 90 $o 300 0.3 >> $OUT 2>&1; done
for i in $(seq 1 20); do
  sleep 6
  tu=$(python -I objects.py 2>&1 | grep plane | grep -v PLAYER | awk '{gsub(/[(),]/,""); if ($7+0 > 4500 && $7+0 < 5300) print substr($1,4,4)}')
  n=$(echo $tu | wc -w)
  [ "$n" -ge 3 ] && break
done
python -I objects.py >> $OUT 2>&1
echo "TU-20s: $tu" >> $OUT
for o in $tu; do timeout 400 python -I tu20_hits.py 150 $o 300 0.3 $TU20_FLAGS >> $OUT 2>&1; done
echo TRACE_DONE >> $OUT
