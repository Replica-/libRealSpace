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
4. Port or correct, then rerun the comparison and the campaign sweep (`run_missions.ps1`: 15 missions by default,
   `-Full` for all 27; compare with the last sweep).
5. Write it up in `GOG_BUILD.md` / `out/accuracy_report.md`, set the status here, and commit.

Status: `todo`, `in progress`, `done` (with commit).

**Which code is the reference (decided 2026-12-09).** GOG's STRIKE.EXE is the source of truth: it is the game the
user owns and the one every live check runs. `strike.asm` (IDA listing of another STRIKE.EXE, MD5 31D225FC…, origin
unrecorded; added by remileonard in efb2ad9) is kept as an annotated guide, because its names, comments and the
struct layouts in `DATA_MODEL.md` were built on it. Going forward:
- Start from GOG's code (`out/ghidra/strike_gog.txt`, or `scripts/decomp/dis_gog.py SEG:OFF LEN` where Ghidra left
  bytes undecoded). Look the routine up in `strike_gog_map.tsv` first.
- Trust `strike.asm` for logic only where the map says identical or 0.9 and above. Between 0.7 and 0.9, diff the
  two before porting; below 0.7, unmatched, or in the AI (the most rewritten module), read GOG's code alone.
- Struct offsets can differ between builds (the flight block: listing +71h / +75h / +4Bh / +59h are GOG +92h / +96h
  / +50h / +5Eh): take offsets from GOG's code, not the listing.
- Cite both names in `src/` comments (`sub_48C30`, GOG 5401:0be2), so either listing can be searched.
- Then validate in the running original as in the workflow above.

Name the two builds "GOG's build" and "the listing's build" (not "the old build": which came first is not known).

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
   `attack_watch.py`) and compare. `done` (2026-12-10; parts below)
   **MISN-1A measured (2026-12-09), `hit_watch.py`** (breakpoint on the hit handler's stub, checked with a terrain
   crash): in the original nobody is hit in 150-240 s of the fight, three runs; STERN gets within about 1 km of one
   MiG for 8 s, lets one missile window lapse, fires two 3-frame bursts and loses it. In the remake STERN closes to
   under 400 m and kills two or three MiGs within 100 s (GOG_BUILD.md, "Who hits whom"). The hit test is the
   original's; the gap is pursuit, so it belongs to 3b. **MISN-2A:** both games shoot the hands-off player down
   about 46-60 s after the first autopilot, after four hits (original: three gun rounds and probably one missile;
   remake: four gun rounds, its missile missed).
   **MISN-8A SA-2 (2026-12-10):** the player moved 12 km before an SA-2 site in both games (`samrun`; the
   autopilot route stays 9 km from the sites and `takeoff` does not leave the runway in 8A, so take off by throttle).
   Original: four SA-2s, all miss (945 m and more); remake: the first one kills. Cause: the original steers MISS
   missiles on an 8.8 integer matrix whose rounding eats a 12 deg/s turn; ported as `SCMissFixed.h` for every MISS
   missile, stepped at the original's frame step (GOG_BUILD.md, "SA-2 sites and the original's integer missile
   steering"). After it, no SA-2 hits in the remake either (closest 418 m; head-on run 855 / 892 m against the
   original's 829 / 927 m). **40 mm AAA:** east over the four guns at 2200 m (`placeat 40000 2200 -35500`,
   `run8a.py 0 40000 2200 -35500`): no hit in either game (remake: 147 bursts; original's bursts not counted).
   **Air-to-air after the port:** an AI Sidewinder still hits a MiG from 7.5 km (MISN-1A, `aammig.txt`); the
   MISN-1A fight is unchanged by it (no missile fired, as with `SC_MISS_FLOAT`; the original's STERN fires two:
   3b). MISN-2A (`sam2a.txt`; original flown by `sam8a/fly2a.py`, tracked by `misstrack.py`): the original's
   attackers launch about eight missiles from 3-4 km behind the player, passing 27-550 m, and the player is shot
   down; the remake's launch ten from 8-10 km, eight of them with the player over 40 deg off the nose (lost at
   once), the rest close to 1704 m (with `SC_MISS_FLOAT` one hits and kills). The missiles of both games fly level
   near their launch height; the gap is where and when the AI fires (3b), rechecked with 3b's air combat: the remake's attackers now launch from 2.8-3.3 km behind and shoot the player down (item 3b).
   **Chaff / flares (2026-12-10, code):** a missile fired at an AI aircraft is registered in its pilot's +1ECh at
   launch (4fbb, 44df:0235), with no detection roll; the remake's AI only saw it through acquireBestThreat's FL roll,
   and after 3b not at all (no MiG ever dropped a decoy). Now registered every tick from the actor's incoming
   missile. The drop, 1521:0a02: fewer than 20 decoys out (DS:3249) and the FL roll 1521:0833 (1521:0922 always
   passes; the listing's weapon-recovery delay is gone); chaff for a radar missile (700h), else flares. When: the
   evade 1521:0b05 drops every think in band 1 and on the fast window in band 2 (1521:0c46); a busy pilot above level
   0, or an idle one not evading, on the fast window (1521:00d5). Remake MISN-1A: STERN's two Sidewinders both go to
   MiG#5's flares (13 dropped). The original's MISN-1A has no decoy decision at all (`scripts/dosbox_x/decoy_watch.py`
   on 1521:0a86 / 0a95, 240 s): its STERN never launches. That is item 2b.
   - 2b. **AI missile lock time.** The original's STERN carries IR missiles armed through a 4 s attack window
     without launching (GOG_BUILD "Who hits whom"); the remake's launches on the tick after its lock request. GOG's
     attack only launches once the weapon station reports the lock (167c:0a8a); the station's tick (4922:1dd1 on,
     state +13h: 0 / 1 / 2, request controls +21h / +22h) decides how long that takes.
     Decoded (2026-12-10, GOG_AI_BEHAVIOURS.md "AI missile lock"): a request steps the lock two
     distance ranks through every aircraft in the station's range / cone (2ec2:08a0 twice), the old lock never kept;
     no request: dropped outside range / cone. Read live in MISN-1A: options DS:510A = 0 (own side lockable), 510D =
     0, 5113 = 0; station range 80000, cone 90 (INFO, player and STERN). Ported as `SCAIBrain::stationTick` with
     the attack's request (167c:0ab5 / 0c47) and the launch on any seeker choice (4922:10fe != 0). MISN-2A
     unchanged. MISN-1A: STERN's lock cycles over MiG-21R / C-130 / player and still reaches the MiG, two
     Sidewinders launched (original none). `done` (2026-12-10): traced live (`scripts/dosbox_x/lock_watch.py`,
     `out/dosbox_x/lock_watch1.txt`, breaks in the attack tick 167c:0b5d / 0bb4 / 0c3c / 0c0d): the original's STERN
     does lock and launch: lock 0 at frame 6867, lock = its MiG target and launch at 6870 (2573 m), so the "original
     none" was one run's outcome, not a lock that never comes (the 3b run also saw two). The trace also read each
     station's range / cone: F-16 80000 / 90, **MiG-21 20000 / 30**; the remake used 80000 / 90 for every plane. Now
     taken from the aircraft's WEAP INFO (already parsed as `air_target_range` / `air_target_cone`; 20000 / 60
     without one). After it: MISN-1A STERN fires two Sidewinders (2.5 / 1.5 km), no kill; MISN-2A unchanged (five
     from 2.8-3.3 km behind, player shot down). Sweep 154: all 15 missions as sweep 152.
   **Low 40 mm AAA passes (2026-12-10):** the four guns (#43 / #44 / #47 / #48) stand in a 75 m basin between
   ~2000 m ridges (`ground X Z` in the debugger autotest; the 1900 m crash was the ridge at x 36-40 km). Both games:
   player put at (34000, 2200, -35500) to get flying, then dropped to (42500, 400) or (41000, 1100) heading east
   (remake `aaalow.txt` / `aaa1100.txt`, original `place.py` twice then `hit_watch.py`). 400 m: original no gun hit,
   the player flies into the 845 m hill at x 52 km (terrain crash, vtable 1990); remake 94 rounds, one hit (9, left
   wing, two missiles lost), then the same hill. 1100 m: no hit in either (remake 172 rounds); both climb out over
   all four guns to about 65-67 km, 2200-2300 m. No gap found at this sample size.
   First look (2026-12-09, MISN-1A, player hands off after the second autopilot): the player is still flying after
   150 s of the MiG fight in both games (original `out/dosbox_x/lethality_orig1.tsv`: MiG-21s fire 12-frame gun
   bursts, Stern guns and two missiles). Counting hits needs a breakpoint in the aircraft hit handler sub_9D910,
   which is GOG overlay ovr089 (file A61B0): find its runtime segment first (VROOMM stub, `strike_gog_overlays.txt`).
3. **The AI flies on the player's flight model** (`SCJetpPlane`, SCMission.cpp:280 / 462), so these apply to every
   AI jet: roll rate (`maxRollRate()` reuses `max_turn_rate_dps`, the near-stall slowdown looks invented), the pitch
   servo's negative-alpha geometry term from sub_57C67 (set to 1), speed of sound / Mach (standard approximation),
   thrust curve and altitude lapse (never compared). Decides turning fights and whether escorts keep up.
   `done` (status at the end of this item)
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
   **Roll, read live** (`scripts/dosbox_x/roll_test.py`; GOG 5401:0be2 = sub_48C30, authority 5401:2e7d =
   sub_4AF35, same code in both builds): the remake's law was already the original's, near-stall slowdown
   included (max rate / (flow - (stall - 5) + 1), then x speed / control speed). F-16: max 270 deg/s, roll
   acceleration limit 540 deg/s^2, gain 1.0, in both games (remake: debugger `roll N`, `flog` logs roll_rate);
   the original's onset is slower only by the keyboard ramp (skipped gap). Not ported, player-only or ground-only:
   a three-state field (+75h bits 7-8, cycled by a control bit, default 1) whose value 2 cuts authority to
   0x99/256, and the ground branch (wings levelled at bank x frame rate; the stick still rolls above 40 m/s).
   **Fixed: the pitch servo term.** sub_57C67 is not a "geometry solution": it is the bank angle read from the
   orientation matrix, and sub_5483F its cosine; a negative alpha is held as alpha x |cos(bank)| (sub_48862
   loc_48967, GOG 5401:0812 the same). Read in the code of both builds, not watched live.
   **Fixed: Mach.** GOG 1fa9 stores speed / (343 - 47 x altitude / 11000) in the cockpit state (+58h; 343.0 at
   DS:3268), no floor above 11 km; HUD only. Read live (`mach_watch.py`): 1.117 at 7150 m, 349.9 m/s (formula
   1.120). `done` for the flight model (thrust, mass, drag, density, pitch, roll, Mach all compared); how the AI
   flies it moved to item 3b.
   - 3b. **GOG's AI steers by targets, not stick.** In GOG's build the behaviours write a wanted direction,
     speed or bank / pitch target (DS:4E6B, 4E85, 4E89, 4E8D) and one controller per tick (13fc:031c: fuzzy
     bands, hysteresis, level stick authority 4E55 / 4E58 / 4E5B; speed 13fc:0740) moves the stick; strike.asm's
     behaviours (ported in `SCPilot`) move the stick themselves. Porting it means porting GOG's behaviour layer
     (1499, 1521, 1632, 167c, ovr003) with it. Decoded so far: GOG_BUILD.md, "How GOG's AI steers". `done` (2026-12-11, "Closed" at the end of 3b)
     Measured effect (item 2): in MISN-1A the remake's STERN catches and kills the MiGs, the original's never
     closes under about 1 km and kills nothing.
     the controller (13fc:031c, 0373, 043e, 04eb, 055e, 0674, 0740) is ported as
     `SCPilot::gogSteer` / `gogSpeedHold` (GOG_BUILD.md, "The controller, ported"); MISN-1A now has no kills, as
     the original. Left: the behaviour layer (1499, 1521, 1632, 167c, ovr003) still steers as the listing's build,
     the rudder, the speed brake and the 4EA1 flag (4EA1 was already `gog_pull`; rudder and brake ported 2026-12-11,
     GOG_BUILD.md "The controller, ported").
     **Air combat ported (2026-12-10):** GOG_AI_BEHAVIOURS.md (decoded from GOG's code) gives the selector
     1521:0d8a, its target scores 1632:011e and the maneuver objects; `SCAIGogCombat.cpp` ports them (attack 22
     with the 25 deg / 12 deg / range gates and 4 s commitment, pursuit 7 straight at the present position, climb-out
     14 and slow recovery 15 with 4EA1, MVRS 3-6 jink / zoom / Immelmann / split-S), the engage retarget on the slow
     window, and `SCPilot::CmdGogTargets` / `CmdGogSpeed` for behaviours that write pitch / bank / turn / speed.
     `SC_LISTING_COMBAT` restores the listing's selector and tournament. The original's live targets
     (`scripts/dosbox_x/ai_targets.py`, MISN-1A) show the pursuit's wanted direction equal to the relative position
     (km, shrinking to 0): no lead, as the code says. Compared (one run each): **MISN-2A** original: missiles from
     3-4 km behind, player shot down (one missile, three gun hits); remake: five Sidewinders from 2.8-3.3 km behind,
     player shot down (two missile and two gun hits). **MISN-1A** original: STERN fires two missiles, no aircraft hit;
     remake: STERN fires one Sidewinder (head-on, 2.5 km) and gun bursts, no aircraft hit (a stray burst hits an
     unnamed ground object). Not ported: ground attack 19 (the listing's stays), the order handlers, the collision
     reaction, flight +96h bits 5 / 6, the station direction (taken as the boresight). Remaining 3b: the other goals
     (wander, orders, morale) and the top-level order of reactions are still the listing's. Sweep 153 stopped after
     4 of 15 missions (1A, 1C, 2A, 7C): all as sweep 152; the other 11 not rerun.
     **Goals, engage, morale, collision (2026-12-10)** (GOG_AI_BEHAVIOURS.md 2.6 / 2.7, decompiled with Ghidra):
     wander 17cd:0936, fly-to-waypoint 1521:01ae and the morale reaction 1521:03c6 match the remake. Ported from
     GOG: the engage reaction 1b55:0341 (`gogEngageReaction`: tested only when hit or on the slow window, GOAL 1,
     a wingman engages when its leader is not the player or the attacker targets it (the listing's port had it
     inverted), a 50% radio call 6 when the leader is the player); the morale value 1911:14d3 (`gogMorale`: failing
     camp counters skip the unit term instead of keeping the old morale; cap 79 and "49 within 15 s of the last call
     6" on DS:1653, any enemy AI aircraft up); the collision prefilter 1b55:0000 (wrapping 32-bit dx^2 + dy^2,
     `collisionCourse`). Live: MISN-1A radio calls (`radio_watch.py`, 300 s): STERN (order A8) 0Ch, one forced 15h,
     no call 6, as the remake; MISN-2A collision test (`collide_watch.py`): prefilter passes only for pairs 492-2995 m
     apart, no avoidance (the remake's TWPGOONs no longer swerve at 87 m). MISN-1A / 2A outcomes unchanged; sweep
     155: all 15 missions as sweep 154. Order dispatch 17cd:05e8 read (table 17cd:090a): A7 now returns the
     selector's result (the remake returned 1 and a plane without a target coasted; GOG wanders); sweep 156: all 15 missions as sweep 155.
     Follow order AA (1911:0005, GOG_AI_BEHAVIOURS 2.8): the air-engaged state 1911:090e ported (`gogWingmanEngaged`):
     fight at once when the target is ahead, else a 4 s break perpendicular to the leader, then the selector until it
     has nothing to do (or 60 s for a plane not on side 1), then back to following; the remake fought until the target
     died. Six such engagements in the sweep (MISN-3A/7A/7C/13A, AA wingmen of the enemy side); sweep 157: all 15
     missions as sweep 156. MISN-1A original (`engage_watch.py`, 300 s): one engage reaction by STERN (order A8), the
     AA state never runs there. Discipline 1911:11fa read: same table as the remake. Flight +96h bit 5 is "pilot
     ejected" (item 10). Left in 3b: the order handlers 17cd:0e0c, 0bd6, 1521:01ae's callers (done 2026-12-11: A8 / A9 / AC return 0 to the next goal, GOG_AI_BEHAVIOURS 2.9), ground attack 19,
     flight +96h bit 6 (the station direction: see item 12; bit 6 itself is "the player's wing stalled", only set for the player's flight at 5401:023d, so 0 for every AI plane: nothing to port). 17cd:0e0c (orders A4 / A5) read 2026-12-10: tick the running
     maneuver, else a 2.0 s navigation to +10C with the +118 velocity (other callers: the direction times +12E),
     done at 500 horizontal (17cd:045b): the remake's `returnToBase`, unchanged. 17cd:0bd6 (follow fallback): 333
     above the ground as the remake (the doc's 1335 was a misreading).
     **Closed 2026-12-11:** rudder and speed brake ported (fff4327); A8 / A9 / AC return 0 to the next goal; 13fc:0217
     checked (behaviour targets override the direction, as `CmdGogTargets`); collision avoidance worked through (the
     remake's swerve was reversed: GOG's (own - other) x 4 s of the other's velocity, no sign flip). Only meanings
     stay guessed (info +52h, pilot +161 / +162 / +1F0: used as GOG uses them). `done`
4. **Wingman formation slot.** The original's Stern flies about 100 abeam and 50 ahead; the remake uses the PROG
   slot (350, 350, 100), about 500 away. Affects positions after autopilot, how fast wingmen join a fight, and the
   fly-by whoosh. `done` (sweep 150): the 100 / 50 m is GOG's line-up before the autopilot fly-by (sub_7A054,
   sub_79DA0 with argument 0), now ported and held through the fly-by; the whoosh plays. Outside the autopilot the
   original's STERN also flies 348 m abeam, as the PROG slot. Not checked: the slot's height and distance ahead
   in steady level flight, and why the remake's STERN starts 444 m ahead of the player after take-off where the
   original's trails 1.7 km (GOG_BUILD.md, "Autopilot fly-by and its whoosh").

## Medium impact

5. **Pause of AI spawned in flight is hand-timed.** The remake reaches about 36 deg of bank in 0.6 s, the original
   54 deg; the remake's nose sinks where the original's rises; the pause ends at a fixed 4 s (the original's MiGs
   pursue at 4.0, 4.7 and over 5.7 s). `done` with 3b's controller: the "pause" was GOG's banked turn (bank to
   4E5B[level], hold, pull 4E55); the calibrated pause is removed, two of the three MiGs now match (GOG_BUILD.md).
6. **RAM comparisons cover MISN-1A only.** Fire budgets, aim tests, spawn placement, morale / flee: compare 2A
   (ground attack), 1C (C-130 route must end by minute 26.7), a SAM-heavy mission, an ace mission such as 15A. `done` (2026-12-11, all four compared; see the end of this item)
   1C first look (2026-12-10, player left on the runway, original at its own 4x time compression, Shift+Tab twice,
   `track.py`): the original holds the mission while the player is on the ground (one friendly, DS:9F32, circles the
   field at 3585 m for 26 game minutes; the C-130 never appears); the remake also holds its C-130 parked. Timing the
   route needs the player flying the escort in both games. The remake's headless debugger runs only about 2x real time.
   Flown (2026-12-10, take-off then autopilot): in both games the player reaches the "Way Area" intercept, Stern
   fights the MiGs there and the autopilot stays off while they fly; the C-130 (cast 0, PROG 1: take off WP 1, area 6,
   WP 7, WP 2, land WP 2) is still parked, as it only starts when the player reaches nav point 3 (remake minute 2.3 in
   campaign_check, whose kill weapon clears the MiGs). Success (STAT[0] = flag 3) comes from the C-130's landing; the
   remake's 26.7 = take-off at 2.3 + about 24.4 min of route. Timing it in the original needs the MiGs shot down
   first (by hand, or a RAM kill).
   Timed (2026-12-10): original with the MiGs cleared (`drop_kill.py` crashed one, the other pulled up from under the
   ground and was moved 500 km off instead), the player held 6 km up by `hold_track.py`, 4x compression; remake by
   campaign_check with `SC_TRACK=C130`. Same route in both, due south along x -71460 -> -70560 at 151 / 150 m/s;
   from z 75953 to z -119971: original 1294 game seconds, remake about 1306 (under 1%). Same altitude profile
   (3580, a climb from z 36-28 km to 5300-5430, back to 3580); the remake ends its descent about 9 km earlier
   (z -105 km against -114 km). The original's C-130 lands at the base (-70562, -131122) about 113 s after z
   -119971 and leaves the object list; the remake reports success at minute 26.7, about 7 km before. No gap.
   2A has no AI ground attack (its AI orders target the Learjet and the player); the campaign's AI ground attack is
   MISN-5A's TU-20s, watched live (2026-12-10, item 12 and GOG_AI_BEHAVIOURS 2.9): GOG's bomb predict ported.
   15A (2026-12-11), the same test in both games: the player held at a nav point (re-placed every 5 s; original
   `hold_hits.py`, which also breaks on the hit / kill handler stubs; remake campaign_check `SC_HOLD_NAV=N`, which logs
   every hit on the player, with `SC_SPARE=JACKALA,MENDEZ,PRIDEAUX`). Nav 4 (0, 12000, 60000), the two Jackals, 500 s:
   no hit in either game (remake: three missiles and one gun burst fired). Nav 5 (10000, 12000, -10000), Jackals
   killed (original `drop_kill.py`), Mendez alone, 500 s: no hit in either; neither Mendez engaged (remake: flies
   his route at 11000; original: at 7285, 14 km off at the end). The original's launches were not counted. No gap
   found; Prideaux (nav 6) not tried. Caveat (found 2026-12-11): until then the remake's hold re-placed the player
   with the harness's jump, which deletes every missile aimed at the player, so the remake's three 15A missiles
   were removed within 5 s of launch; the hold now keeps them (`placePlane(..., keep_missiles)`), and they had aimed
   at the take-off point (harness bug below). **15A nav 4 rerun (2026-12-11)**, both with missile tracks: original
   (reached by take-off and three autopilots, `keys.py`, then `sam8a/misstrack.py 900 OUT 0 12000 60000 5`, 475
   game s): Jackal fires 2 Sidewinders 41 and 76 s into the hold, closest 490 and 272 m, no hit. Remake with the
   original's placement rhythm (`SC_HOLD_PERIOD=2.6`: 5 s of real time is ~2.6 game s under the debugger): 32 and
   126 s, closest 367 and 124 m, no hit (a third at 476 s). With the default 5 s rhythm both remake missiles burst
   at 25-36 m and both Jackals later flew into the ground under the player: artefacts of the hold, not gaps.
   **SAM-heavy mission, MISN-8A (2026-12-11)**, the same held-player test at SA-2 site #45 (56400, 1493, -29100):
   player held 4 km west at 2400 m (52400, 2400, -29100). Original: `start.py MISN-8A`, `sam8a/run8a.py 0 52400
   2400 -29100`, then `sam8a/misstrack.py 300 OUT 52400 2400 -29100 5` (now with an optional hold). Remake:
   campaign_check `SC_HOLD_NAV=2 SC_HOLD_AT=52400,2400,-29100`, which now logs each missile at the player
   (`MISSILE:` launch, closest pass, end). Both: four SA-2s, one every 10 s (the site's whole load of 4), closest
   pass 13.7-14 s after launch, no hit. Miss distances 179-311 m (original) against 1007-1010 m (remake) are not
   comparable: both holds snap the player back while it drifts (remake ~1 km per 5 s, original ~550 m per 2.8
   game s), so the miss depends on the snap phase. No gap in the fire budget or cadence. With `SC_HOLD_PERIOD=2.6`
   (the original's rhythm) the remake's misses are 163, 1363 and 1384 m: still not comparable, as the held players
   fly differently between placements (remake: levelled north at 230 m/s; original: east at its own speed) and
   the SA-2 leads by 1 s on that velocity. GOG_BUILD's head-on debugger test stays the steering comparison.
   **Harness bug found by it:** campaign_check never copied the player's plane position to its object (the game
   does every frame, SCStrike.cpp after the camera), so every missile at the player in every sweep steered at the
   take-off point (the SA-2's target distance read 210 km); fixed, sweep 168. With the fix the remake's SA-2 builds
   267 m/s at 10 s (the original's ~330, the debugger's 334 for a straight shot; it was 418 aiming 210 km away).
   **After the miss** (GOG 4EBE:061A, the MISS update): DS:5542 is loaded from the missile's own object every frame;
   not cruising -> the boost 4EBE:01FE (velocity to body with 5542, only the nose part kept, + accel x step, back
   to world), with or without a target; cruising with a target -> the cruise vector 05E7; cruising without one ->
   gravity x step on the vertical velocity, nose along the velocity (a ballistic fall), as the listing and the
   remake. A nose row shorter than 256 (the truncating normalise) makes the boost settle where (1 - L^2) v = L a dt:
   the original's held SA-2 left the steering ~9 deg nose-up and settled at ~455 m/s, climbing on to the end of its
   120 s life without reaching cruise; the remake's left it level on a world axis (L = 256): no plateau, top speed
   at 24 s, then the ballistic fall into the ground at 38.5 s. Same code; the difference is the steering outcome
   under the two snap rhythms (GOG_BUILD's head-on debugger test found the steering matching).
7. **Missile / rocket lead.** With a missile or rocket selected the original computes the lead from that weapon's
   own model; only the gun's version is decoded. `done` (2026-12-10, found already covered): the missile model's
   predict (vtable 2498h +18h, loc_42E80) returns the zero vector, so the AI aims with the nose and the HUD has no
   missile lead; the rocket pod's predict (loc_45CEA: the gun fall with the PODR speed along the velocity) is in the
   CCIP sight (SCCockpit.cpp); the AI's GOG attack now takes W from the same predicts (item 12). Read in the listing,
   not re-read in GOG (the calls 1499:03c0 / sub_6469 are the same).
8. **Aim test differs between builds.** GOG: no skill roll, no bearing scaling. strike.asm: scales by
   cos(bearing/4) and rolls 3d6 against AA. The remake follows GOG; decide which is the reference. `done`: GOG's build is the reference (decided 2026-12-09, "Which code is the reference"), so the remake's GOG aim test stays.

## Low impact

9. **Area-relative ground objects sit 5 units lower in the original** (1A runway, 2A base buildings). Check the
   remake's terrain height there first. `done` (2026-12-10): the terrain agrees (the original's jet stands at 2585 on
   the MISN-1A runway, the remake's terrain there is 2585); the original's runway object is at 2580 (`objects.py`),
   its area-relative height, because the spawn (sub_51EDC and callees) never reads the terrain. The remake lifted any
   ground object below the terrain onto it (SCMissionScene); removed, so the runway is at 2580 in both. 2A's
   buildings take the same path (not re-measured live).
10. **Empty jet after an ejection** may keep thrust in the remake; the original's has none. Mostly visual. `done`
    (2026-12-10, code): GOG's force sum 5401:0631 tests flight +96h bit 5 (the listing's +75h bit 5, sub_48639) and
    zeroes the thrust (42e0:0af6) and aero (5401:0142) vectors, leaving drag and gravity; the bit is set by the AI
    ejection (sub_50FF) and the kill handler's bail-out. The remake's `SCJetpPlane::updateForces` now zeroes thrust,
    lift and side force when `ejected`, and the kill handler's bail-out sets `ejected` too. Remake check (MISN-8A,
    `ejtest.txt`, player ejects at 263 m/s, 3070 m): 140 m/s and 2745 m 10 s later, where the thrust used to hold
    the speed. In the original (`scripts/dosbox_x/eject_test.py`) the player's ejection ends the flight at once, so
    only an AI's empty jet can be seen falling (not watched live). Found on the way: the original's eject key needs
    Ctrl (sub_13100: scancode 12h with byte_722D3 & 30h, or the Ctrl key states 72DE5h / 72E1Dh; Ctrl+E ejected live,
    E alone did nothing); the remake ejected on plain E and now binds Ctrl+E.
11. **Wingman reactions to each order** (FOLLOW, DESTROY_T, DEF_T, AC) ported from the listing but not watched in
    the running original. `done` (2026-12-10) for the radio orders, live in MISN-3A (Gwen, "Phoenix", asks
    `dihgjklm`; `scripts/dosbox_x/orders_watch.py` sends C / receiver / line and samples the pilot's +10Ah, +136h,
    +14Dh, target and the distance; the remake's autotest has `comm WHO LINE` and `commlog`):
    - Menus: the same lines in both games at each step (status / break formation / return to base / maintain
      silence in formation; build formation after a break; return to base / help me! with enemy aircraft up).
      MISN-1A's STERN ("Hawk") and C-130 ("Cargo") offer only request status in both; MISN-2A's Janet is not a
      receiver at take-off in the original ("NO RECEIVERS").
    - Break formation: +136h = 1 at once; Gwen opened from 200 m to 8 km in 70 s, 500-700 m above. Remake: leader
      state 1, 4.4 km in the same time (the player's own flight differed). Build formation: +136h = 0 at once in
      both. Return to base with Gwen broken off: refused in both (original reply 00 "No can do", forced, state kept;
      the remake's LY > 12 / morale 4-5 test). Help me! with nothing on the player's tail: +136h = 0 in both.
    - Not watched: attack my target (needs a target in radar range), and the follow-order's engage (state 3), which
      `engage_watch.py` covered for 3b. No difference found.
    GOG's code for it (read 2026-12-10, `dis_gog.py 1911:0005`; states 0 and 3 ported in `followAllyOrder` / `gogWingmanEngaged`, 1911:0489 is the leader calls): order AA runs 1911:0005 when the
    leader (+132) is the player or the order is AA. A state byte +136 drives it: 0 = follow (the formation tick
    1911:21e3 first; if the player has a target (DS:509A) and the pilot is disciplined (1911:11fa): +136 = 3,
    +1F0 = +1F2 = that target, radio 10h forced; else a running maneuver, or with +1EA == 2 the selector, else
    17cd:0bd6 = navigate 1000 above the leader with its velocity + forward x 200 when the leader is under 1335 m
    above ground, else the pursuit maneuver on the leader); 1 = order AC on the leader (+FC = +124 = +132), run
    17cd:05e8 / 1521:01ae / wander, back to AA; 2 = heading home (2 s navigation, +164 = 1); 3 = engaged (a ground
    +1F0 gets the ground attack; continues at 1911:0489, not read). The DS:140D / 140E / 321C case (50 frames with
    DS:322F x 323D > 12C00h) also appears here. Compare with `followAllyOrder` / the comm-menu orders.

## Audit (decides which other items exist)

12. **Ports that may follow the listing's build.** Of the 271 routine names cited in `src/`, 38 match GOG at
    0.7 - 0.9, 18 below and 12 not at all (GOG_BUILD.md, "Files"). Check each against GOG's code and list the ones
    whose behaviour differs as new items (as item 3b was found). `done` (2026-12-11, commits 7e1c2d5, 6d6ed73,
    20ce382, 63d717a and the earlier ones named below): every Strike Commander routine cited in `src/` below 0.9 or
    unmatched is covered below or in GOG_BUILD / GOG_AI_BEHAVIOURS; the cited names left are Pacific Strike,
    the AIL drivers, the speech decoder and the credits (not in either STRIKE.EXE), sub_348C (cited for GOG's
    ovr006 already), and sub_477F0 / sub_4812B (the flight model, item 3). Checked
    (listing vs GOG code; notes `audit12_physics.md` / `audit12_flow.md` in the session notes, findings re-read in
    GOG before acting):
    - Fixed: **realism factor** sub_53D92 (GOG 5FB0:01C1): GOG penalises mid-air collisions, G effects and sun glare
      when *off* and the 360 AA radar by 2 (the listing: when on, and 200h, which zeroed the factor); GOG takes 0FDh
      for unlimited ammo when the mission has a GNTM chunk (DS:400h; none in the shipped missions). **Damage
      spread** sub_9C9A0 (GOG ovr079, raw A5290): systems are 23 fixed slots (names at raw 71030); each step's
      size is the room left in slot <round-robin position>, not in the system filled (GOG's bug, ported). **Eject**
      needs Ctrl (item 10).
      Consequence seen in sweep 165 (2026-12-11): a TU-20 hit by the harness's kill weapon can become unkillable: its
      wing hits spend nothing and its fuselage hits ~74 into systems already at 0, so the share stalls under DSTR;
      whether it dies depends on the slot positions the first hits roll (MISN-5A won in 164, not in 165 with the
      rudder shifting the rand sequence). Re-read 2026-12-11 (file A5290 +9A..145): the room is max[k] - dmg[k] of
      the k-th global slot, added to the k-th candidate, one pass from a random k until the damage is spent: the
      port is exact, so this is GOG's behaviour. **Real rounds kill it** (campaign_check `SC_GUN_TEST=TU-20`: the
      player's 20 mm round, 15 damage, through `damageAircraft`, 20 trials from fresh systems): every TU-20 down
      after 6-28 rounds, MiG-21s after 2-5. The unkillable TU-20 came from the harness's single 60000 hit; the
      harness now fires gun rounds at aircraft until they go down (sweep 169: MISN-5A won again). Live attempt
      (`scripts/dosbox_x/tu20_gun.py`, TU-20 re-placed 100-400 m ahead of the player, Space held): all three
      TU-20s went down, but also with the fire key not pressed, so by collision with the player; inconclusive.
      **Live test redone 2026-12-11** (`scripts/dosbox_x/tu20_hits.py`: mid-air collisions off, DS:5104 = 0; the
      target put 300 m ahead along the player's flight path every cycle, Space held 0.3 s; hits counted at the hit
      handler stub with their partner's vtable, gun round 3032h; Vulcan selected with W, unlimited ammo DS:5108 = 1
      after a first run emptied the gun; easy gun hits DS:5109 = 0). Control run without firing: no hit, target up.
      MiG-21s (MISN-5A's first wave, which has to die before the TU-20s spawn 28-30 km north): 5, 3, 3, 4, 3 gun
      hits. TU-20s: **33 and 21** gun hits (a third went down on 2 hits from another aircraft, vtable 25F6: not
      counted). Remake (`SC_GUN_TEST`, now `SC_GUN_TRIALS=500` and `SC_GUN_DIST=300` for the round's range, damage
      15 -> 14): MiG-21 median 3 (p10 2, p90 4), agrees; with the 50/25/25 split, **TU-20 median 9 (p10 7, p90 16), 21+ in 5.6 %, 33+ in
      3 %**, so both original TU-20s fall in the remake's top 6 %. **Explained, same damage model** (traced
      2026-12-11, `scripts/dosbox_x/misn5a_gun_trace.sh`, out/misn5a_gun_trace.txt): the hit's arg8 low byte is the
      touched part's zone code, which the damage routine (ovr079, file A5290) matches against each system slot's zone
      byte (names at file 70FC0h: 0 COCKPIT, 1 FUSELAGE, 2 LWING, 3 RWING, 4 ELEVATOR, 5 TAIL, 6 BIGSPHER, the last
      drawn 1 / 1 / 2 / 3 there: the 50/25/25 split). Second run: MiG-21s 3, 3, 2 hits (zones 1-3 mixed); TU-20s 20
      (15 LWING + 5 FUSELAGE), 15 (12 + 3) and 45 (40 + 5) gun hits: the rounds mostly touch the left wing, first in
      the TU-20's part order, and each kill comes once a few fuselage hits land, the wing zone (LWING 20 + FLAPS 6)
      holding far less than the ~60 of 149 points the 40 % threshold needs. The remake's damage model fed the same
      mix (`SC_GUN_PARTS=LWING:85,FUSELAGE:15`, 300 trials): median 34, p10 17, p90 64, which covers all five
      original kills (15, 20, 21, 33, 45); `LWING:1` alone never kills, `FUSELAGE:1` median 16. So the 6-28 rounds
      of the first test came from its BIGSPHER split, not from a different damage model. Where in-game rounds land
      depends on the geometry (both games run GOG's first-part-in-file-order test, `GunSimulatedObject::partTest`).
      Remake in game (debugger autotest `gunat DIST FRAMES NAME`, the live test's setup: target DIST m ahead along
      the player's flight path every 18 frames, its own heading kept, gun held; MISN-5A after two autopilots, the
      MiG wave gunned so the TU-20s spawn and fly their route): MiG-21s 2 (FUSELAGE), 13 (11 LWING + 2 FUSELAGE),
      2; TU-20s 91 (84 RWING + 7 FUSELAGE) and 504 (476 RWING, 25 ELEVATOR, 3 FUSELAGE), one still up after 24
      RWING hits. These passes were nearly head-on (170 deg between the tracks, logged by gunat). The rounds leave
      along the nose without dispersion from the gun 1.3 m left of the centre line (both games, sub_4E192 / HPTS),
      so head-on they pass at z +1.3 in the target's frame, inside RWING's box (z from +1.0), and from astern at
      z -1.3, in the gap between the wing boxes (-2.0 .. +1.0) where only FUSELAGE is touched unless the round is
      at wing height (y -2.0 .. -0.4); the vertical offset follows the angle of attack. The original's mostly-LWING
      mix with 16 % FUSELAGE fits passes from behind and to one side; its track angle was not logged. So the hits
      per kill follow the pass geometry, through the same part rule and damage model: no gap found. A shot-for-
      shot match would need the same pass in both games (log the original's track angle in tu20_hits.py).
      Passes from dead astern, both games (2026-12-11): tu20_hits.py --astern copies the player's matrix (+2Ch, 3x3
      int32 8.8) onto the target at every placement and logs each gun hit's round in the target's frame;
      debugger `gunat DIST FRAMES NAME astern` copies pitch / yaw / roll the same way, and its GUN HIT lines give
      the round's step in the target's frame. Original, MISN-5A run 3: TU-20s 25 (20 RWING + 5 FUS), 15 (10 RWING,
      4 FUS, 1 ELEV), 8 (4 + 4); the rounds cross 1-14 m right of the centre line and 2-5 m low. Remake: 135, 178
      and 115 hits, mostly LWING plus ELEVATOR, a few FUSELAGE; the rounds cross 4-16 m left at wing height. The
      copy turns only the nose: in the original the target keeps its own world velocity (measured on the wingman:
      10 m right, 36 m back, 8 m down of the player in 15 frames after a copy), so where the rounds cross follows
      the target's track against the player's, and the two AIs differ there: between copies the original's TU-20
      nose stays within 0-2 deg (10 once), the remake's turns 7-8 deg. With `gunat ... track` (the target's
      velocity also turned onto the player's track) the remake's rounds cross at the gun's own offset, 1.2 m left
      and about 3 m low (the player's nose sits 1-7 deg under its track in the remake; 2 deg in the original,
      wingman probe), the gap between the wing boxes, so FUSELAGE only: 18 hits for a kill (two passes cut short
      by the TU-20's climb got none). Every hit falls on the part its crossing point gives, and the hits per kill
      follow the part mix as in SC_GUN_TEST, so the gun and damage code show no gap; what differs is how the
      forced target flies, which is the AI's, not a gun test result.
    - Same behaviour (code generation, layout, profiling): sub_5828E, sub_48400, sub_392F2, sub_38D89, sub_46392 /
      sub_47140 / sub_47211 (GOG's mass is a 16-bit integer), sub_46F5E, sub_4791E, sub_221F2, sub_53A94, sub_75C18,
      sub_12DB3, sub_7A79E, sub_1EFFE, sub_3F87F, sub_8E450, sub_9F784 (the remake already as GOG), sub_16988 (likely).
      sub_441DC / sub_44DB9: GOG drops the listing's "closest approach beyond one frame" contact and fixes its
      wrong-object motion; the remake already behaves as GOG.
    - **Engine sound, ported 2026-12-11**: GOG's **Alt+E** (32B4:00F2) and the AUDIO screen's ENGINE button
      (A6E2:0555: (126, 89) 71 x 9, NEWBUTNS.SHP 5 / 6, 7 greyed without a sound driver) flip DS:5120h, record +82h,
      the last byte of OPTIONS.CFG (0 in OPTDFLT.CFG). Every frame (683C:0097) with it on: with a digital driver
      (DS:511F, "gusdg"...) the digital engine sound of the aircraft in view (6865:0564), else the listing's FM
      sequence 0Dh (657C:02E9, sub_59CFA: only with no music driver, DS:511C, and pitch-bent by the notch); off,
      both are stopped. The digital one is a state machine on sounds 16h-1Eh by the engine's throttle notch (+31h:
      0 off, 1-5 MIL, 6-10 afterburner) and the sound playing ([+8Eh]): start MIL 19h / AFB 1Ah when the notch
      leaves 0, loops 17h / 18h, MIL->AFB 1Ch, AFB->MIL 1Eh, shut down 1Bh (from MIL) / 1Dh (from AFB); the four
      transitions are cut after 2.5 s (frames x DS:322F > 280h, DS:322F being the frame time in 1/256 s), the two
      shut-downs play out; a new aircraft in view goes straight to its loop. The sound ids are the remake's pack
      ids: 28 (named ENGINE_MIL_SHUT_DOWN) is MIL->AFB, renamed. Remake: SCStrike::updateEngineSound (the player's
      aircraft, channel 5, the listing's distance volume kept), replacing the throttle keys' own engine sounds;
      `[Sound] engine`, on by default (the remake always had an engine sound); Alt+E action ENGINE_SOUND_TOGGLE.
      Checked headless on MISN-1A (`throttle` steps): 1A 18 1E 17 1B 19 17 1C 18 1E 17 1B, as the table; `opt 26 0`
      stops it; the button drawn. The FM sequence is not ported (no FM sound effects in the remake).
    - New, not ported: **rudder pedals** option (DS:5107h, joystick
      axis 1, 34CC:00FA); Alt+J calibrates joystick 0 only; sub_12FC9 sets a new profile byte +96h (2 if FL > 12,
      1 if > 6), never read (2026-12-11: the only byte accesses to a pilot record's +96h are its two writers,
      1C0FB / 1C2AC: nothing to port); sub_55868 shifts on |x| or |y| or |z| (only an exact boundary differs).
    - Map fixes: sub_47140 -> 534F6 (corrected in the tsv); sub_13100 starts at 1C44:0003; sub_55868 -> 61BA4;
      sub_5AB79 -> 683C9; overlay routines are at gog_file + 7E00h for `dis_gog.py`.
    - Sweep 158 (these fixes, item 10, `SC_DAMAGE_LOG=1`): all 15 missions as sweep 157. Every hit in that log is
      campaign_check's own kill weapon (type SWPN, WDAT damage 60000, `mission_check.cpp`), which GOG's signed
      16-bit damage word (ovr079 +1C: `or di, di; jg`) could not even hold; no game weapon comes near it (WDAT
      damage is read as a signed word, plus 10 x DAMG for a missile). Not a gap.
    - AI routines below 0.9, the no-match ones and the 0.85 - 0.9 band (notes `audit12_ai.md` / `audit12_rest.md`),
      re-read in GOG (GOG_AI_BEHAVIOURS 2.9). Ported: the **talk gate** (VB, not TH; messages 6, 8, 10h, 11h, 13h,
      20h; 30 s for the last band), **3 / 6 -> 1Fh** one time in 64, the **hit call** without the listing's
      ground-shooter 13h, GOG's **13h wingman warning** while a gun site fires at the player from within 2000 (live:
      DS:165E pulses during the MISN-8A AAA pass; the remake's call not seen headless, the test runs pass no site
      within 2000 outside the autopilot), **no "store fired at the player" flag** (DS:509C / 1645 have no writer
      and stayed 0 live in MISN-1A and MISN-8A: no 11h call, no camera auto-switch on it), the **think** without the
      listing's retarget-after-launch, ace threat break and stall / ground reflexes, the **Immelmann** blocked by
      damage (not the gear), the **ejection** from the climb-out / slow-recovery ticks below 200 with damage (no
      same-side test). All under `SC_LISTING_COMBAT` for the listing.
    - Same or nothing to port: sub_8DB90, sub_8DD3D, sub_3F7CA, sub_79DA0, sub_59B10, the thunks sub_6AEF3 /
      6C76C / 6C946 / 6CE60 / 6CF49 / 6C0E0, sub_43D43 / 43D9B (the remake already as GOG), sub_48862's elevator gain
      (already per aircraft), sub_19D0 (an AIL driver offset, not a listing routine).
    - GOG's **type-13h ground attack** is a different design (GOG_AI_BEHAVIOURS 2.9): its approach (30 deg, 2000 /
      3000 / 4000, speed 100 / 300, the extend leg on the whole reversed line, no pitch commands) is ported in
      `updateGroundAttack`, and so is the bomb tolerance (20 + (33 v - 3200) dt, 16-bit wrap below 100, +150 on a
      1 + 3 x random(6) roll over AG), and GOG's bomb predict (loc_41311 mode 3 with GOG's argument: the fall is
      computed from the target's height above sea level, not the drop height). The sweep has almost no AI ground
      attack (MISN-5A's TU-20s reach state 1 and are shot down); watched live instead (item 6, GOG_AI_BEHAVIOURS
      2.9): the original's TU-20s circle the base for 16+ min without destroying their target, the remake's now
      need 14.6 min and three bombs (10 min and one bomb with the listing's drag predict). One run each.
    - New, not ported: sub_48862
      quantises the pitch stick to 1/16 (keyboard stick, a skipped gap); sub_22F53 / sub_28F08 add a per-frame
      DS:163E value (2026-12-11: a once-a-frame cache of the player's ground query 422C:038D, which sub_46889 /
      49C2E / 4AED8 / 53586 (GOG 52D2:0000 ...) return for the player instead of recomputing: nothing to port); sub_59CFA's engine sound: GOG's FM fallback only, see the engine sound above. The FLIGHT screen's
      two extra buttons (be7e:0995, images from FONTS\NEWBUTNS.SHP: RUDDER 0-2, REALISTIC 3 / 4, ENGINE 5-7):
      RUDDER at (17, 131) is the rudder-pedal axis (DS:5107h, not ported). **REALISTIC, ported 2026-12-11**: record
      +68h (DS:5106h, OPTIONS.CFG byte 17h, 0 in OPTDFLT.CFG, set to 0 at start-up by sub_90923 before the file is
      read, untouched by the ROOKIE / VETERAN / ACE presets and the realism factor). The jet dynamics loader (ovr109
      d10a:0953, listing sub_A5D18 has no such test) builds `<first 7 letters of the file>H.IFF` and, if it exists,
      reads FORM DYNM from it instead of the aircraft's own file; only F-16DESH.IFF ships (THRS 99600 N instead of
      150000, JDYN induced drag 0.2 instead of 0.047). No player test there: every F-16 of the mission takes it.
      Changing the option in flight reloads the player's object only (be7e:1474, via DS:5092). Remake: the button at
      (122, 132) 73 x 10 (SCFlightOptions), key `[Options] realistic_flight`, SCMission::loadEntityDynamics /
      RSEntity::loadDynamicsFrom, SCJetpPlane::reloadDynamics (fuel kept). Checked headless on MISN-1A: both F-16s
      load 99600 N / 0.2 with the option, 150000 / 0.047 without; `opt 25 1` / `opt 25 0` in flight reloads the
      player only, mass (fuel) kept.
    - Compared in detail (2026-12-10): sub_A6D3 (GOG 17cd:03c2, same 11-case table 17cd:05bc; only A7 differs: GOG
      also ends DESTROY_T when no weapon of the target's kind is loaded, mask FCh / F03h, 3922:287e; the remake already
      does, `canHoldOrder`), sub_44071 (GOG 504e:0141, same, the state passed as arguments instead of globals),
      sub_553CF (GOG 611e:054c, same, the listing's sub_55920 wrapper inlined). sub_73940's pull-out limit (+E1h =
      min(9 max(FL, 8) / 32, 5) g) has no GOG writer found (no C800h / 5A00h / 500h pattern; GOG's pull-out g callers
      compare against a fixed 4 g for the player); the remake uses it only in the listing's tournament / reflex
      scorer for ID 14, which runs only under `SC_LISTING_COMBAT`. Nothing to port.
    - The 0.9 - 1.0 band (2026-12-11), with `scripts/decomp/const_diff.py`: the shape match ignores immediates, so
      even "identical" routines could differ in a threshold. It aligns each matched pair, reports aligned
      instructions whose numbers differ (moved data addresses filtered out) and, with `--struct`, the instructions
      only one build has; routines Ghidra cut short (sub_3E744, sub_51106, sub_54121) are disassembled from the EXE.
      All 245 cited routines at 0.7+ for constants, and the 46 cited at 0.9 - 1.0 structurally. Ported: **SMART
      TARGETING** passes over an aircraft whose pilot has ejected (sub_3F8C0 +A6Bh, GOG 4A41:0A84; both builds,
      the remake lacked it: an AI that bails out of a live jet stayed lockable). GOG compares the candidate's team
      with the player's instead of FFh / 0: the same here (the 27 missions use teams 0, 1 and FFh only, the player
      on 1). Everything else is the same behaviour: unit changes (sub_E246 150 / 30 deg in 8.8 vs whole degrees),
      struct layout (bit flags -> bytes, string lookups -> slot bytes: sub_49242 FLAPS, sub_75746 LANDGEAR), a
      dirty-flag cache (GOG 55472 recomputes the per-system shares remaining / max only after a hit; the remake's
      `componentGain` reads them live), normalisation with an overflow pre-shift (611E:09C4), the speed truncated
      to whole units before scaling (sub_8548), sound and animation calls by id (sub_15155, sub_3E744's launch
      sound, sub_7A054's AUTOPILT), and items already ported (sub_CB45's 1Fh, sub_CC7A's gate, sub_3E744's missile
      at a pilot's +1ECh, SCAIBrain.cpp "GOG 4fbb", sub_53D92, the DS:163E cache).
    - **Combat music** (2026-12-11; GOG's 13th frame event, 164E, led to it). GOG rewrote the tune selector sub_59302
      (6519:0004, every 16 frames from 683c:018c) and its fallback sub_5923A (6502:0061); the remake followed the
      listing. GOG's: no pass while 20 plays or is asked for, nor within 15 s of asking for 0Eh / 0Fh; the fallback
      first (a won, finished mission: 0Ch once the enemies are gone, again within 45 s, then 14h if 20 was ever
      asked for); with enemies: **9** the tail threat; **5** the player on an enemy's tail (DS:164D: an enemy
      pursuing the player in gun range with the player's nose on it, 16e0:0108, or jinking from it, 1690:00ce; the
      listing's 5 was an enemy on the player's six); **7** the player's damage total rose since the last sample
      (taken once a second; the listing: 75 % damage); **6** a gun site firing at the player, or an enemy attack
      tick (DS:164E, 1724A) within 20 s (the listing: 35 % damage); **4** an enemy aircraft; **13h** sites only.
      "Enemy" has no distance: an enemy AI thought this frame (1646) / an enemy site ticked (1647, every tick); the
      listing scanned 10 nm. A missile at the player (DS:509C) has no writer. From the kill handler (sub_5AA49) the
      fallback uses the last pass's flags: 0Dh when they were 0, no 19 for the last aircraft. Live (MISN-1A,
      `scripts/dosbox_x/music_watch.py`): 1653 set all along, 4 long before the MiGs, 6 for ~20 s after an attack
      tick, then 9 held through the fight. GOG's tail threat (5096) has a second writer the remake lacked: every
      enemy attack tick on the player (1720:00a0 -> 1499:0517, the listing's sub_6977) marks it when the player is
      within 30 deg of the enemy's nose and of the player's velocity, at any distance. Ported (`onMusicUpdate`,
      `gogMusicFallback`, the attack / pursuit / jink ticks; the listing's under `SC_LISTING_COMBAT`). Remake
      MISN-1A after it: 1 -> 4 -> 6 -> 4 -> 9 held, as the original (before: 9 / 6 alternating every pass).

## Mission comparisons

13. **MISN-2A compared in both games (2026-12-11, `MISN-2A.md`).** Spawns, Janet's escort and the time until the
    hands-off player is shot down (about 65 s after the first autopilot) agree. Fixed: INSTANT DESTROY (opcode 94h,
    sub_524EB, GOG 5E271) skipped the on-destroyed program and froze a killed aircraft in mid-air. MISN-2A's Learjet
    destroys itself 3 s after it appears, and its on-destroyed program sets flag 1, the mission's success flag. The
    remake never set it, so the mission could not be won. After the fix the flags match the original's
    (`0 1 0 1 1 1 0 0 0`, read live with `m2_flags.py`). Left: the dead aircraft's fall (`done` below). The original's
    Learjet wreck keeps about 150 m/s, climbs, then dives in about 31 s; the remake's loses its forward speed and
    sinks at about 36 m/s. Sweep 171: all 15 missions as sweep 170.
    **Radio (2026-12-11):** logged at the queue in both games (`radio_queue_watch.py`). Fixed: the Learjet's
    scripted kill now says 0Ah, as the original's does, and Janet no longer queues "Hostile at six o'clock!" twice
    (the leader calls read the tail threat as of the last think, as sub_BD3F runs after the follow handler's forced
    10h). The queued messages now match the original's.
    **Wreck fall `done` (2026-12-11):** GOG's flight on-destroyed (5401:2e62, called by the kill handler) sets
    flight +96h bit 5, the bit an ejection sets: no thrust or lift, and zero angle-of-attack and sideslip commands,
    so the nose weathervanes into the airflow. It also stores a random roll byte (+98h). The remake's wreck kept its
    attitude, stalled, and the induced drag held it to 35 m/s. It now falls as the original's does: drag
    k = 1.4-2.3e-4 per metre against 1.3-2.9e-4, read live with `wreck_track.py`. The 112 m/s first noted for the
    remake was the wreck a second after the kill. Comparing the Learjet from its spawn (2026-12-12): the spawn agrees
    (offset, heading, 140 m/s, level). In its 3 s of life the original's climbs at ~48 m/s, reaches ~180 m/s and
    turns 40 deg; the remake's pursues the player (maneuver 7), level at ~140 m/s. `done` (2026-12-12): the
    original's Learjet flies the navigate maneuver (15h). GOG's order handler gives an airborne AI with no order
    (FFFFh, 17cd:066b) the station point or the wander and counts that as acted, so its combat goal never runs. The
    remake now does the same (`executeGoalAction`, OP_NOOP). This changes every airborne AI without an order; sweep
    174 is the same as 173 (campaign_check destroys enemies directly, so it shows little of this).

14. **MISN-3A compared in both games (2026-12-12, `MISN-3A.md`).** Four remake runs (the autopilot shifted by 0-150
    frames) and three original runs (`m3_watch.py`: every plane's position and running maneuver each second).
    Fixed: the zoom climb's score (GOG 1797:020e) starts at 0, not 3. Its 1000 m and floor tests are on the height
    above ground (4E91), not the distance; the Immelmann's +3 (1797:0108) is too. Before the fix, a MiG with the
    player behind it zoom-climbed 22-24 times in a row and flew 33 km away. Now both games' MiG-29s pursue at 1.27-1.30
    times the player's speed, close to 1.5-2 km about 100 s (game) after the autopilot, and start attack passes
    (on Gwen, then on the player) at about 110-116 s. This changes every AI dogfight where the MVRS list has code 4
    or 5; sweep 175 is the same as 174.

15. **Fixed simulation tick (2026-12-12).** STRIKE.EXE steps everything once per drawn frame by DS:322F, which its
    frame timer (5b34:07b2) sets to 1/fps truncated to 1/256 s, fps clamped to 25: 10/256 s at 25.6 frames a second,
    as read live at `cycles = fixed 25000`. The remake stepped once per rendered frame by the smoothed display time.
    Now flight models, AI, weapons, debris and the mission tick at a fixed 10/256 s (`GameTimer::SIM_DT`,
    `takeSimTicks`, `SimScope`), however fast the display runs; the frame is drawn with aircraft, ground objects and
    weapons interpolated between the last two ticks (`SCRenderInterp.h`). `tps` is now a float (25.6).
    campaign_check steps the same tick. MISN-3B runs agree with the earlier ones.
    The tick changes the order of `rand()` draws, so dry-run outcomes move: in MISN-5A one TU-20 is never destroyed
    by the gun (the GOG damage split, sized from the slot table, stops landing), the run holds to the 45-minute limit
    with over 100 000 hits logged, and air mode ends NOT_WON 5/6 (sweep 175: WON 6/6). Whether the original can leave
    a TU-20 like that is not checked.
    Old (72a49e2) against new, MISN-5A air, `SC_DAMAGE_LOG=1` (which now prints the damage % and every system): the
    same kills up to TU-20#6, then TU-20#7 dies on its 7th hit in the old build and never in the new. After its 7th
    hit in the new run it stands at 38% of its 40% threshold and is locked: `damageAircraft` sizes each step from the
    room left in table slot <list position>, and every system with health left sits at a position whose slot is
    empty (LWING [LWING, FLAPS] and RWING [AILERON, RWING] map to ENGINE / FUEL, both 0; the fuselage's HYDRLIC,
    HARDPT1/3/5 to AILERON, LANDGEAR, BRAKES, GUN, all 0). Same code, different hit order. If GOG does index the
    23-slot table by list position, the original can lock an aircraft too: shoot a TU-20 there to check. Each hit
    also throws debris, so the locked run slows down tick by tick; `run_missions.ps1` caps MISN-5A at 2 game minutes
    for now (`-MissionMinutes`).
    **Checked in the original (2026-12-13, `scripts/dosbox_x/lock5a.py`, from the save state misn5a_tu20).** The
    original does NOT lock. Its TU-20 record (at B122:0004, above 640 KB: why `lock_test.py`'s conventional-memory
    scan found nothing) has GOG's maxima, 134 in all: ENGINE 5, FUEL 5, RUDDER 5, ELEVATOR 10, AILERON 6, LWING 20,
    RWING 20, LANDGEAR 1, FLAPS 6, BRAKES 5, HYDRLIC 10, GUN 5, RADAR 5, RADIO 2, PLAYER 5, HARDPT1-8 3 each. The
    remake's TU-20 adds FLCS 5 and comes to 149. Control (TU-20 8B4C, untouched): down after 11 damage calls at
    62/134 (46%). Lock (the same TU-20 from the same state, the remake's locked dmg[] written before its first damage
    call): the calls still add (HYDRLIC 0 -> 10, HARDPT3 and HARDPT5 0 -> 3, 47 -> 63 of 134), and it goes down after
    10 calls. So the remake's immortal TU-20 is a port difference, not GOG behaviour.
    **Fixed (2026-12-13).** GOG's loader (ovr080 +48h, file A5488) builds the 47h-byte record from SYSM record by
    record: slot = the system name's index in the 23 names, 0 (ENGINE) when it is not there (+0, file A5440); max =
    the value's low byte, dmg = its high byte; zone = the zone name's index, 0 (COCKPIT) when it is not one of the 7
    (seen live). The TU-20's file has ENGINE 15/FUSELAGE, FLCS 5/COCKPIT and RUDDER 5/RUDDER: FLCS overwrites ENGINE
    (5, COCKPIT) and RUDDER goes to COCKPIT, 149 -> 134, exactly the live record. The remake now does the same
    (`SCMissionActors::applyGogSystemTable`, from `RSEntity::sysm_records`, run before `system_health` is copied; the
    cockpit damage display finds a system by name in any zone, as the F-16's ENGINE / RUDDER / ELEVATOR move too).
    MISN-5A air: WON 6/6 in 6.4 game minutes, TU-20s down after 8, 9 and 17 damage calls (original 11 and 10 in the
    two runs above). The MISN-5A cap in `run_missions.ps1` is gone.

16. **MISN-3B compared in both games (2026-12-12, `MISN-3B.md`).** In the original the player's wingman (Miguel)
    slips back from his slot by 2-3% of the leader's speed, then engages the MiG leader at once; in the remake he held
    the slot exactly, broke for 4 s instead, and the MiG wingmen never left formation. Measured inside GOG's formation
    guidance (1911:17f2, `form_probe.py`): the autopilot jump leaves the player's orientation frame with a nose row
    of length 0.944 (the jump direction normalized with the approximate length, sub_5593A -> sub_5828E), which the
    flight model keeps until the stick moves, and 17f2 multiplies the motion by DS:322B (the frame rate clamped to
    25) while a frame lasts 10/256 s (x 0.977). The remake now does both (`SCPlane::frame_nose_scale`, set by the jump
    and cleared by the first stick input; `formationGuidance` velocity x min(1/dt, 25)): Miguel slips (1055 -> 1297 m
    in 65 s) and fights the MiG leader with gun attacks as in the original. The slip starts about 60 s later than the
    original's. **Rechecked 2026-12-13** after the average frame rate (24.75), the 1.098 game clock and the slot on
    the short frame (item 17): Miguel reaches the slot 1012 m back at 24 s after the jump and slips to about 1460 m at
    95 s, 6.5 m/s (original: 1000 m at 20 s, 1530 m at 95 s, 7.1 m/s); he fights the MiG leader (bearing 51) about
    123 s after the jump (original about 110 s). The late start is gone.

17. **MISN-3C compared in both games (2026-12-13, `MISN-3C.md`)** `done` (2026-12-15, the start after the jump fixed). Fixed: the remake's game state
    started with no wingman, so `TEAM0` (the briefing's pick) had no pilot when a mission was loaded straight in;
    the original's untouched state casts Billy (read live), and `GameState.wingman` now starts as `BILLY`. The MiG-29s
    come only once flag 3 >= 4 (targets destroyed); both games' runs set it over the target (`setflag 3,4`,
    `m3c_watch.py`). Route and fight shape agree. Open: Billy slips back 4.4 m/s in the remake against 10.7 m/s in the
    original (2 original runs, 3 remake runs, each consistent), so the MiG leader reaches the player (60 m, gun
    attack) instead of meeting Billy 2.4 km back and turning away, and Billy breaks on the tail threat instead of
    engaging the MiG-29R at about 200 s. Cause found (MISN-3C.md): the original flies at 22.85 fps on average here,
    and 17f2 keeps 322B x 322F = 0.960 of each step (0.977 at 25 fps, the remake's fixed tick). **Modelled
    (2026-12-13, user's choice of a global average):** 322B is now `GameTimer::ORIGINAL_FPS` = 24.75, the average
    over six missions' logged frames (0.967 kept), in the formation step, attitude servo and parachute weathervane.
    Billy now falls back at about 10 m/s (1.4 km after about 240 s) against the original's 8.7 m/s (1.64 km at 260 s);
    left: the original's Billy starts about 470 m behind after the jump, the remake's on the slot. Sweep
    179 (Billy now flies in MISN-3C, 5BB,
    7A, 7C, 12B, 13A) is the same as 178.
    **The start after the jump, fixed (2026-12-15):** probed live from state `misn3c_pre2` (`form_probe.py` from the
    second press, `out/m3c/probe_jump3.txt`), the original's Billy starts on the jump's line-up spot (100 m back,
    199 m across, as the remake's) and the formation step itself carries him 28 deg inward and back: 72 m across and
    207 m back within 3.5 s, then out to the slot from behind. His 32-entry leader-nose history (4 s) still points
    along the heading before the A press: GOG's flight records nothing during the fly-by. The remake's history held
    the line-up heading, for two reasons: the held wingmen kept thinking through the fly-by (their formation step
    recorded 204 frames), and the jump's `processEvents` delivered the frame's AI refresh before the wingmen were moved,
    so Billy, 33 km from his slot, left formation and refilled the history with his own nose. Now the jump moves the
    whole flight first and a wingman held on the line-up (`SCMissionActors::autopilot_held`) does not think. The
    remake's Billy goes 173 -> 89 m across and 141 -> 238 m back in 4 s, and from the player 415 m at 20 s (original
    421, before 356), 455 at 43 s (496), 508 at 60 s (611): the later slip (about 3 m/s against 5-6, original under
    DOSBox-X at 30 frames a second) is the frame-rate keep factor of the global average. `SC_FORM_LOG` now also prints
    `FORMREL` (wingman, slot and mean nose in the leader's frame, as `form_probe.py` gives them) and why a wingman
    leaves formation. Sweep 198 = 197.

18. **The original's game clock runs 5-15% fast (2026-12-13)** `done` (user's choice: the average). Measured live
    (`scripts/dosbox_x/game_clock.py`: per frame, the player's distance moved / speed, and the sum of DS:322F, against
    DOSBox-X's emulated time; both agree to 0.1%). Game seconds per real second, after take-off:
    MISN-1A 1.058, 2A 1.053, 3A 1.104, 3B 1.147, 3C 1.076, 5A 1.152 (average 1.098). The remake runs at 1.000.
    Cause, in the code: the PIT runs at 120 Hz (2c10:05df, divisor 26D7h). The frame timer 5b34:050f takes the elapsed
    time from FUN_32ae_022d = (IRQ0 count DS:1412 x 26D7h + the counter's position in the period) / C6h, a 6026 Hz
    tick it treats as 6000, and sets 322B = 6000 / ticks (waiting while that is over 25). At the end of each frame
    (5b34:07f8) it zeroes DS:1412 but not the counter's phase, so every frame is also credited with the part of the
    120 Hz period that had already passed when the last one ended: about 4 ms a frame. The faster the machine, the
    larger that share: at the 25 fps cap the frames really last about 34-35 ms (29 a second, MISN-3B/5A) while the
    game steps 10/256 s each. Not machine-specific; a slower machine only dilutes it. **Modelled:** the remake's
    simulation clock (`GameTimer::takeSimTicks`) runs `GameTimer::ORIGINAL_CLOCK_RATE` = 1.098x real time, so the
    game and the debugger's autotest (60 frames = 1 real second) now step 28.1 ticks of 10/256 s a real second
    (checked: MISN-3C's 6010-frame autotest gives 2218 formation steps against 1972 before). `campaign_check` counts
    game ticks itself and is unchanged by this.

19. **MISN-4A compared in both games (2026-12-13, `MISN-4A.md`)** `done` (sweep 182 = 181). Route, the SU-27s'
    spawn and turn, Billy's station 2.3 km behind and the leader's missile attack from about 2 km astern agree. Fixed:
    the player's hit shake. GOG's plane update (488d:0368, listing seg087 loc_3E115) turns the player's 8.8 frame for
    1 s after every hit, by +-timer degrees about the pitch and then the up axis with an orthonormalise after each,
    the sign flipping every frame; the 8.8 rounding makes the turns add up. Read live: one missile hit took the
    hands-off player's nose 5 deg down (climb +9.8 -> -19 m/s, kept). The remake's player flew on climbing after two
    missiles; it now dives as the original's does (`SCJetpPlane::hitShake`) and flies into the high ground. Damage per
    hit agrees (30 of 139 for the first missile in both). Tools: `player_hits.py`, `shake_log.py`, `M3C_NOW=1`.

20. **MISN-4B compared in both games (2026-12-13, `MISN-4B.md`)** `done` (sweep 183 = 182). Route, the MiG-29
    pairs' activation and the attack rhythm (4 s attacks opening with a 12-frame burst) agree. Fixed: the gun
    round's flight. GOG's round (vtable 3032h, think 58D5:0F6A, move 58D5:1116) lives its TRCR life (2.0 s for the
    20 mm), loses 7/256 of its velocity a frame, falls at 9.8 m/s^2 and scatters by a growing +-s (0.2 -> 1.0 m) a
    step; it stops near 1650 m. The remake's flew 15 km under a made-up drag, so bursts from 1-1.3 km still reached
    the player (and passed low). Now bursts from beyond about 750 m fall short and the MiG hits from 400-760 m. The
    remaining low passes at 600-700 m are that flight (drop plus the drag on the common climb), with the aim exact.

21. **MISN-4C compared in both games (2026-12-13, `MISN-4C.md`)** `done` (sweep 184 = 183). Autopilot stop, the SU-27
    pair's placement and missile attack, Billy's engagement and the player's loss at about 220-240 s agree; Billy's
    split-S / pursuit choice is GOG's (7 +- 1 against 5 +- 1, the pursuit keeping ties). Fixed: a missile's blast.
    The remake set it off at the start of the missile's last step, 35-55 m short of the target, so it never did
    damage; GOG's collision pass runs on the moved objects and the explosion starts where the step ended. Now the
    Sidewinder's blast hits the F-16's COCKPIT for 13-16 (original 16) and its pilot slot kills the player after one
    or two missiles, as in the original (killed at 40 of 139); the dead player drops out of the leader's target
    choice and it turns on Billy, as the original's did. Tools: `SC_SEED`, `SC_PILOTLOG`, `misn4c_pre` state.

22. **MISN-5B compared in both games (2026-12-14, `MISN-5B.md`)** `done` (the engagement; the turn's speed loss
    is item 23). Autopilot stop, the first MiG-21
    wave's arrival and first pass, the MiG-21's mass, thrust and acceleration, and the gun attacks that all fall
    short agree. Differs: the remake's lead MiG comes back to the player about 60 s sooner, so Billy engages at
    150 s (original 220-250 s): after the head-on pass it turns back at 8-9 g and 21-25 deg/s where the
    original's makes 6-7.7 g and 13-20 deg/s on the same command, bleeding 24-31 against about 10 m/s^2.
    **Fixed (2026-12-14):** GOG turns the airframe with a 24.8 integer matrix, a byte cosine table and floored
    products (GOG_BUILD.md "The attitude step"); at about 1 deg a frame half the turn is lost. Ported for AI planes
    (`SCJetpPlane::gogRotate`): the MiG now turns 14-20 deg/s, about 7.5 g; sweep 185 = 184. Billy's engagement on
    the lead MiG's second pass is the original's too (`six_watch.py`, no stops: the MiG's pursuit tick marks the six,
    Billy calls 10h and engages in the same frame), 84 s after the first pass in the original's state run against
    72 s in the remake; the earlier "the original does not engage" came from whole-mission flights, which vary.
    States `misn5b_pass` (Billy's clock 139.1 s), `misn5b_accel` (154.7 s).

23. **The AI turn's speed loss (2026-12-14, `MISN-5B.md`)** `done` (no change: the original's spread). After the
    head-on pass the remake's MIG-21A bleeds about 17 m/s^2 in its turn against the `misn5b_pass` original's about
    8-10. That original passed at 294 m/s; a fresh original flight logged with `runin_log.py` passes at the remake's
    speed (same thrust and drag on the run-in, q about 41000), puts out the speed brake on the same speed-hold rule
    (over 70 m/s above the wanted 250) and flies the remake's turn: throttle steps, turn length and post-turn q
    within half a second and 10 %.

24. **MISN-5C compared in both games (2026-12-14, `MISN-5C.md`)** `done`. Fixed: the autopilot's live-enemy
    count read a scene's cast entries as actor ids; they are PART positions (GOG sub_52D45, as the scene activation
    and `spawnCast`). In MISN-5C the NAV 1 scene's 14 / 15 are a neutral truck and ZSU-23 but the remake's actors
    #14 / #15 enemy guns, so the first jump stopped 19 km short and the later ones did nothing. Now the jumps land on
    NAV 1 and at the Mirage scene as in the original. The Mirages' first turn: item 25. The fight agrees: a Mirage's
    first Sidewinder hits the hands-off player 4-6 s after launch in both games and kills it at once in two original
    runs of three (direct COCKPIT hit, the pilot slot) and in the remake (`fight_log.py`, `player_hits.py` from the
    new `misn5c_mirages` state, saved by the new `fly_save.py`).

25. **The AI's bank hold settles in GOG, hunts in the remake (2026-12-14, `MISN-5C.md`)** `done`. MISN-5C's MIRAGEA
    swung its bank 16 <-> 123 deg with full roll stick for seconds and pulled only in short windows; GOG's settles on
    its third swing (0 -> 120 -> 57 -> 73) and pulls for 2 s. The controller reads the bank with GOG's own routine
    (611e:2bb9, `SCPilot::gogBank`): 90 - acos from a 257-entry table of (up . horizontal right) / |right|, so near
    90 deg it jumps a few degrees at a time (81 -> 97 live); the bank hold ends its full stick on the way back sooner
    and the swing stops short. Now 0 -> 123 -> 33 -> 98 -> 70, held 70-72 from 3.7 s. MISN-5B's MiG still turns 17.4
    deg/s after the pass (original 13-20). The player's death to the Mirages' first Sidewinder agrees (item 24).
    Sweep 191 = 190.

26. **MISN-6A compared in both games (2026-12-14, `MISN-6A.md`)** `done` (no change). One autopilot jump to the
    F-15 scene; an F-15 7.5 km behind the hands-off player launches Sidewinders 13.4 s apart (remake 13.5), each
    reaching the player after 15.4 s (remake 15.3), and the second hit kills it in both. `fight_log.py` now logs
    every launch attempt (3922:10fe's result): the original's F-15 tried 88 times and locked twice.

27. **MISN-6B compared in both games (2026-12-14, `MISN-6B.md`)** `done` (no change). One autopilot jump to the nav
    point (the later presses do nothing in both); the two A-10s take off from the field there as the player comes
    north and climb slowly side by side, matching within about 100 m at the same player position; no AI launch
    attempt in 150 s in the original, no fire in the remake.

28. **MISN-6C compared in both games (2026-12-14, `MISN-6C.md`)** `done` (no change). One jump to the F-18 pair's
    scene; their spawn agrees within about 650 m, the leader goes into its attack (16h = 22) at 2277 m (remake
    2164 m) and launches. The first Sidewinder kills the hands-off player in the remake and in one of two original
    runs (direct COCKPIT hit, the pilot slot); in the other it missed and the second's hit did not kill.

29. **MISN-6D compared in both games (2026-12-14, `MISN-6D.md`)** `done` (sweep 192 = 191). Jump, the Sentry and the F-16R
    pair's spawn and their diving head-on pass agree. Fixed: the remake's pursuit and attack steered through the
    listing's `guidanceSolution`, whose 200 m deck and dive limit (a half-g pull-out radius, 2.5 km at 330 m/s) made
    the F-16Rs level off 1000-1400 m above ground after the dive. GOG's ticks write the line of sight to 4E6B as it
    is (167c:0779) and the stick controller steers to it; their ground protection is the climb-out (1797:0161). In
    three original flights the F-16Rs went down to 300-840 m above ground (the new autotest `groundat` reads the
    terrain under the original's positions), climbed out, and one zoom-climbed (repeated, as a zoom climb right
    after another gets +3); once it climbed away to 18 km. Now `CmdGogSteer` goes to the controller directly: the
    remake's F-16R#5 climbs out at 978 / 454 m, zoom-climbs three times and pursues from 9-16 km; #6 alternates
    climb-out, pursuit and attack at 4.4-4.9 km, as the original's 89B6 at 3.5-4.2 km. MISN-5B's MiG turn is the
    same. Left: #6 bottoms out at 54 m above ground (original 325 m); the hands-off player is still killed (original
    alive after one hit in the one fight_log run).

30. **MISN-7A compared in both games (2026-12-14, `MISN-7A.md`)** `done` (no change). One jump to the SURF2 pair's
    scene (landing within 300 m); the leader launches at the hands-off player about every 5.6 s (original 104.1,
    109.8, 115.5 s; remake about 5.5 s, from 5.4-4.7 km), then the original's turns on Billy. The player dies to
    the first hit in the original run, to the third in the remake.

31. **MISN-7B compared in both games (2026-12-14, `MISN-7B.md`)** `done` (no change). One jump to the nav point's
    Goon pair (landing within 400 m); one launch at the hands-off player and the first hit kills it, in both.

32. **MISN-7C compared in both games (2026-12-14, `MISN-7C.md`)** `done` (sweep 193 = 192). Jump within 300 m, the Goons'
    attack and one missile hit on the player agree. Fixed: an entity with no shape (the runway extension markers
    RWYEXT18 / 27) kept an inverted bounding box (min FLT_MAX, max FLT_MIN): its radius skipped the broad phase and
    the slab test passed whenever a round lay on its negative side, so a Goon's burst at the player "hit" the
    friendly runway extension 280 km away, destroyed it and made the kill call "Trespasser eliminated". Such a box
    is now zero at the centre, and max starts at -FLT_MAX (FLT_MIN is the smallest positive float). The remake's
    player then flies into the ground after a gun round takes its right wing: GOG's lift is also scaled by the
    wings' health (flight +7Eh, 5401:16ce: (max - damage) of LWING + RWING over their max), so that is GOG's rule.


33. **MISN-8A compared in both games (2026-12-15, `MISN-8A.md`)** `done` (sweep 194). Both jumps land within
    1 km of the original's, and the F-16R leader's dive, launch from 2.4 km and one-missile kill about 30 s after the
    second landing agree. Fixed: the autopilot leaves the scene behind. When the nav point's scene is not the current
    one, GOG's autopilot (overlay 6 +025C, listing sub_7A054) deactivates every part with an object and a home area
    that is not in the autopilot flight (overlay 116 +0000); seen live, the first scene's F-16A and F-16 go at the
    second press, which the remake kept chasing from 56 km. A scene that becomes current again spawns its cast
    members that have no object, on every activation (sub_530FF), not only the first.

34. **A part out of its scene (2026-12-15, `MISN-8A.md`)** `done` (no change). GOG's per-part update (sub_52AC6, 5c6a:21ac) runs
    a part's fourth program (+4Eh, the remake's `on_missions_init`) every update while its scene is not current
    (+39h bit 08h, set on leaving by sub_5317A only for parts that have that program), and deactivates the part
    once it is farther from the player than the haze table's far distance (DS:51F0 = D_HZ row 0's last entry of the
    world's fade file: 3959 in PALFADE.IFF, 5818 in CANYNFAD.IFF). The remake runs the fourth program only for the
    player, at the start. **Closed 2026-12-15, no change: the rule never acts.** All 46 mission files (extracted
    with `campaign_check --extract`) give a fourth program to one part only, the player's (F-16DES / F-22), and
    the player is in no scene's cast but the global one (area -1). The current-scene lookup sub_53236 (exact in
    GOG) skips a scene without an area handle (+04h), so the global scene is never current, never left, and
    sub_5317A never marks the player's part.

35. **MISN-8B compared in both games (2026-12-15, `MISN-8B.md`)** `done` (no change). The fourth jump lands within
    750 m; the F-18 pair's head-on pass, the switch to Billy at the pass, the slow turn back (wingmen 53-56 m/s in
    both) and the re-closing from behind at about 75 m/s agree, and the two SA-2 sites fire their pairs every 10 s
    in both (7-8 seen) with two F-18 Sidewinders in the same window. The remake's leader turns back faster (123 m/s
    against 77), so the pair opens to 7.3 km (original 10.6). The original varies run to run: one run from the
    start killed the player with two hits, three runs from a state after the fourth jump did not touch it.

36. **MISN-8C compared in both games (2026-12-15, `MISN-8C.md`)** `done` (no change, hands-off only). The first
    press jumps onto the nav point (54000, 1500, -37000) in both (within 400 m); the later presses do nothing; the
    hands-off player climbs west and flies into the canyon wall about 10 km on in both (original at x ~44000,
    remake 1.5 km further, its climb ~10 m higher at the 1825 m step). The F-18 and A-10 pairs were not met in
    either game.

37. **MISN-7D compared in both games (2026-12-15, `MISN-7D.md`)** `done` (no change). Never compared before. Both
    jumps land within 1.1 km; the Goons' scene, the near Goon's pass and tail pursuit, the far Goon's head-on attack
    and its turn on Billy agree; the Goons' tail Sidewinders mostly miss in both (original 141 / 47 m from a state,
    remake 42-103 m). The original's near Goon zoom-climbed after the pass and fell 7.3 km behind (remake: pursuit
    at once, 4.5 km): the zoom's +2 under 1000 m above the ground decides it, and both passed at 1000-1230 m.

38. **MISN-9A compared in both games (2026-12-15, `MISN-9A.md`)** `done` (no change). Same jumps; the Nav 2 scene
    places the Tornado pair at the same points; one launches an AIM-9M about 25 s after the jump and, from a state,
    the first missile kills the hands-off player in both (FUSELAGE, then the blast on the COCKPIT); the other
    Tornado then kills Billy. In one run from the start the original's player lived through two hits.

39. **MISN-9B compared in both games (2026-12-15, `MISN-9B.md`)** `done` (difference found -> item 40). The jump,
    the Tornado pair's placement and their long left turn back (15-16 deg/s in both) agree. The original's leader
    ends the turn at 2643 m inside GOG's 2800 m attack limit for a level 2 pilot and launches at once (three runs);
    the remake's ends it 0.3 km wider and outside the limit, falls behind the faster player and launches about 60 s
    later.

40. **The Tornado keeps too much speed in a hard turn (2026-12-15, `MISN-9B.md`)** `done` (no change: the flight
    model agrees; the difference is frame-level controller timing). The "115-184 m/s" in item 39 was misread: logged
    per tick (`SC_FORCELOG=BRIT#9`) the remake's leader bleeds 265 -> 145-150 m/s, the original's (`force_all.py`,
    `ctl_state.py` from `misn9b_jump1`; flight block 8FE8 = TORNCF22) 267 -> 122. At equal q both fly the same alpha
    (11 / 16 / 22 deg at q 20000 / 15700 / 10400) with the same drag (Cd 90 at 24.6 deg = 0.149 a^2 + 1.933), lose q
    at the same rate under full pull (about 5000 Pa/s), and roll at the same limits (250 deg/s, 460 deg/s^2; GOG's
    control speed +5Eh is 65 m/s, never reached). Both controllers fly the same phases (`ctl_log.py` from the start
    against `SC_CTLLOG=BRIT`): a full roll-in that overshoots past 90 deg, so "bank past 90 with the nose high" sends
    it round inverted (bank target 140); full pull at bank 70 until the pitch error passes -30; an inverted roll to
    bring the nose down; full pull at 70 again. Their lengths differ by about a second (first swing 3.8 s in the
    original against 2.5 s, first pull 5.0 s against 3.9 s) because the band and hysteresis decisions fall a frame
    apart (the original runs 23-25 variable-length frames a second, the remake a fixed 25.6 Hz tick), so the
    remake's leader passes the player at 1257 m against 984 m and ends its turn 27 deg off at 2593 m where GOG's gate
    is 25 deg inside 2800 m. Not ported further: matching it would need the original's frame timing.

41. **MISN-12A compared in both games (2026-12-15, `MISN-12A.md`)** `done` (sweep 195). The jumps, the near Goon's
    approach and the six mark (GOG's pursuit tick marks at 1392 m, the remake under 1400; Billy engages in the same
    frame) agree. Fixed: the wingman's 4 s break (1911:0a88) turns the leader's heading 90 deg and flips it to this
    plane's side of the leader (outward); the remake turned leader -> me and flipped it toward the target, so
    MISN-12A's Billy cut across the Goon's tail, came back inside its 140 deg view, and the Goon left the player for
    Billy (split-S) after two bursts. Now, as in the original, the Goon stays on the player and guns it from 500-680
    m, and the hands-off player ends in the ground. GOG_AI_BEHAVIOURS.md corrected. New tool: `pursuit_geo.py`.

42. **MISN-12B: Billy engages about 150 s late (2026-12-15, `MISN-12B.md`)** `done` (no change). Both games start
    with the Goon pair over the base (no jump) and a climbing hands-off player. The original's Billy breaks at about
    98 s on SU 90C6, which pursues him, by the engage reaction (1911:090e), and stays at 7-8 km fighting; the remake's
    Billy follows the player to 13.7 km and engages at about 253 s. State `misn12b_80`.
    **Cause: the test, not the AI.** The original's scripts sleep 55 s while the game loads and the mission runs
    meanwhile (frame 530 at the first sample of an idle start): the original's player takes off about 40-45 s late,
    with Billy already up circling at 2850 m and the SUs passing over the base at take-off, so they end up behind
    Billy and the player in the climb. The remake's autotest starts its keys at frame 0 and meets the Goons head-on at
    4.7 km. With the keys 43 s late (`m12b_late.txt`) the remake's Billy also circles at 2850 m alone, the Goons
    arrive at take-off and the fight starts at once (TWPGOONR attacks Billy from behind with missiles; a SWINDERM
    hits the player at 75 s). In the first run the engage reaction fires on TWPGOONA closing behind Billy inside
    1400-1500 m (bearing 0, heading difference 0), by the same rule as the original's.
43. **MISN-13A: the MiG-29 pair closes up after the jump and collides (2026-12-15, `MISN-13A.md`)** `done`
    (fixed). **Fix:** `placeRelativeToPlayer` sets the pilot's hold targets to the placed state (`target_azimut` =
    3600 - yaw, the heading in tenths its fallback steering reads; `target_climb` = the placed altitude). That
    fallback runs once before the brain's first think; with yaw / 10 and the load-time altitude it aimed 59 deg down
    and 76 deg left (the stray first tick below), so the MiGs rolled left into a dive. Now the first tick is the
    pursuit's (pitch target -18, rolling right, bank 0, 1, 3, 6, 10, 14 ... per tick as GOG's 0, 2, 4, 7, 11, 16 ...,
    overshoot to -139 as GOG's -123), the pair opens to 340 m in the dive and stays 70-100 m apart through the attacks
    (original 60-110 m), no collision; Billy kills AMMIG29 later (`m13a_b.out`). Sweep 196. Both
    games jump at the first autopilot press and place the pair 3 km behind and 1 km above the player (offsets 0 / 50 m
    across, 3000 / 3100 m back); both close to about 1 km and attack from 1.2-1.4 km. Pilot levels agree (MIG28EEE =
    AMMIG29A#6 level 2, roll stick 16; MIG2CF78 = AMMIG29#5 level 1). The original's pair keeps 78 m along-track at
    equal speeds for 20 s and never touches (`orig1.txt`); the remake's level-2 wingman ends lower and 3-6 m/s faster,
    closes to 10-20 m within 15 s and the pair collides at 95 s (both go down). Cause found so far: after the jump the
    original's MiGs (pitch target -19) roll inverted slowly (bank +2, +4, +7 ... per tick) and keep pitch at 0 to -3
    until inverted; the level-2 one wobbles around 180 for about 2 s first, so it noses down last and stays 20-35 m
    higher (`ctl0.txt`, state `misn13a_jump0`). The remake's first tick has pitch target -59 / bank target -140 (turn
    -76), and AMMIG29A noses down to -16 within 1 s while still 36-60 deg short of inverted (pitch stick 0), then hunts
    around wings level for 4 s. Checked (`SC_FORCELOG=AMMIG29A`, `m13a_force.out`, against `ctl0.txt`'s rates
    lines): the pull is a 2-3 step pulse of alpha command 30 per think in both games, and at zero stick the alpha
    command depends on the bank in both (original -1.0 at bank 169, -2.5 at 180, -0.4 at 123, -3.3 to -4.6 later at
    150-166; remake -1.9 at -160, -1.0 at 138, -0.5 at 118), so no gross control difference: the remake keeps 30-70
    kN of lift (0.3-0.65 g, alpha -1 to -2 with incidence 3) and its pitch falls about 6 deg/s banked 110-150; the
    original's holds -1 to -3 for about 3 s at banks 123-180. Next: the original's lift at zero stick when banked
    (force sum 5401:0712 lift, not logged yet), the MiG-29's incidence / lift slope against GOG's, and the -59 / -76
    first-tick targets (the remake rolls left, GOG right).
44. **MISN-14A compared in both games (2026-12-15, `MISN-14A.md`)** `done` (no change). The jump brings the F-15
    pair behind the player and its friendly MiG-29 wingman; in both games the F-15s fire Sidewinders from behind and
    one hit can kill the player (original: an instant cockpit kill 33 s after state `misn14a_60`, or a survived first
    hit and a kill by the second launch; remake: fuselage + blast on the cockpit at 104 s, 159 s with the keys 43 s
    late); the wingman engages them by the engage reaction in both.
45. **MISN-15A: the trailing SU-27 settles 1.6 km behind and launches every 30 s (2026-12-15, `MISN-15A.md`)**
    `done` (loadout ported; the attack itself moves to item 46). The original's second "try" in `fight1.txt` was a
    launch (AX = the target; the launch breakpoint at 167c:0c0d only catches jumps, as in MISN-6A), so it fired two.
    Read live (`stores_dump.py`, state `misn15a_pre`): each SU-27 has five stores, 30MM 900 and one SWINDERM,
    SWINDERJ, SWINDERJ, SWINDERM (one each); the remake gave it two 9Js on each middle hardpoint (six Sidewinders, so
    five launches fit). GOG's loader 4be1:0f93 -> 1445 spreads each WEAP entry over the stores from both ends in pairs
    (an odd count loses one) and 4be1:0bed caps a store by its hardpoint type: one AIM-9 on types 1, 2 and 4. Ported
    as `SCPlane::InitLoadout`; F-16, F-15, Mirage, A-10 loads unchanged. The lead (GOG stuck on the emptied station)
    is wrong: 4922:28c4 prefers a loaded 9M (type bit 1) and falls back to the 9J (bit 2). Sweep 197 = 196. The
    lighter SU-27 (store weight is in the mass in both) no longer turns back after the head-on pass in the remake's
    MISN-15A runs: item 46. Original's description kept below. Both games bring the SU-27 pair close after the jumps; one opens to 18-19 km and comes back, the other
    attacks the climbing player from behind and holds its speed; the first Sidewinder comes at the same moment (+223
    / +227 s). The original's attacker closes about 30 m/s faster and settles at 1.04-1.12 km, tries once more 28 s
    later without launching and fires no more (no hit); the remake's closes about 17 m/s faster, settles at 1.63 km
    and fires a Sidewinder every 30 s (five, one hit, player survives). Next: why the original's second try does not
    launch at 1 km (seeker choice / quality 0cf6 / lock), and the closing rate at 15 km. Lead: the remake's first
    launch is a SWINDERM and the next four SWINDERJ (mask 0x3 takes whichever type is loaded); if GOG's AI keeps its
    station on the emptied weapon (station +06, selection 4922:231f only on controls +1D), its second try would find
    nothing to launch, as seen. Check in a state after the first launch: the SU-27's station slots (+14, 12h each)
    and current index (+06).
46. **MISN-15A: with GOG's loadout the SU-27 attacker never turns back after the head-on pass (2026-12-15,
    `MISN-15A.md`)** `done` (no change: a chaotic fork, not a model difference). From a state 7 s after the last jump
    (`misn15a_jump`; `ctl_state.py`, `pursuit_geo.py`, `force_all.py`, new `lift_terms.py`) against the remake's
    `SC_CTLLOG=JACKALA#4` / `SC_FORCELOG=JACKALA#4` (both now take NAME#ID; the force log adds sideslip, side force,
    rudder, yaw and pitch rates): the geometry agrees (original d 3708 m, bearing 14, heading difference -76; remake
    3467 / 14 / -73), and so do the controller (same states and targets), the roll steps (7.8 deg/s a step, 235
    deg/s), the side force under full rudder (-238 / -241 kN, beta 9.5), the lift gain (+66h 7.0 = the remake's), the
    mass (24 902 / 24 933 kg) and the pitch rate (18-20). Both roll in toward bank 180 when the pitch error reaches
    -16 while the turn angle is under 31. The original's turn angle passed 31 two seconds into that roll (bank -30),
    so it held -70 / -140 and came round; the remake's nose rose faster (1.3 against 0.8 deg/s: alpha 4.77 against
    4.20 at command 4.6 / 4.4, so lift 490 against 428 kN), the roll-in came at turn -17, the jet reached 226 deg/s
    before the target flipped to -140 and overshot into a 20 s roll limit cycle (target -70 / -140 across 180), then
    sat 13-20 km behind. The alpha bias is GOG's integer attitude rotation (`gogRotate`) at the frame length: the
    original under the DOSBox-X debugger runs 30 frames a second at 10/256 s a step (`fps_log.py`), and the remake
    with `SC_GOG_FRAME=0.0391` holds alpha 4.34 at command 4.42 (original 4.26 / 4.41), with the default 0.0444 4.85 /
    4.58. The outcome flips on tiny changes: the attacker turns back and fires in 4 of 8 frame lengths (0.0366,
    0.0391, 0.0440, 0.0444 attack; 0.04436 = default, 0.0442, 0.0446, 0.0448 do not); item 45's five autotest
    variants were one sample (their first 20 s after the jump agree to 1-2 m). The original attacked in all three
    runs, all under DOSBox-X at 30 frames a second, where the remake attacks too; no original run at GOG DOSBox's
    22.85 frames a second exists. Both games agree one SU-27 attacks the climbing player from behind (the original fires
    two Sidewinders 28 s apart). With item 45's loadout (two Sidewinders fewer, so lighter) the remake's JACKALA#4
    flies on past 90 deg bearing after the pass (zoom-climb candidates 4:x, weapon 0) and settles 11-20 km back: no
    attack in 5 of 5 autotests (`m15a.txt` and key-timing variants: last autopilot 4170 / 4260, second 3330, pull
    140); the old loadout attacked in 3 of 5. The first 20 s after the jump agree to 1-2 m, so the turn-back after
    the pass is mass-sensitive in the remake. Next: the original's attacker right after the pass (bearing, pitch,
    the maneuver chosen: maneuver_watch.py from state `misn15a_pre` is too late, save one at the jump), against the
    remake's candidate scores at bearing 74-96.
47. **MISN-1B compared in both games (2026-12-15, `MISN-1B.md`): Stern froze and flew into the ground after his
    bombs** `done` (fixed, sweep 200). The flight, the autopilot landings, Stern's bomb passes (flag 2 = 2 in the
    original) and, with the player held at nav 2, the Mirage pair's spawn and approach (pass at game 73 s against
    75-79 s) agree. After his last bomb the remake's Stern (order done, goals 5 2 4 3) held heading 94.9 at throttle
    30 and descended through the ground to -12 km: `gogCombat` cancelled every behaviour and the autopilot on each
    call before finding no air target, then the wander restarted its segment, so nothing steered. GOG's 1521:0d92
    ticks a running maneuver (pilot+0D, the navigate 15h included) and returns 1; only the engage reaction
    (1b55:0341) cancels a nav maneuver first. The original's Stern flies `15h navigate` level at 5675 m. Now the
    selector ticks a running behaviour; Stern flies level wander legs at 4.9-5.8 km.
48. **MISN-1C's MiG fight compared in both games (2026-12-15, `MISN-1C.md`): Stern flew a stale wander segment away
    from the fight** `done` (fixed, sweep 200). Both MiGs pursue the player, one sits on its tail from game 210-230 s
    without killing it, Stern pursues a MiG throughout; the player's track agrees to 0.5 km. With item 47 the remake's
    Stern flew the 30 s wander segment he started after take-off once his order changed FOLLOW -> DEFEND (the
    formation never cleared it), south away from the MiGs, then could not catch the faster player. The original's
    Stern shows maneuver "none" (pilot+0D = 0) in formation; `followAllyExec` now drops a running behaviour when it
    flies the formation.
49. **MISN-6X / MISN-8X reachable; a spawned part never comes back (2026-12-15)** `done` (fixed, sweep 201 = 200).
    Node 18 flies 6B when 6A's STAT[2] is set and 6X otherwise; node 26 does the same for 8B / 8X after 8A. STAT[2] is
    the Sentry's death (6A: SENTRYEA's destroy program sets flag 9; 8A: SENTRYEC's adds 1 to flag 2). campaign_check
    reaches the victory through 6X / 8X by default and through 6B / 8B with `--pay` lines giving 6A / 8A `stat2=1`. The
    remake's 6A and 8A flights set STAT[2] = 1 when the Sentry dies. Neither X mission is in the sweep lists; both win
    as strike runs. Their logs showed kills above the totals (8X air 18/9, 6X ground 35/23): since item 33 every scene
    activation re-created destroyed and deactivated members. In GOG, sub_530FF spawns a member only when its part has
    no object (+52h = 0). sub_51EDC, also ACTIVATE_OBJ (case 0x90 of sub_51106), does nothing for an active part or one
    with +52h. Only the part loader sub_A9DFD zeroes +52h, so deactivation (sub_5242A) and death both keep it. The
    remake's `SCMissionActors::spawned` now stands for +52h: set at the first spawn (scene or ACTIVATE_OBJ) and never
    cleared, so neither path brings a part back. 8X now 9/9 air (pay 25300k -> 9200k), 6X 19/23 ground (9600k -> 5000k).
50. **MISN-6X compared in both games (2026-12-15, `MISN-6X.md`)** `done` (no change). The first press stops in the
    Sentry scene 40 km short of Tank One in both (within 2 km), the F-15 pair dives in pursuit and closes to 2 km
    about 26 s after the landing, Billy breaks on them. Sidewinders from behind miss in both (the first passes ~700 m
    off in both); the original's second hits and the next kills the player, the remake's three miss (692, 136, 34 m)
    and the hands-off player lives. One run each: not chased. Open question kept in the doc: the remake's AI rounds
    pass 1-6 m right (aim from the centre, round from the gun's HPTS). Closed the same day: GOG's predictor
    (loc_4D770) and its AI caller (sub_6469) also aim from the two objects' centres with no station offset, so the
    offset is the original's.
51. **MISN-8X compared in both games (2026-12-15, `MISN-8X.md`)** `done` (no change). The first press stops at the
    nav point's scene within 140 m in both, the F-16R pair appears 7.8 km away and closes at the same rate, the
    leader attacks from 1-2 km, and the SA-2 site at (-64400, 56100) kills the hands-off player with one missile
    (original run 1; run 2 survived past that point, SA-2 hits vary). 6X and 8X are now both compared. (The claim
    made here that every reachable campaign mission had then been compared was wrong: see item 52.)
52. **MISN-10A to 11X were never compared (2026-12-16)** `done` (items 53-61, no code change; all nine added to
    `run_missions.ps1 -Full`, now 36 missions; sweep `mission_logs202_10xa/b`, `out/sweeps/r202_10x.txt`: all nine
    WON, pay as sweep 142 but MISN-11C 3000k against 3200-3300k). GAMEFLOW.IFF does fly them: nodes 32-38
    run MLST 28-34 (MISN-10A, 10B, 10C, 10D, 11A, 11B, 11C; opcode 12 in `campaign_check --dump-node N`), with
    MISN-10X and 11X as the alternates at nodes 33 and 37 (MLST 45 / 46). They were dropped from the sweep's list
    and from the mission-by-mission comparison on the wrong belief that the campaign skipped them. Sweep 142 still
    ran them (all WON in strike mode). MLST 42 names a MISN-3X that has no file on the disc and no node flies it.
    Each mission gets its own item below, in campaign order.
53. **MISN-10A compared in both games (2026-12-16, `MISN-10A.md`)** `done` (no change). The first press stops in
    the Nav 1 scene within 1.7 km in both, the F-18 pair is placed at 6.3 / 3.8 km, pursues and attacks from 400-900 m
    behind, Billy engages, and in both the two F-18s collide with each other while one evades Billy (original run 1
    game 163 s, remake 169 s). Original run 2 went another way (Billy guns one F-18, the player dies): varies.
54. **MISN-10B compared in both games (2026-12-16, `MISN-10B.md`)** `done` (no change). Both presses land within 2 km
    in both, the F-18 pair is placed 2.2-2.9 km away and slow, and one F-18 settles 300-500 m behind the player while
    the other trails. Which one closes differs (original the leader, remake the wingman); with it the remake's Billy
    falls into a chain of GOG zoom climbs (1797:020e scores as ported) away from his target and ends 28 km out.
55. **MISN-10X compared in both games (2026-12-16, `MISN-10X.md`)** `done` (no change). 10B's map with two more
    pairs; the two presses land as in 10B and only the first F-18 pair is met in both. The remake's player died to a
    Sidewinder at 90 s, the original's lived past game 234 s: one run each, not chased.
56. **MISN-10C compared in both games (2026-12-16, `MISN-10C.md`)** `done` (no change). The first press stops in
    the F-15 pair's scene within 2.1 km in both, the pair is placed 3-4 km away and attacks at once, Billy engages, and
    the hands-off player dies about the same time in both (original game 101 s, remake 116 s, an F-15 Sidewinder).
57. **MISN-10D compared in both games (2026-12-16, `MISN-10D.md`)** `done` (no change). The first press stops in the
    intercept scene within 2.6 km in both; only the first escort F-15 pair is placed (~7 km, slow at first) and the
    747 is never met; both pairs close in a long tail chase. The remake's player died to a Sidewinder at 363 s, the
    original's flew on to game 285 s with the pair 300 m behind: one run each.
58. **MISN-11A compared in both games (2026-12-16, `MISN-11A.md`)** `done` (no change). The first press stops in the
    Sentry's scene within 300 m in both, the first F-18 pair is placed and attacks, SURFDUDE engages it; the
    hands-off player dies in both (original about game 88 s, remake 205 s to PUNKA's gun): one run each.
59. **MISN-11B compared in both games (2026-12-16, `MISN-11B.md`)** `done` (no change). Both presses land within
    700 m in both, SURFDUDE joins at the Muster and holds 1.04 km behind the player, and the area-5 F-18 pair passes
    and flies off straight at height 2645 and about 95-100 m/s in both without engaging.
60. **MISN-11X compared in both games (2026-12-16, `MISN-11X.md`)** `done` (no change). As 11B: both presses land
    within 4 km, SURFDUDE joins and holds 1.1-1.6 km behind, and the F-18 pair met at 13-14 km flies straight at
    height 2645 and 95 m/s without engaging.
61. **MISN-11C compared in both games (2026-12-16, `MISN-11C.md`)** `done` (no change). The first press stops in the
    carrier's scene within 260 m in both; the deck F-18 pair climbs out 23-26 km away, closes to 3.8-4.0 km at
    91-105 s and falls back to 15-17 km in both.
62. **Tactical Operations MISN-A1 compared in both games (2026-12-16, `MISN-A1.md`)** `done` (no change). The original
    runs TO missions through STRIKE.EXE once the game copy's SC.CFG holds SCTO1.CFG (STRIKE.EXE always opens sc.cfg;
    `start.py` does it). Both presses land within 2 km, the NAV 2 Mirage pair closes to 1.1 km and falls back to
    12-17 km in both, and the hands-off F-22B reaches the same 478-482 m/s at 10 km by 245 s.
63. **The other 29 Tactical Operations missions compared (2026-12-16, `MISN-TO.md`)** `done`. A2 to H1 (A2, B1-B4,
    BW, C1-C4, CW, CY, CZ, D1, D2, DW, E1-E4, F1-F4, FX, G1-G3, H1) flown once each in both games with the standard
    keys. They agree (jump points, which enemies are met, their distances and speeds) once items 64-68 were fixed. The hands-off original often dies early (C2-C4, D2, E1, E3, F1, G1, H1), so those runs are short.
64. **The autopilot arrival heading was turned around for 0 and 180 (2026-12-16)** `done`. A scene's arrival heading
    turns the north vector by -heading (sub_556D4: x' = x cos + y sin, y' = y cos - x sin): 0 north, 90 west, 180
    south. The remake took azimuth = 180 - heading, right for 90 / 270 (base MISN-8C agreed) and backwards for 0 /
    180; TO MISN-A2 (180) flew north instead of south, E1-E4 likewise. Now azimuth = heading. Sweep 203: the
    15-mission sample unchanged.
65. **The remake crashed at random loading the F-22 cockpit (2026-12-16)** `done`. RLEShape::init read an LZ shape
    from 2 bytes in instead of 6 (every other LZ reader skips "LZ" and the uint32 size): a 5078-byte shape began with
    code 470, read past the 258-entry dictionary and threw length_error (exit C0000409) whenever the heap garbage
    there made a huge vector; F2 crashed 5 times in 7, A1 and B1 once. The shape now decodes to its stored size.
    LZBuffer refuses a first code past the dictionary, and the headless debugger prints the stack on abort().
66. **Scene opcodes 0x80 / 0x81 / 0x82 name an area, not a scene (2026-12-16)** `done`. sub_51106 takes entry n of
    the area list (sub_53034, +1Ah) and the first scene whose area is that one (sub_532AD; scene +4 is the area, the
    object sub_53236 asks "contains"). They differ wherever a scene has no area: TO MISN-B2's ENABLE 2 opens Jackal
    Base (scene 3), and the remake, which opened scene 2 (already on), never jumped there after the rendezvous; the
    original does. Also changes base 1C, 2A, 4B, 4C, 6B, 6D, 6X, 7C, 7D, 12A, 13B. Sweep 205 (with item 67): same as
    203 but MISN-1C, whose return-leg Mirage pair (area 3) now spawns and is shot down (air_kills 4/4, was 2/4).
    4B, 4C, 6B, 6D, 6X, 7D, 12A, 13B (`mission_logs205x`): every outcome as in runs 143 / 149 / mlog_6x2; 12A
    ends with 0 aircraft left (was 3), 7D strike with 4 (was 6).
67. **GOG's ground attack had no speed brake in the remake (2026-12-16)** `done`. States 0/1 (85A9:0343) and 4
    (85A9:00B9, cruise speed +A5h) write the wanted speed 4E85, which the speed hold 13fc:0740 flies with its brake;
    the remake used the listing's notch, which has none. TO MISN-B1's A-10s fire a Maverick at once and slowed from
    244 m/s to 140 in 40 s; now to 118 in 14 s and hold 109-118 (original: 114 in 8 s, then 100-120).
68. **TO MISN-F2: the fourth press jumps on in the original, ENEMIES NEAR in the remake (2026-12-16)** `done`.
    The first reading (no CAP F-18s in the original) was wrong: the scans ran just before the arrival and just after
    the fourth press, but Billy's air target was the F-18 8A5E. Read live (out/to/F2/parts*.txt): parts 22 / 23 are
    active, side FF, flags 01, 18.8-19.4 km off 1 s after the arrival, loitering and turning back to the player
    2-4 s later than the remake's F-18#23. The autopilot's enemy count (5c6a:382f) measures with the approximate
    length (6415:027a = sub_5828E, up to 5% long); the remake used the exact one, which made the press refuse
    earlier. Now the approximate length for ENEMIES NEAR (18520) and ALREADY NEAR (500, 5c6a:3e7c). F2 stays on the
    edge: at frame 5100 the CAP is 18402 by GOG's measure (refused), at 5040 the press is taken and jumps to Patrol
    3 at (60000, -50000), the original's (60739, -50025). Sweep 206 = 205.
69. **MISN-1A: an AI flies into the ground while turning back after a target (2026-12-17)** `done`.
    The user saw a MiG fly itself into the ground while they fought it in the remake. Reproduced with the debugger
    handing the player to the AI (`ai` at frame 4300 after the second autopilot, out/vid1a/aifight_4300*.log): STERN
    chases a MiG above and behind him (elevation +25..+45, turn 150-170) and dives at pitch -37, vy -155 m/s from
    h 2000 into the ground. GOG's steering asks bank 50 (pitch error > 30) and pulls only within 15 deg of it; the
    remake's bank swung -10 <-> 126 deg with full roll stick for seconds and hardly pulled, and the climb-out (14),
    weighed only at a new choice and under the ace floor (400), came at h 124. Logged in the original
    (ctl_log.py, now also at the steering's returns 13fc:0333 / 0347 / 035b for the bank target it worked out; this
    DOSBox-X core stops only at block starts, so 0371 never fired): its F-16 rolls 0 -> 113 past a target of 70,
    back to 51, then creeps to 70 and holds; the stick comes off at 63 (band 6). The remake read the bank 22, 30, 38,
    38, 58: its controller runs every 10/256 s tick but the attitude turns once an original frame (22.5 a second,
    gogRotate, the ticks' roll summed), so one tick in eight it read the bank a tick old, missed 48 and took the stick
    off at 58 at the 270 deg/s cap; each swing then overshot as far as the last. `SCPilot::gogBank` now reads the
    bank with the roll already flown this frame (`SCJetpPlane::pendingGogRoll`): the same fight reads 52, 62 and the
    stick comes off at 62. Roll physics checked equal (JDYN +47h: 540 F-16, 460 MiG-21 deg/s per s in both). The
    `ai` runs at 4000 / 4300 / 4600 lose nobody to the ground (4600: STERN shot, ejects). What remains is GOG's own
    logic: level with the target and banked past 90 the target flips 70 <-> 140 and the hold swings with it. The
    "gog maneuver" log prints pitch, floor and vy; SC_CTLLOG names one AI. Sweep 207 = 206 but MISN-8A / 8B / 12B
    "ended by mission script" for "landed": commit 867b875 (the decided mission ends once stopped on the ground),
    the same with this change switched off.
70. **MISN-1A: a MiG runs into the C-130 (2026-12-17)** `done` (no change). Seen in 2 of 4 remake runs with the AI
    flying the player (`ai` 4300, seeds 1-4); none in 4 passive remake runs or 3 passive original runs (no MiG there
    ever took the C-130 as its air target, `c130_watch.py`, m3c_watch.py on MISN-1A). The remake's MIG-21R#5 makes
    a head-on pass with the player; behind it (|bearing| > 140, level 0, so not seen) the player drops out of
    1632:011e and the C-130 scores 2 + 2 + 15 (current) + 25 (pilot +124h, its DESTROY_TARGET order), above the
    player's 29 when seen again; it closes at 160-199 m/s on the C-130's 150 (pursuit = target + 100) and rams it.
    The original gives one MiG the same order: read live, MIG28CBA order A7, +124h = the C-130 (+161h = 0 on the
    level-0 MiGs, so the 140 deg rule holds). With the player held 500 m behind it (`c130_pass.py`, the remake's
    `behind MIG PLAYER 500`) it took the C-130 as its target for the whole minute and was closing at ~85 m/s
    (5.2 km at the end); the nearest, unassigned MiG took it 10 s and closed 1550 -> 360 m before turning to STERN.
    Same rules and the same chase, so the ram is what GOG's code does; no ram seen live (the runs ended or the MiG
    turned on STERN). Tools: `behind` / `dist` debugger commands, SC_PICKLOG=NAME#ID (the target choice's scores).
71. **MISN-1A: a MiG-21 dives into the ground after a split-S (2026-12-17)** `done` (no change). With the AI flying
    the player (`out/aifull/ai.txt`, seed 4) MIG-21R#7 starts a split-S (6) at h 2111 (GOG allows it from
    2 x floor = 2000), pitch -10, d 1148; after the 8 s it is still at pitch -78, h 1500; zoom (4), pursuit and the
    climb-out (14, at h 713) come too late. Compared with the original: GOG's split-S 167c:10c2 (disassembled: state
    0 speed 300 bank 180; 1 bank target 180, speed 150, pitch stick 4E55 written into the controls until pitch < -35;
    2 the same stick until pitch > -35; 3 speed 300, pitch 0) is the remake's, and the bank hold 13fc:0674 writes
    only the roll stick (+34h). Pitch response, MiGs at pitch <= -40 pulling: body pitch rate 19 deg/s mean at half
    stick in the remake (149 m/s), 15 in the original (`orig_ctl1a*.txt`, force-sum rates); nose turned per asked
    angle, bank within 20 of 0 / 180, pitch -70..-20: original 0.70 (sum of whole-degree changes over sum of rate x
    frame, frame 0.047 s from the MiG's roll-rate step / JDYN 460), remake 0.74 over 931 ticks of four fights. The
    crash run's 0.48 is GOG's fixed-point turn (gogRotate, GOG_BUILD.md: 51% average in MISN-5B), whose floors lose
    more at some attitudes; a half-stick half loop of ~1500 m from 2111 then does not fit in the split-S's 8 s. So
    the remake follows GOG's code. SC_PILOTLOG now prints NAME#ID and the pitch rate.
    **Tested live (2026-12-18).** `scripts/dosbox_x/splits_force.py` starts a MiG-21R's split-S in the original as
    167c:1086 does (the type-6 entry of the pilot's list +1B8, 5-byte entries, becomes pilot +0Dh; state +11h 0,
    timer +12h 8.0) at x -12000, y -60000, z 5600 (about 2130 above the ground), 100 m/s, wings about level, on four
    headings; the remake's `SC_SPLITS_TEST=MIG-21R#7:CALL:-12000:60000:5600:HEADING:100` does the same (logs
    out/splits/f3, f5, fy140/230/320.txt; rh0/90/180/270.log). Both: inverted in about 1.5 s (roll 115 deg/s), the
    nose down at 12-16 deg/s, 530-620 m lost in the 8 s. On two headings in each game the split-S ends before the
    nose passes the vertical (original yaw 230 / 320: pitch -85 / -83 still inverted; remake heading 180: -87);
    the zoom climb that follows (4, scored 9 after a split-S) then rolls at the vertical with the pitch stick at 0
    before it pulls, and the climb-out comes late: the original's MiGs bottomed out at z 2726 and 3402, under the
    terrain there (3435-3500, the remake's ground at the same points), the remake's heading-180 MiG hit the ground.
    The other headings recover in both (original lowest z 4518 and 4613, remake 600-1085 above the ground). The
    original's MiGs did not crash only because the test sent the player 30 km away: outside the terrain patch
    around the view an aircraft with its crew aboard never touches the ground (`SCJetpPlane::terrainContact`);
    one started at z 2200 flew on too. So GOG's MiG flies into the ground from this start as well. Left open: the
    AI's height above ground 4E91 (13fc:01b0..020a, z less the terrain test 422c:038d, whose code the listing does
    not hold) read 3920 as the ground under every aircraft sampled near the fight (`ground_samples.py`, one 4375),
    where the remake's terrain is 3350-3460 and its AI measures from it (`gogHeight`); with GOG's figure the
    seed-4 MiG (absolute 5627) would have been 1707 up and not allowed the split-S. Resolved in 72.
72. **The combat AI measures its height from the block's AVG height, not the terrain (2026-12-18)** `done`. GOG's
    4E91 (13fc:018e..020a, read by the manoeuvre scores 1797, the ticks 167c:01b4 / 098d and the missile evasion's
    "low" 1521:0bdd) is z less 422c:038d. That routine takes the height of 3d32:02df, one word per 20 km block from
    the table at world +8Ah (no interpolation), and looks for a surface among the block's objects only when the
    point is below it (or flag set): while the aircraft flies above the block's highest ground, that height is the
    ground. The table is the terrain's AVG table (PAK entry 6, `RSArea::elevation`): MISN-1A's MiG fight block
    (row 12, column 8) holds 3920, the figure `ground_samples.py` read for every aircraft there (the one 4375 is a
    neighbouring block's). The remake already had this rule as `SCMission::aiGroundHeight` (navigation floors), but
    `gogHeight()` and the missile "low" test used `plane->groundlevel`, the mesh (3350-3460 there), so its MiGs
    thought themselves 450-550 m higher than GOG's do and could start a split-S (needs 2 x floor = 2000) where GOG's
    could not. Both now use `aiGroundHeight`. Seed-4 AI run (`out/aifull/ai.txt`): the fight goes another way, no
    MiG hits the ground, the two MiG split-S start at 2938 and 4443 above the AVG. Sweep 208 SAME as 207.
73. **MISN-3A: Mavericks miss their ground targets (2026-12-18)** `done` (no change). In the remake's bot runs all
    eight AGM-65Ds fired in MISN-3A missed: the angle between the missile's nose and its target grows from about 2 to
    26 deg and the seeker drops it. The MISS steering (`SCMissFixed::steer`, GOG sub_42738) does turn the nose in the
    first seconds, but at the Maverick's 9 deg/s and the frame step 11 the turn limit is 99 (0.39 deg), whose sine
    in the quarter-degree table is 1: the 8.8 matrix moves by floor(up / 256), 0 or -1 per component, and the
    renormalise eats it, so from about 5 s on the nose stays put (body-frame aim before and after the step equal)
    and the missile flies on parallel to the line, about 170 m off. **Tested live:** in the original (start.py
    MISN-3A, take-off and three autopilots, `states.py save mav3a_area2`), `mav_place.py 56500 1804 -47500 5000 450`
    puts the player 5 km short of area 2's ZSU-23 (DS:912C, found with `find_near.py`) on its course, nose lowered;
    `mav_fire.py 912C 20 fire` presses T (HUD "R 2.48") and Space and follows the missile (vtable 2842h). The
    Maverick, fired at 3.5 km, flew 3.6 deg off the target line at once and 44 deg off at 610 m; the ZSU lived
    (out/bot/fire2.txt; a launch at 5.8 km drifted from 0.2 to 5 deg in 5 s, fire1.txt). So GOG's Mavericks drift
    off the same way; the miss is the original's arithmetic. Only one difference seen: GOG's missile kept its target
    past 25 deg off the nose, where the remake's seeker drops it; neither turns toward it any more by then.
