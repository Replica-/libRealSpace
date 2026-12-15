# MISN-14A: the remake against GOG's original (2026-12-15, agrees, GAPS item 44)

Same keys as `MISN-8B.md`. Original: `M3C_EARLY=1 m3c_watch.py 230 3 out/m14a/orig1.txt` from the start (run while
a sweep loaded the machine: a few scans timed out); `fight_log.py 40 120 out/m14a/fight1.txt`; state `misn14a_60`
(`fly_save.py 60`), `player_hits.py misn14a_60 150 2 out/m14a/hits1.txt`. Remake: autotest `m14a.txt` (=
`m8a.txt`), `m14a_a.out`, `m14a_autotest.log`; `m14a_late.txt` (keys 43 s late, `MISN-12B.md`), `m14a_late.out`.

## Agrees

- The player flies with a friendly MiG-29 wingman (MIG29CC4; Vixen) and the autopilot jump brings an F-15 pair
  (F-158E9C / F-1596FC; IRSGOONA#5 / IRSGOONR#6, placed 1000-1100 m to the side, 1000 m up, 2-3.2 km off).
- The F-15s pursue the player and fire Sidewinders at it from behind; the wingman breaks into them (the remake's
  "Hostile at six o'clock", engage reaction on IRSGOONR at bearing 171).
- One Sidewinder can kill the player: in the original from `misn14a_60` a cockpit hit at +33 s (frame 2540) is an
  instant kill; in the remake a SWINDERJ fired at 3.8 km (4.7 km in the late run) hits the fuselage (46-50) and its
  blast the cockpit (40) at 104 s (159 s late run). In `fight1.txt` the original's player survived the first hit and
  died to the second launch about 27 s later: the hit zone decides.
- After the player is down the F-15s turn on the wingman (the remake's later launches at VIXEN).
