# Mission-impacting gaps (worked one by one)

Candidate gaps that change how missions play (AI, weapons, damage, aggression, autopilot positioning, friendly AI),
ranked by expected impact. Drawn from `out/accuracy_report.md`, `doc/decomp/GOG_BUILD.md` and the AI, weapon and
mission code (December 9, 2026). The gaps the user chose to skip (15-contact cap, camera patches, zero airflow,
eject timing, 13B/14B, keyboard/mouse stick input) are left out.

**Workflow for every item (required, in this order):**
1. Read the routine in GOG's build (`out/ghidra/strike_gog.txt`, notes in `GOG_BUILD.md`) and in `strike.asm`.
2. Run the original under the DOSBox-X debugger (`scripts/dosbox_x`: `bridge.py`, `start.py <mission>`, `sc.py`,
   `attack_watch.py`, `misn1a_combat.py`) and read the values / behaviour from its RAM or breakpoints. A finding that
   was not checked in the running original is marked as such.
3. Measure the same thing in the remake (debugger `--headless --autotest`, `campaign_check`).
4. Port or correct, then rerun the comparison and the campaign sweep (`run_missions.ps1`, against the last full
   sweep).
5. Write it up in `GOG_BUILD.md` / `out/accuracy_report.md`, set the status here, and commit.

Status: `todo`, `in progress`, `done` (with commit).

## High impact

1. **Pilot level (plane +B0h) and the tenth ATRB byte (+BAh).** `done` (committed; the sweep covered 24 of 42 missions,
   1A-8A and 8C, all as before or better; 8B and 8X-15A are covered by item 1b's sweep): pilot level from FL (over 12: 2, over 6:
   1, else 0); the tenth byte is the AI ejection rule (1 always, 2 never, else 30%; 3 cannot be shot down: VIXEN).
   See `GOG_BUILD.md`, "Pilot level (+B0h) and the tenth ATRB byte".
   - 1b. **GOG's level-indexed tables** (DS:4E55 / 4E58 bytes, 4E5E / 4E64 words) used by AI routines 13fc, 1499,
     1521, 167c, 1797, 17cd, and the level-2 branches at 1521:00b1 / 0ccd, 1632:035e, 167c:0d37. The tables are
     zero in the EXE image (filled at run time): read them from the original's RAM. The remake still uses the old
     build's FL tests there (for example aces at FL > 13). `done` for ranges, missile reaction / evasion,
     target cutoff, ace missile range, formation floor and pursuit speed (GOG_BUILD.md, "The level tables"); MISN-1A
     unchanged. Left: jink, attack refusal and 1797 weights (behaviours the remake lacks); the stick authority
     (4E55 / 4E58), which needs GOG's 13fc stick controller - see item 3.
2. **Enemy lethality never measured.** `campaign_check` keeps the player alive, never fires missiles and destroys
   enemies directly, so AI missile hit rates on the player, SAM / AAA kill rates, AI gun hits on the player and
   chaff / flare effect are unmeasured. Count them in the original with the DOSBox-X bridge (`misn1a_combat.py`,
   `attack_watch.py`) and compare. `todo`
3. **The AI flies on the player's flight model** (`SCJetpPlane`, SCMission.cpp:280 / 462), so these apply to every
   AI jet: roll rate (`maxRollRate()` reuses `max_turn_rate_dps`, the near-stall slowdown looks invented), the pitch
   servo's negative-alpha geometry term from sub_57C67 (set to 1), speed of sound / Mach (standard approximation),
   thrust curve and altitude lapse (never compared). Decides turning fights and whether escorts keep up. `todo`
   Units match (metres, m/s; GOG_BUILD.md "Units"). The "slow MiG" (remake MISN-1A, MiG-21R#6 down to 72 m/s) is
   not a bug by itself: at full throttle in a hard turn it bled 236 -> 139 kt in about 6 s, then regained about
   8 kt/s; the original's MiGs also fall to 96-144 m/s in the same fight (level_watch.tsv). Whether the bleed and
   recovery rates match needs the same manoeuvre in both games: drive stick and throttle through RAM in the
   original and the remake and compare rolls, sustained turns, climbs and top speed (the original's free fight is
   a tail chase most of the time, `out/dosbox_x/track_migs.txt`).
   **Measured (2026-12-09), MISN-1A F-16, full throttle (key 0) from rest, a short pull at 125 m/s, gear up, hands
   off** (original: `scripts/dosbox_x/flight_test.py`, player velocity at DS:CAA0 found by `find_velocity.py`,
   `out/dosbox_x/flight_test_orig.tsv`; remake: debugger `throttle 100`, `pull 37`, `flog`):
   - take-off roll: speed at 1087 m 125.0 (original) vs 129.6 m/s (remake): the remake accelerates ~7% harder;
   - hands-off climb after the pull: original steady 25 deg, remake 15 -> 17.5 deg (pitch response / trim; the
     original's key ramps the stick, the remake's pull is full deflection, so partly the input);
   - energy: 4900 -> 8400 m the original goes 214 -> 278 m/s, the remake 280 -> 362 m/s (different speeds, so not
     comparable as excess power; see the forces below).
   **Forces read in the running original** (`scripts/dosbox_x/mass_watch.py`: GOG force sum 5401:061b, mass from
   `lcall [bx+34h]` at 5401:070F in whole kg, the four summed vectors and their sum at 5401:078C in units of 256 N):
   mass 15 698 kg at the start (remake 15 721); on the runway at full throttle thrust 544.7 units = 139.4 kN
   (remake 139.5 kN) and drag 34.1 units = 8.7 kN (remake 233 N). In the climb: thrust 128.9 / 124.2 / 118.3 kN at
   5206 / 6413 / 7734 m (the remake's lapse gives the same), drag / q = 1.66 / 1.63 / 1.63 (remake Cd 1.68-1.70).
   **Fixed:** the rolling drag JDYN +3Fh / +43h is ground_moment x 256 N (the remake added ground_moment N); the
   take-off roll now matches within 0.6% (125.7 vs 125.0 m/s at 1087 m). Thrust, mass and air drag match.
   **Fixed:** air density. The original's q (52e0:0376) is v.v x density / 2 with density = AIRDENS raw / 1024
   (52e0:03f5, 256 m bands): sea level 1322 -> 1.291, where the remake scaled the table to 1.225 (5.4% low at every
   height). Read live: q = 13 038 Pa at 4108 m, 183.2 m/s. Take-off roll now 125.3 vs 125.0 m/s at 1087 m.
   **Pitch, read live** (`scripts/dosbox_x/alpha_watch.py`, `stick_watch.py`; the debugger stops only at block
   starts, so break at call targets and return points): the alpha command 5401:0812 is the remake's formula,
   1.5 factor included (next frame's [SI+16h] = var38 x m/q/lift_gain x 1.5 x g - 3, var38 = MAX_G x stick/16 +
   cos pitch); the stick is the word at controls +32h (second argument), full = 16; MAX_G = [SI+6Ch] = 9 for the
   F-16. The keyboard stick ramps +1 a frame (load demand +0.5625 G a frame), released it snaps to 0. Hands off
   both hold the attitude (orig 26.3 -> 27.1 deg over 13 s, remake 14.6 -> 16.7), so the climb angle after a
   short tap only reflects how far the tap rotated the nose: keyboard ramp and hold length in frames (skipped
   gap), not the flight model. Held full pull near 240 m/s: both turn 23-24 deg/s (about 10 vs 11 G).
   Left: roll rate, the pitch servo term, Mach. Also GOG's stick controller
   (13fc:031c, level stick authority 8/12/16) and speed controller (13fc:0740) replace SCPilot's PID loops.
4. **Wingman formation slot.** The original's Stern flies about 100 abeam and 50 ahead; the remake uses the PROG
   slot (350, 350, 100), about 500 away. Affects positions after autopilot, how fast wingmen join a fight, and the
   fly-by whoosh. `todo`

## Medium impact

5. **Pause of AI spawned in flight is hand-timed.** The remake reaches about 36 deg of bank in 0.6 s, the original
   54 deg; the remake's nose sinks where the original's rises; the pause ends at a fixed 4 s (the original's MiGs
   pursue at 4.0, 4.7 and over 5.7 s). `todo`
6. **RAM comparisons cover MISN-1A only.** Fire budgets, aim tests, spawn placement, morale / flee: compare 2A
   (ground attack), 1C (C-130 route must end by minute 26.7), a SAM-heavy mission, an ace mission such as 15A. `todo`
7. **Missile / rocket lead.** With a missile or rocket selected the original computes the lead from that weapon's
   own model; only the gun's version is decoded. `todo`
8. **Aim test differs between builds.** GOG: no skill roll, no bearing scaling. strike.asm: scales by
   cos(bearing/4) and rolls 3d6 against AA. The remake follows GOG; decide which is the reference. `todo`

## Low impact

9. **Area-relative ground objects sit 5 units lower in the original** (1A runway, 2A base buildings). Check the
   remake's terrain height there first. `todo`
10. **Empty jet after an ejection** may keep thrust in the remake; the original's has none. Mostly visual. `todo`
11. **Wingman reactions to each order** (FOLLOW, DESTROY_T, DEF_T, AC) ported from the listing but not watched in
    the running original. `todo`
