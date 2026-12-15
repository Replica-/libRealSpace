# GOG's AI behaviours: what a plane does in an air fight (read 2026-12-10, code only)

Decoded from GOG's STRIKE.EXE with `dis_gog.py` and Ghidra's decompiler (`DecompileTree.java` over every function
Ghidra knows in 1521, 1632, 167c, 1797, 17cd, 1b55; Ghidra's output is wrong for the jump-table functions 167c:01e3,
02e4, 10c2, so those are read from the disassembly). Nothing here was checked in the running game. Read with
`GOG_BUILD.md` ("How GOG's AI steers", "The controller, ported", "The level tables"), which this continues.

Conventions. "pilot" is the AI object passed to 1499:0222 / 1521:0006 (far pointer; GOG_BUILD calls it the plane
object). DS offsets are in Ghidra's 7C4C data segment (Ghidra labels `DAT_812d_00xx` are DS:4E10+xx). Angles from
`1499:0019` are whole degrees (horizontal heading difference); 8.8 values are degrees x 256 (0x700 = 7.0 deg). Times
are 24.8 seconds (0x200 = 2.0 s). Distances are world units (|v| >> 8; metres per GOG_BUILD's units note).
"Guess" marks anything not proven by the code.

## 0. Data used by every behaviour

**Per-tick globals** (reset by `13fc:002b` at the start of each AI tick, then read/written by the behaviours):

| DS | what | set by |
|---|---|---|
| 4E6B/6F/73 | wanted direction (int32 x3) | behaviours; reset = current direction 4E77 (13fc:00b3) |
| 4E77/7B/7F | current direction (forward row) | 13fc:009f |
| 4E83 | current speed | 13fc:0112 |
| 4E85 | wanted speed (0 = no speed hold) | behaviours; reset = current speed (13fc:010f) |
| 4E87 / 4E89 | current pitch / pitch target | 13fc:0185 / 0182 (target reset = current) |
| 4E8B / 4E8D | current bank / bank target | 13fc:016c / 0169 |
| 4E8F | turn angle; non-zero = direct turn order to the controller | reset 0 (13fc:0188) |
| 4E91 | height above ground | 13fc:01b4 - terrain (13fc:020a) |
| 4E95/99/9D | own position | 13fc:019c.. |
| 4EA1 | "pull hard" flag (controller uses 4E55[level] pitch stick) | reset 0 (13fc:020f) |

The controller `13fc:031c` touches the stick only when 4E8F != 0, 4E89 != 4E87 or 4E8D != 4E8B (13fc:0323-0350),
and holds speed only when 4E85 != 0 (13fc:035e). So a behaviour that writes the pitch stick (+32h of the controls
block, pilot+07h) directly and leaves the targets alone keeps its stick (167c:0357, 1141).

**Target geometry `13fc:0803(pilot, target)`** (called before every maneuver choice and by the pursuit tick):

| DS | meaning |
|---|---|
| 4E1A | target object |
| 4E1C | target class (vtable +34h; 6 = aircraft, 8 = missile, 13h = ground site, 17h = none) |
| 4E1D/21/25 | target position - own position (int32 24.8) |
| 4E29 | target height above its ground |
| 4E2D | bearing: heading of the line of sight minus own heading (1499:0019(4E77, rel), signed deg) |
| 4E2F | heading difference own forward vs target forward (13fc:090b, signed deg) |
| 4E31 | \|angle between target's forward and target->me\| (13fc:09b4); 0 = target points at me |
| 4E33 | distance (13fc:0935) |
| 4E37 | target speed, word (13fc:0971) |

**Level tables** (GOG_BUILD): 4E55 pull 8/12/16, 4E58 roll 8/10/16, 4E5B bank 50/60/70, 4E5E floor 1000/660/400,
4E64 turn speed 150/175/250; ranges 4E39 gun 1400, 4E3D medium 4000, 4E41 far 45000, 4E45 close 1800, 4E49 long
17700, 4E4D ground 5000, 4E51 height limit 8333. Level = pilot+B0h (FL > 12 -> 2, > 6 -> 1, else 0).

**Pilot fields used** (GOG offsets): +07 controls block (far; +1C trigger, +21 lock request, +24 chaff, +25 flare,
+31 throttle notch, +32 pitch stick, +34 roll stick, +1A nav done), +0B flight block (near; +6D = FFh: flown by the
13fc controller, +96 flags), +0D current maneuver (far, 0 = none), +19 type of the last maneuver that ended,
+B0 level, +B1..B9 ATRB (+B1 FL, +B2 TH, +B7 AA, +B8 SM, +B9 AR), +BE/+C2/+C6/+CA/+CE the five built-in maneuver
objects (below), +D2 world object (near; +50 side: FFh enemy of the player, 1 player's side, 0 neutral), +D4 weapon
system, +DC..+E4 retarget windows (+E0 clock, +E4 mask = 7 if FL < 6 else 3, ovr000 a000:09ac), +10A order code,
+124 assigned target, +132 order target, +166 goal list, +1B6/+1B8 maneuver list, +1EA reaction state
(0 none, 1 engaged, 3 collision), +1EC missile threat, +1EE ground target, +1F0 designated target (guess),
+1F2 air target, +1F4 last shooter (1521:0ed2), +1F6 missiles allowed (set by the INTL loader), +1F7 GOAL contains 1,
+1F8 "was hit/shot at" this tick.

## 1. Call tree

```
1499:0222  AI tick (per plane)
  13fc:002b          reset stick and steering targets
  [flight+96 bit5 && +162]  1911:21e3   else  1499:0371
  1499:0371: flight+96 bit 5 clear -> 1521:0006; set -> end maneuver (167c:00ab), flight block +20 = 0
  13fc:031c          controller, when flight+6D = FFh
1521:0006  per-plane think
  1911:0cfd, 1911:0617             (bookkeeping, not decoded)
  1b55:026e  collision avoidance   if order != A1/A2, flight+20 == 0, DS:323D > 3, no maneuver, +1EA <= 3
  missile threat (+1EC):           1521:0b05 evade  if (no maneuver and no reaction yet) or level 2
                                   else 1521:0aa4 decoys  if (no maneuver or level != 0) and fast window 1521:10d8
  1b55:0341  engage reaction       if nothing reacted yet and +1EA <= 1
  if nothing reacted:
     maneuver running and +1EA != 0  -> maneuver vtable +0Ch (tick)
     else flight block (+0B)->[0]+20 != 0 -> 17cd:05e8 (order)
     else goal list +166: call each until one returns non-zero
```

**Goal list** (pilot+166, 8-byte entries, built by ovr000 a000:05e6 from the profile's `GOAL` chunk; table DS:01C4):

| GOAL byte | handler | remake |
|---|---|---|
| 1 | no entry; sets +1F7 = 1 (a000:0634), which enables the engage reaction | (not modelled) |
| 2 | 17cd:05e8 order handler | `executeGoalAction` |
| 3 | 17cd:0936 wander (random point +-10000 x 30000 units, 30 s, through the nav maneuver) | `tryWanderRandom` |
| 4 | 1521:0d8a air combat (maneuver selector) | `combatStep` |
| 5 | 1521:03c6 morale / wingman reaction (every 5 s, +153) | `moraleReaction` |

Almost every profile has GOAL 2,1,4,3 (some 5,2,1,4,3). 17cd:05e8 dispatches on the order (+10A, table cs:090A):
FFFF/BF -> 1521:01ae (fly to waypoint) else wander; A7/AC -> 1521:0d8a; A8/A9 -> 1521:01ae then 1521:0d8a; A4/A5 ->
17cd:0e0c; A1 takeoff / A2 landing objects; AA -> 1911:0005. An order that is "done" (17cd:03c2) returns 0 and the
next goal runs, so planes with a finished or no order fight through GOAL 4.

**Maneuver objects.** Each is a C++ object: +0 vtable (DS word), +2 previous maneuver (far), +6 pilot (far), +0A own
world object (near, guess), +0C type byte, +0D pilot (far), +11.. class data. Vtable (16 bytes, far pointers):
+4 evaluate(info) -> score byte, +8 start(info), +0C tick. Start `167c:00e9` pushes: saves pilot+0D at +2, sets
pilot+0D = self. End `167c:0061` pops: pilot+0D = saved, pilot+19 = own type, and when nothing was saved calls the
pilot's vtable +1Ch(1). Cancel `167c:00ab` clears pilot+0D, pilot+19 = type, vtable +1Ch(0). `info` is the 10-byte
block 1521:0d8a builds: +0 target, +6 duration 2.0 s (1521:0dcc / 0ded).

Built by the profile loader (ovr000 a000:014e-050f) for every AI pilot, list order and weight 0:

| list | type | vtable | stored at | evaluate | start | tick | what |
|---|---|---|---|---|---|---|---|
| - | 15h (21) | 02CC | +BE | 167c:011a (0) | 167c:04c6 | 167c:0512 | navigate (autopilot), never scored |
| - | 14h (20) | 02AC | +C6 | 167c:011a (0) | 167c:03c8 | 167c:045c | fly a given direction, full throttle; used by collision avoidance |
| 0 | 13h (19) | 029C | +C2 | 167c:05a7 | 79c9:0039 | 79c9:0034 | ground attack (not decoded) |
| 1 | 16h (22) | 028C | +CE | 167c:0965 | 167c:0a44 | 167c:0a8a | **attack: aim and fire** |
| 2 | 0Eh (14) | 027C | - | 1797:0161 | 167c:080f | 167c:0846 | low-height climb-out |
| 3 | 0Fh (15) | 026C | - | 1797:01bb | 167c:08ba | 167c:08f1 | slow-speed recovery |
| 4 | 07h (7) | 025C | +CA | 1797:014f | 167c:05f8 | 167c:06c4 | **pursuit** |

Then the profile's `MVRS` chunk (pairs code, signed weight; ovr000 a000:0548, list capped at 10 entries) adds, via
a000:0a51, **only codes 3 to 6**; every other code (1, 2, 7..13, all present in the CD's profiles) creates nothing
and is skipped (a000:057f):

| MVRS code | type | vtable | evaluate | start | tick | what |
|---|---|---|---|---|---|---|
| 3 | 3 | 022C | 1797:0005 | 167c:015b | 167c:01e3 | jink |
| 4 | 4 | 023C | 1797:020e | 167c:1003 | 167c:103f | zoom climb |
| 5 | 5 | 021C | 1797:0086 | 167c:02a7 | 167c:02e4 | Immelmann |
| 6 | 6 | 024C | 1797:02ca | 167c:1086 | 167c:10c2 | split-S |

Profiles on the CD (SC.dat, scanned): the "R" files (FL 5-10) have MVRS 1+2, 2-1, 4 0, 5-1, 6-2, 7 0, 13-2, so GOG
gives them 4 (0), 5 (-1), 6 (-2); the aces (FL 14-16) mostly 3,4,5,6 at 0; some files only 3 or 3,4.

## 2. The air-combat selector, 1521:0d8a

```
if pilot+0D != 0: tick it (vtable +0C), return 1                      (1521:0d95)
target = 1632:011e(pilot, allowGround = 1)                            (1521:0de2)
if none: return 0  (next goal, normally the wander)
13fc:0803(pilot, target)                                              (1521:0e12)
best = -1000
for each entry i of +1B8 (count +1B6):
    skip if entry.type == 16h and pilot+19 == 16h                     (1521:0e3b)  // no attack right after an attack
    s = entry.evaluate(info); skip if s == 0
    total = s + entry.weight + (rand & 1 ? +1 : -1)                    (1521:0e6c)
    if total > best: best = total, pick entry                          (strict: earlier entry wins a tie)
pick.start(info); return 1                                            (1521:0ec3)
```

So a new target is chosen **every time a maneuver ends** (every 2-8 s), and nothing interrupts a running maneuver
except the reactions of 1521:0006 (collision, missile, engage).

### 2.1 Target selection, 1632:011e(pilot, allowGround)

Walks the object list DS:5713 (1ec2:05c3). Initial best score -100 (1632:01c4). For each object `c`:
- kind = vtable +34h; ground = c's info (vtable +0) +11h == 2. Skip unless kind == 6 or ground (1632:0239).
- Skip ground if !allowGround (0255); skip same side or side 0 (0264, 026c); skip ground if the pilot has no
  air-to-ground weapon (3922:287e(+D4, FCh) == 0, 0275).
- 13fc:0803(c) for the geometry.
- Ground: +5; class 13h with c+53h set and its range (+3Eh of info) > distance +20; distance < 4E4D (5000) +5;
  +1EE == c +10; +1F0 == c +20; +124 == c +40 (02a1-02fd).
- Air: skip if c's flight block (+51h, vtable +44h) has +96 bit 5 set (and forget it as +1F2) (030b-0358; the bit is
  "pilot ejected", set by the AI ejection and the kill handler's bail-out: the force sum 5401:0631 then drops thrust and lift). **Skip if level != 2 and +161 == 0 and |4E2D| > 140** (035e-0381). Then:
  c's info +52h > 6: +25, and if distance < 4E39 (1400) +10 more, and if 4E31 < 30 (it points at me) +50 more
  (038e-03ad); distance < 4E3D (4000) +2; distance < 4E41 (45000) +2; +1F4 == c (last shooter) +10; +1F2 == c
  (current target) +15; +1F0 == c +10; +124 == c (assigned) +25 (03b0-03fd).
- Keep the highest (strictly greater).
- None found and own side FFh: the player (1632:0427). (A special case at 1632:0126: with DS:140D & 140E set and 50
  frames in a row with DS:322F x DS:323D > 12C00h, return the player at once; meaning unknown.)
- Result stored: ground -> +1EE (and +1F2 = 0), air -> +1F2 (and +1EE = 0) (0451-04a2).

No skill roll, no randomness, no distance limit other than membership of the list. Info +52h is a per-type byte of
the object (guess: the remake's `combat_class`, JINF +52h; fighters >= 9 by 1b55:0341's test).

### 2.2 Attack (type 16h): the only maneuver that fires

**Evaluate 167c:0965.** Needs (pitch 4E87 >= 0 or height 4E91 >= 4E5E[level]) and 4E1C == 6. Sets +11 = 1,
+12 = +13 = 0 (missiles / gun frames fired), +16 = 4.0 s, +20 = target, +14 = weapon 167c:0e19, +1E = quality
167c:0cf6. Score **9** if may-fire 167c:0f3a, the station 3922:28c4(+D4, +14) accepts the weapon, and +1E > 7;
else 0.

**Weapon choice 167c:0e19** (only if |4E2D| < 90; the missile flags only if pilot+1F6):
- distance < 4E39 (1400) and a gun (mask 800h) -> 800h
- else distance > 1400 and a radar missile (700h) -> 700h
- else an IR missile (3) and distance < 4E49 (17700) -> 1 if beam (40 < |4E2F| < 140) and an all-aspect one (mask 1),
  else 3
- else 0.

**Quality 167c:0cf6** returns 10 or 0. 10 when all of: may-fire 0f3a; (distance <= 2 x 4E39 = 2800 or level != 2)
(0d22); |4E2D| <= 25 (0d4d); |elevation of the line of sight| <= 12.0 deg (511e:045a on 4E1D, compared with 0C00h);
distance within the weapon's range: gun 4E39 1400, 700h 4E41 45000, 3 or 1 4E49 17700 (none: no check); and not a beam
shot (40 < |4E2F| < 140) unless the weapon is mask 1 or the gun. **No minimum range** for any missile.

**May fire 167c:0f3a** (by TH +B2): gun while frames +13 < 3/6/12/20 (TH < 5 / < 10 / < 14 / else); missile when
seconds since the last launch (+E0 clock - +1A) > 30/12/4/2. (As GOG_BUILD.)

**Start 167c:0a44:** evaluate if +11 == 0, push, +11 = 0, tick at once.

**Tick 167c:0a8a** (every think while it runs):
- +16 -= dt; trigger and lock request cleared.
- `1499:0517` aim test (0ae0). Writes **4E6B = 256 x unit(rel) + 256 x (nose - W)**, where W = 1499:03c0 = the current
  weapon station's direction (station object vtable +18h, body -> world 6415:082e; own forward 4E77 if none). That is:
  **pure pursuit of the target's present position**, corrected so that W (not the nose) points at it. **No lead.**
  In window when |pitch(rel) - pitch(W)| < 7.0 deg and |heading(rel) - heading(W)| < 7.0 deg (8.8, 1499:06bd-07f1)
  and distance < 4E39 (07fe). In window and level != 0: the plane's matrix is set at once to the aim direction
  (orthonormalise 611e:2795, world object vtable +40h, 1499:0839-0858).
- **Wanted speed 4E85 = the target's speed** (|target velocity| >> 8, 0b27). No closure margin.
- If may-fire and the station accepts the weapon:
  - gun (+14 & 800h): trigger (+1C = 1) and +13++ when in window, or a burst is going (+13 > 0), or the AA roll
    1521:08e3 fails (0b60-0b98);
  - missile: if +1E > 0: if the weapon system's lock (+D4 -> +0Dh) is this target, launch 3922:10fe; on success
    trigger, +1A = clock, +12++ (0bfc-0c18); else request a lock (+21 = 1, 0c47).
- Ends (167c:0061) when +16 < 0 (4.0 s) or the target is gone. 4EA1 is not set.

### 2.3 Pursuit (type 7)

**Evaluate 1797:014f:** 5 when 4E1C == 6, else 0. So with the default list, pursuit (5 +- 1) runs whenever the
attack does not qualify, and between two attacks (the attack cannot follow itself).

**Start 167c:05f8:** push; +13 = info duration (2.0 s); +11 = target; flight+6D = FFh; 4E6B = rel (4E1D..) and the
speed rule. **Tick 167c:06c4:** +13 -= dt; 13fc:0803(target) again; same steering and speed; ends at 2.0 s or no
target. Side effects (own side FFh, target the player): distance < 4E39 and |4E2D| < 30 and |4E2F| < 30 -> DS:5096
= own object ("on your six"); distance < 4E39 and 4E31 < 30 -> DS:164D = 1.

**Steering: 4E6B = target position - own position.** Pure pursuit, no lead, no offset, no gun-line correction.

**Speed (05f8 at 0666-06bd, 06c4 at 0791-07e8):**
- |4E2D| < 30: if distance < 4E39 / 2 (700) and level != 0 -> 4E37 (target speed), else 4E37 + 100;
- else 4E64[level] (150 / 175 / 250).

### 2.4 The other combat maneuvers (MVRS 3-6)

All need 4E1C == 6 in their evaluate. Durations count down at +13 (+12 for type 6) by DS:322F.

**Type 3 jink.** Evaluate 1797:0005: 4E31 <= 30 (it points at me), |4E2D| >= 150 (it is behind me), distance <=
4E39 (1400). Level 2: 0 if the last maneuver was a jink; 4 if distance < 700, else 0. Level 0-1: 5 if distance <
700, else 4. Start 167c:015b: duration info (2.0 s); +17 = target is the player; state +11 = random(5) if height
< 4E5E[level], else random(8) (167c:01ae-01cb). Tick 167c:01e3: 4E85 = 4E64[level]; jump table 167c:0297:

| state | 4E89 pitch | 4E8F turn |
|---|---|---|
| 0 | +30 | -30 |
| 1 | +30 | - |
| 2 | +30 | +30 |
| 3, 4 | 0 | -30 |
| 5 | -30 | -30 |
| 6 | -30 | - |
| 7 | -30 | +30 |

(4E8F = +-30 puts the controller in its states 3-4: 25 deg bank turn with pitch hold, 13fc:04eb / 055e.) So low
pilots (under the floor) only climb or turn level. Ends at 2.0 s.

**Type 4 zoom climb.** Evaluate 1797:020e: height <= 4E51 (8333); last maneuver a split-S (type 6) -> 9. Else needs
|4E2D| > 89 and (4E31 > 89 or distance >= 4E39). The score starts at **0**; if the last was type 4: 9 when the
height 4E91 < 1000, else +3. Then 4E31 < 155 +1, else +3; height < 4E5E[level] +4, else height < 1000 +2; capped
at 8. (Re-read 2026-12-12: the 1000 and floor tests are on 4E91, the height, not the distance; an earlier reading
started the score at 3 for every zoom, which made a MiG with the player behind it zoom away for good instead of
pursuing: MISN-3A.md.) So a first zoom high up scores 1 or 3 against the pursuit's 5 (plus the MVRS weight and the +-1 roll each). Start 167c:1003: duration
2.0 s. Tick 167c:103f: 4E89 = 30 (0 when speed 4E83 < 100), 4E85 = 400; bank and heading left alone.

**Type 5 Immelmann.** Evaluate 1797:0086: height <= 8333, speed >= 200, pitch -10..20, 504e:002e(+D8) == 0 (not
damaged: the sum of the 23 slots' damage; read 2026-12-10). Head-on (distance < 2 x 4E39, |4E2D| < 20, |4E2F| > 160) -> 7. Else (height 4E91 < 1000 ? 3 : 0; 1797:0108, not the distance) plus
|4E2D| >= 151 -> +3, >= 91 -> +1. Start 167c:02a7: 8.0 s, state 0. Tick 167c:02e4 (table 03c0), 4E85 = 400:
state 0 bank target 0 until |bank| < 20; 1: bank 0 and pitch stick = 4E55[level] until pitch > 35; 2: stick
4E55[level] until pitch < 30 (over the top); 3: pitch target 0 until pitch < 15, then end.

**Type 6 split-S.** Evaluate 1797:02ca: 4E31 < 31, distance <= 4E45 (1800), pitch -12..20, **last maneuver was the
pursuit (type 7)**, height >= 2 x 4E5E[level]. Score: speed < 130 -> 2; |4E2D| > 135 +2; distance < 2 x 4E39 +5;
cap 8 (0 = not chosen). Start 167c:1086: 8.0 s, state 0. Tick 167c:10c2 (table 11ad): 0 speed 300, bank 180 until
|bank| > 160; 1 bank 180, speed 150, stick 4E55[level] until pitch < -35; 2 speed 150, stick 4E55[level] until pitch
> -35; 3 speed 300, pitch 0 until the 8 s run out.

### 2.5 Safety maneuvers in the same list

**Type 0Eh climb-out.** Evaluate 1797:0161: 10 when pilot+19 != 13h, flight+6D == FFh, height <= 4E5E[level] and
pitch < 0. Start 167c:080f: 4.0 s. Tick 167c:0846: below height 200 with 504e:002e(+D8) set, 1499:0188 (the ejection,
below); 4E89 = 20, 4E8D = 0, 4E85 = 300, **4EA1 = 1** (0898).

**Type 0Fh slow recovery.** Evaluate 1797:01bb: 10 when flight+6D == FFh and (flight+96 bit 6 = the player's wing stalled, set only for the player at 5401:023d, so never for an AI; or speed 4E83 < 80
and pitch > 0). Start 167c:08ba: 8.0 s. Tick 167c:08f1: as 0Eh but 4E89 = 5, **4EA1 = 1** (0943).

Scores 10 beat the attack's 9 except on a tie of 10 - 1 vs 9 + 1 where the attack, earlier in the list, wins.

### 2.6 Reactions in 1521:0006 (around the selector)

- **Engage 1b55:0341.** Runs a retarget 1632:011e(pilot, 0) (air only) when +1F8 (hit / shot at) or the **slow**
  window 1521:10a7 opens (once per (mask+1) s of +E0: 8 s for FL < 6, 4 s otherwise). Then, with an air target,
  +1EA == 0 and GOAL containing 1 (+1F7): unless hit, needs |bearing to it| >= 151, |heading difference| <= 29 and
  distance < 4E39 (it sits on my six in gun range). Then +1EA = 1 and: if own info +52h >= 9, cancel a nav maneuver
  and run 1521:0d8a (fight, returns 1); else if idle and order FFFF/A5/A4, break off into the wander (17cd:0936);
  order AA (wingman of the player) has its own branch. 50% radio call 6 when the order target is the player.
- **Missile 1521:0b05** (as ported, GOG_BUILD): band 1521:0929 by weapon class (700h: < 4000 / < 45000 / else;
  3: < 1800 / < 17700 / else); decoys in bands 1-2 (fast window); band 1 level 2 above 3 x floor: pitch -45, speed
  0, throttle 0; bands 1-2 otherwise speed 300 and beam (1499:011c, flip when > 90); band 3 speed 300 away from it;
  4EA1 = 1; under 3 x floor the wanted direction is flattened.
- **Collision 1b55:026e / 0000** (`out/ghidra/collide.c`). With no maneuver, for each aircraft (info +11 == 1,
  class 6, not self) of list DS:0903: a prefilter on the raw 24.8 horizontal differences, `dx*dx + dy*dy <= F4240h`
  with 32-bit `imul` / `add` (1b55:000b-004b), so it **wraps**: under about 181 m apart it passes only within 3.9 m,
  farther pairs pass whenever the sum wraps negative (about half of them, by position). Then the listing's test
  (sub_DD21, 8.8 values): closer than 80 (0x5000), or closing (> 0) at under 90 deg (0x5A00) with a miss distance
  under 80 and the along-track distance <= 4.0 s x closing speed. A hit starts the type-14h maneuver on 1632:000e's
  direction, +1EA = 3; while +1EA = 3 the maneuver is ticked. The listing has no prefilter; ported in
  `collisionCourse` (so formation wingmen, under 181 m, no longer trigger it). Checked live, MISN-2A, 150 s
  (`scripts/dosbox_x/collide_watch.py`): the prefilter passed for pairs 492-2995 m apart, never closer, and no
  avoidance started; the remake before the port had the two TWPGOONs swerve from each other at 87 m.

### 2.7 The goal handlers, the engage reaction and morale (read 2026-12-10, Ghidra decompiler, code only)

`out/ghidra/goals.c`, `morale.c`, `engage.c` (DecompileTree at linear 18606, 155D6, 153BE, 182B8, 1A5E3, 1A30A, 1B891).

- **Wander 17cd:0936** = the remake's `wander()`: with no maneuver, a new point when the nav is done (controls +1A)
  or the last maneuver was not the navigation (+19 != 15h): direction (rand % 20000 - 10000, same, 0) normalised x
  30000, height +12A above the ground under the plane, climb clamped to +-1000, speed +12E; navigation for 30 s.
  Otherwise the old segment again. A running maneuver is ticked. Always returns 1.
- **Order dispatch 17cd:05e8**, table 17cd:090a (11 codes, then 11 handlers): FFFF / BF -> 066b (1521:01ae, else
  08f8 = no action, next goal); A1 -> 07f9, A2 -> 06d9 (take-off / landing); A4 / A5 -> 0683 (17cd:0e0c: with no
  maneuver, a 2 s navigation to +10C with the stored velocity +118 for A4 / A5, else direction x speed +12E; a
  running maneuver is ticked); A7 / AC -> 06c5 (DS:164A = 1 when dl is set, then **only 1521:0d8a, returning its
  result**); A8 / A9 -> 068f (1521:01ae, else 1521:0d8a, else 08f8); AA -> 0659 (1911:0005, not decoded: Ghidra
  has no function there). The remake's A7 returned 1 whatever the selector did (a plane with no target coasted);
  now it returns the selector's result, so the next goal (the wander) runs, as GOG.
  Same for A8 / A9 and AC (2026-12-11, `defendExec` / `attackAreaOrder`, GOG path): with nothing to fly to or fight
  they return 0 and the next goal runs; the remake wandered itself (A8 / A9) or flew the listing's patrol back to the
  area centre (AC, sub_8548; GOG's handler has no patrol). No AC in the 15-mission sweep (6X, C3 use it).
- **Fly to waypoint 1521:01ae**: the point (+FC object or +FE/+102, height +12A above ground); farther than +126
  (radius) -> 2 s navigation at speed +12E, returns 1; else 0 (17cd:05e8 then wanders). As the remake.
- **Engage 1b55:0341** (ported as `gogEngageReaction`): the test runs only when hit (+1F8), when the slow window
  opens (1521:10a7, with the retarget 1632:011e(pilot, 0)), or while +1EA == 1 (to clear it); the remake's listing
  port tested every think. Needs an air target (+1F2), +1EA == 0 and GOAL 1 (+1F7). Unless hit: |bearing| >= 151,
  |heading difference| <= 29, distance < 4E39. Then +1EA = 1 and:
  - order AAh and +136 == 0 (a wingman not yet released): engages (+136 = 3, +124 = +1F0 = attacker, +14F = clock)
    when **its leader is not the player** (+132 != DS:5092) or the attacker's pilot (+55; its +6 == 1) has this plane
    as its air target (+1F2); radio 12h if the leader is the player. The listing's port had the first test
    inverted (it engaged when the leader was the player).
  - else, order AAh or info +52h < 9: with no maneuver and order FFFF / A5 / A4, nav done, +164 = 1, wander.
  - else (a fighter): cancel a navigation maneuver, 1521:0d8a, return 1.
  - Then, when the leader is the player: radio call 6 on a coin toss (rand & 1). The listing's port had no such call.
- **Radio 1911:129a(pilot, to, code, forced)**: skipped when pilot +163 is set or, unless forced, the talk gate
  1911:1403 refuses; else records the time (+143) and code (+147), and for code 6 the time in **+F4** (-100 at the
  pilot's reset, ovr000 a000:0dfa).
- **Morale 1911:14d3** (cached per tick in DS:4E6A; ported as `gogMorale`): 100, or 0 when 504e:000b(+D8) and
  504e:002e(+D8) and flight +8A != 0 (the remake's "damaged" test, not re-checked); + flight +8E x 51 / +8A - 50
  (fuel); -50 more for orders A7 / A8 without a usable weapon, or AA when DS:36F2+6E == A8 and 259c:04ef == 0 (not
  ported). Unit term -8 x alive enemies - 32 x own losses only when the camp counters pass (DS:36F5 != 0, 36F7 <=
  36F5, 36FB <= 36F9): **the listing returned the old morale when they fail, GOG just skips the term.** -50 when
  +1EA != 0; + CN band 0/15/30/50/75 (+B4). Then, if **DS:1653** (last frame's copy of DS:1646, set by 1521:0037 when
  any enemy, side FFh, AI pilot thinks; copied in 3557:0053): **49 within 15 s of +F4** (the last radio call 6),
  else capped at 79. CN > 9 -> at least 25; CN < 1 -> 0. Bands < 25: 5, < 50: 4, < 80: 3, else 2. The listing
  capped at 79 when enemies were alive and had no 15 s rule. The same DS:1653 replaces the remake's "enemy within
  radar range" in the morale reaction (mutiny needs it clear, engaging on one's own needs it set).
- **Morale reaction 1521:03c6** = the remake's `moraleReaction` in its branches (enemy at morale 4-5 flies home +1000
  at (250, 100, 0) with order A5; the player's wingman turns on the player, leaves the fight at (250, 0, 0) with
  order AA and +132 = player, or engages on its own). Small differences not ported: GOG tests the leader (+132)
  and the escort (+134) separately; the "engage on its own" branch calls 1911:0c2d (not read).
- **Discipline 1911:11fa**: more than 3 s after +149, +165 = LY (+B5) + {+7, +4, -3, -5}[morale - 2] > 7 (jump
  table 1911:1292, read with `dis_gog.py`): the remake's table, unchanged.

So in GOG, a player's wingman that reacts to an attacker radios 6 half the time, and for the next 15 s its morale is
4: at the next morale reaction (every 5 s, GOAL 5 profiles) an undisciplined one leaves the fight.

### 2.8 The follow order (AAh), 1911:0005 (read 2026-12-10, `dis_gog.py`, `out/ghidra/wingman.c`)

Same structure as the listing's sub_B953 (map 0.86), which the remake ports as `followAllyOrder` (states +136h 0-3).
Runs when the leader +132 is the player or the order is AAh.
- The listing's "turn on the player" test reads `byte_6E33B`, set right after `int 15h` AX=1209h BX=5650h (a
  protection check); GOG reads DS:140D & 140E (set in a dozen places from the same kind of check) and needs 50
  frames in a row with DS:322F x DS:323D > 12C00h (counter DS:321C). Not ported: a legitimate copy never sets it.
- Then the formation tick 1911:21e3 (= sub_DAA9, 0.95); a leader whose flight +96 bit 5 is set is dropped.
- State 0 (follow): the player's target (DS:509A) with a disciplined pilot (1911:11fa) -> +136 = 3 on it, forced radio
  10h, 12h left for later (+148); else formation, a running maneuver, the selector when +1EA == 2, or 17cd:0bd6
  (navigate 1000 above the leader with its velocity + forward x 200 when it is under 333 above its ground (17cd:0d0d, 14D00h), else
  the pursuit maneuver on it). State 1: order AC on the leader for one think. State 2: home (2 s navigation).
  State 3, a ground +1F0: the ground attack maneuver. State 3, an aircraft: **1911:090e**, below. After most paths
  1911:04a6 (= sub_BD3F) makes the pending radio calls.
- **1911:090e** (the listing's sub_C17A is only 0.60 like it; the remake fought with the selector until the target
  died). No leader or no +1F0 -> +14D = 0, +136 = 0, +164 = 0 (back to following). Not an aircraft -> nothing. +1F2
  = +1F0 if empty. Then on +14D (jump table 1911:0c25):
  - 0 (or > 4): |bearing to the target| and |heading difference| from 1499:0019; cancel the maneuver; bearing < 60
    and difference < 90 -> 3, else 1.
  - 1 (1911:0a88, re-read 2026-12-15): the leader's (+132) heading (vtable +3Ch, +0Ch), horizontal and unit, turned
    90 deg, sign flipped when more than 90 deg (1499:0019) from leader -> me (+D2 position minus +132's): an outward
    break on this plane's side of the leader's track (not toward the target). As the type-14h maneuver (+C6: fly a
    direction, full throttle) for 4.0 s; -> 2.
  - 2: tick the maneuver; when none is running -> 3.
  - 3: 1521:0d8a; nothing to do -> 4; for a plane not on side 1, more than 60 s after +14F -> 4.
  - 4: as "no target": back to following.
  Ported as `gogWingmanEngaged` (air targets only; `SC_LISTING_COMBAT` keeps the selector until the target dies).

### 2.9 Radio, hit call, ejection and the think's listing leftovers (GAPS item 12, read 2026-12-10)

- **Talk gate 1911:1403** (the listing's sub_CC7A): the talk value is VB (+B3h; GOG_BUILD: +B2h TH, +B3h VB) for
  messages 6, 8, 10h, 11h, 13h and 20h (table 1911:14bb), else 16; the same message as last time -3 (if > 3); 0 or
  +136h == 2 -> no; > 14 -> yes; else more than 80 / 60 / 40 / 30 s since the last message for < 4 / < 8 / < 12 /
  more. The remake read TH, had 7 for 13h and 20 s for the last band.
- **Radio 1911:129a**: after the enemy-voice cries, a 3 or a 6 becomes 1Fh when `rand & 3Fh == 0` (134e). Not in
  the listing.
- **Hit handler 1521:0ed2** (+1F8 = 1 for weapon classes 6, 8, 0Dh): the player's own weapon sets DS:1642h (enemy
  hit) / 1643h (friend hit), no radio; any other shooter's weapon, on side 1: 07 (forced) when damaged
  (504e:002e) and the gate passes for 07, else 06 when it passes; a ramming hit (the shooter is the object itself),
  side 1: 06 (gated); rammed by the player: DS:1648h. No ground-shooter 13h branch (the listing's), now gated to
  `SC_LISTING_COMBAT`.
- **The player's six, DS:509A** = the frame latch of DS:5096 (3558:012e). Two writers, both for an enemy (+50h FFh)
  whose target is the player: the pursuit tick (16e0:00b0, in gun range, |4E2D| and |4E2F| < 30) and the aim helper
  1499:0517 (the listing's sub_6977) that every attack tick runs first (1720:00a0): the player within 30 deg of the
  enemy's nose and the player's velocity within 30 deg of it, at any distance. The same block also raises DS:164D
  (the player on an enemy's tail) and DS:164E (an enemy attack tick) for the music (GAPS item 12).
- **Wingman calls 1911:04a6** (sub_BD3F): 10h on DS:509A (the player's six), 11h on DS:509C with +55h == player, and
  **13h on DS:165E** (the latch of DS:164C, set by the gun-site tick 4fbb:0097 while it fires at the player from
  within 2000, held 16 frames by DS:295A). DS:509C has no writer in the code read (only its clear, 3557:016d); see
  GAPS item 12 for the live check.
- **Ejection 1499:0188** makes no decision: the climb-out (0Eh) and slow-recovery (0Fh) ticks call it below 200 with
  any damage. With a player in the mission: a seat (+63h) -> forced 09, bail out, killed with no killer, flight +96h
  bit 5; no seat -> forced 0Ah. No same-side test. Ported as `gogEject`.
- **Think 1521:0006** has no retarget after an air-to-air launch (sub_3314), no ace threat break (sub_5392), no
  stall / ground reflexes (its 0Eh / 0Fh are selector maneuvers) and no gun-burst continuation (loc_850B); these
  now run only under `SC_LISTING_COMBAT`. 1911:0cfd (a lock check on the player) and 1911:0617 (radio / morale
  events) are the two calls at its top.
- **Station direction 1499:03c0** (= the listing's sub_6469, same call): the selected station's weapon model +18h with
  the target and the station: the gun's predict (listing loc_4D770, `gunPredict`), the zero vector for a missile
  (listing loc_42E80), so the nose. In 1499:0517 W only enters the 7 deg window (e / h between D and W, 0614-06b5);
  the snap (0814) and the steering (0862: 4E6B = 4E1D) use the line of sight. Ported in `gogAttackTick`.
- **Ground attack, type 13h** (overlay 3, file 07DC90, `dis_gog.py 85A9:...`; far calls through the VROOMM segment
  table at file 71180h; spec in the session notes `gog_ground_attack.md`). Evaluate 167c:05a7: 5 for a ground info
  target with a loaded weapon in mask FCh. Start 85A9:0000: state 0, 2.0 s, target pilot +1EE else +124. Tick
  85A9:0134 (table cs:0193): states 0 / 1 (01A1): the 2 s timer runs; aim point = target + 1000 up; |bearing| < 30
  and < 2000 horizontal -> bank 0, state 2 once |bank| < 5; >= 30 and < 2000 -> state 0; < 30 -> state 1; state 0
  flies the whole reversed line until 3000; speed 300 beyond 4000 or in state 0, else 100. State 2 (0364): hands
  over to the navigation (point A, velocity unit(A - own) x 100, throttle 3). State 3 (049E): weapon chosen once
  (AGM-65D, GBU-15, Mk-20, Mk-82, Durandal, LAU-3 3 s); a bomb drops when the predicted miss is under 20 + (33 v -
  3200) dt, + 150 when 3 dice over AG (+B6). State 4 (00B9): until the released object is gone. **Ported:** the
  approach geometry of states 0 / 1 and the release tolerance with its 16-bit wrap and 3-dice AG roll
  (`updateGroundAttack`, GOG path), and the bomb predict: the model's +18h is loc_41311, identical in GOG
  (sub_4114D maps at 1.000); 85A9:0862-0877 passes h = own height - target height, and loc_41311 takes X = own
  height - h for any mode but 0, so the fall uses the *target's height above sea level* (a GOG quirk); t = (vz +
  sqrt(vz^2 + 2 g X)) / g, g = 9.797, less X / ((2000 - own height) x 3 / 256 + 290) for mode 3 (Mk-20 / Mk-82);
  mode 5 (Durandal) is 2500 ahead. State 4 was already as GOG (pitch 5 until the weapon is gone).
  Live, MISN-5A (MiGs killed through RAM, `drop_kill.py`, player held by `hold_track.py`): the original's three
  TU-20s fly south at about 285 m/s, reach the base about 4.5 min after their activation, then circle it at 1400 -
  5000 for 16+ min without destroying their target (one flew into the ground). Remake (campaign_check
  `SC_SPARE=TU-20`): with the listing's drag predict one bomb destroyed the target 10 min after activation; with
  GOG's, three bombs (speed under 100 hits the 16-bit wrap: tolerance about 2600) and the target falls after 14.6.

## 3. GOG vs the remake

| GOG | remake | differences that change who reaches gun / missile range |
|---|---|---|
| 1499:0222 / 1521:0006 | `tick`, `topLevelThink` | GOG runs the maneuver to its timer; the remake's `behaviorSelector` pre-empts every think (below). Order of reactions is the same (collision, missile, engage, goals). |
| 1521:0d8a selector | `combatStep` + `runTournament` | GOG: no per-tick fire/pursue override; retarget at every selection; attack cannot repeat; list = 19, 22, 14, 15, 7 + MVRS 3-6 only. Remake: fixed {20,14,15,16,21,7,19,4} + every MVRS id (1, 2, 13, 16 ... do not exist in GOG). Since GAPS 47 (`gogCombat`): a running maneuver (navigate 15h included) is ticked first and returns 1, as 1521:0d92; the port had cancelled it on every call. |
| 1632:011e target score | `acquireBestThreat`, `scoreAirCandidate` | GOG: additive integers (+25 armed, +10 in gun range, +50 if it points at me, +2/+2 range bands, +15 current, +10 last shooter, +25 assigned), no FL roll. Remake: A/B weighted by AR/FL and an FL skill roll per candidate, range and missile terms. The 140 deg cutoff below level 2 is common. |
| 1b55:0341 engage | `gogEngageReaction` | Ported (2.7): tested only when hit or on the slow window, GOAL 1, the wingman test and the radio call 6. |
| 167c:0965/0a8a attack (22) | `behaviorSelector`, `gunSnap`, `attackMayFire` | GOG: chosen only when quality 0cf6 passes (bearing <= 25, LOS elevation <= 12 deg, in weapon range, no beam shot unless all-aspect, level 2 within 2800), then **4 s committed**. Steering = pure pursuit of the present position with the station-direction correction, **no lead**; **speed = target speed**. Remake: fires and steers every think whenever its own quality > 0, with `gunPredict` lead, no speed demand, and its own quality formula with minimum ranges. |
| 167c:0e19 weapon | `selectWeaponMask` | Same order (gun < 1400, radar > 1400, IR < 17700, mask 1 on a beam). Same. |
| 167c:0cf6 quality (10/0) | `computeFireSolutionQuality` (0-10 graded) | GOG has no minimum missile range and a hard 25 deg bearing / 12 deg elevation gate; remake lowers quality inside `range_close` / `range_medium` and with crossing. |
| 1499:0517 aim | `gunSnap`, `gunAim` | 7 deg window, snap for level != 0: as ported. GOG's W is the station direction (03c0), not a predicted gun line; GOG writes the aim direction as the wanted direction for the controller. |
| 167c:05f8/06c4 pursuit (7) | maneuver 7, `interceptDispatcher`, `interceptSpeed` | GOG: 2 s, pure pursuit of the present position, speed rule only (target + 100 inside 30 deg). Remake ID7: bits, lead points (`future_rel`, +4 s), 1/2/4 s timers, gun-line steering; speed rule ported. |
| 167c:015b/01e3 jink (3) | maneuver 3 | GOG: only with a bandit on my six inside 1400 pointing at me; 2 s of one of 8 random pitch/turn pairs at 4E64 speed. Remake ID3: random segments / split-S / climbs, 4 s, scored on nose/aspect. |
| 167c:1003/103f zoom (4) | maneuver 4 | GOG: 2 s at pitch 30, speed 400, target behind or after a split-S. Remake ID4: 90 deg bank break until 90 deg of turn. Opposite behaviour. |
| 167c:02a7/02e4 Immelmann (5) | maneuver 5 | GOG: wings level, full pull over the top, level; 8 s max, speed 400; head-on or target behind. Remake ID5: dive/climb phases toward the target, 10 s per phase. |
| 167c:1086/10c2 split-S (6) | maneuver 6 | GOG: inverted pull-through, only right after a pursuit with the target pointing at me within 1800. Remake ID6: climb then reversal. |
| 1797:0161 / 167c:0846 (14) | maneuver 14 | GOG: under the level floor and nose down -> 4 s at pitch 20, 4EA1. Remake: load-factor pull-out test. |
| 1797:01bb / 167c:08f1 (15) | maneuver 15 | GOG: speed < 80 nose up (or flight bit 6) -> 8 s at pitch 5. Remake: stall or IAS <= minimum with pitch > 30. |
| 1521:0b05 / 0aa4 | `reactToMissile`, `missileCountermeasures` | Ported. |
| 1b55:026e | `scanCollisionThreats` | Not compared in detail. |
| 17cd:05e8 / 0936, 1521:03c6, 01ae | `executeGoalAction`, `wander`, `moraleReaction`, `flyToWaypointOrder` | Compared (2.7): wander, fly-to-waypoint and the morale reaction match; morale value and engage reaction ported from GOG. |
| (none in GOG) | maneuvers 1, 2, 13, 16, 20/21 in the tournament | Do not exist in GOG's tournament (20 and 21 evaluate to 0). |

What this means in a fight (reading, not measured):
- A GOG MiG-21R (level 0, MVRS 4/5-1/6-2) cycles **pursuit 2 s (target speed + 100) -> attack 4 s (target speed,
  firing its 12 gun frames unaimed in the first second, no snap) -> pursuit ...**, with the zoom climb when the
  target is behind it and the Immelmann on a close head-on pass. It closes only during the pursuit seconds; during
  the attack it holds the range. The remake's MiGs pursue with lead and fire every think instead.
- An ace (level 2, MVRS 3-6) gets the attack only within 2800 and 25 deg, snaps the nose in the 7 deg window, and
  jinks (2 s) when someone sits on its six inside 1400.
- No GOG pilot leads its shots; the only "lead" in GOG is the boresight correction of the station direction.

## 4. Not decoded

- **Station direction (1499:03c0)** and **ground attack (type 13h)**: decoded since (the station's weapon model +18h:
  the gun's predict, zero for a missile; the ground attack in overlay 3), see their entries above; both ported.
- **Info +52h / pilot +161, +162, +1F0:** used as described, meaning guessed or unknown.
- **DS:140D/140E/321C/323D special case** in 1632:0126 and 0a8a: the copy-protection trap (2.8, line "GOG reads
  DS:140D & 140E"); a legitimate copy never sets it. Not ported, nothing open.
- **Collision avoidance 1b55:0000** (worked through 2026-12-11; raw far-call segments are Ghidra - 1000h): the test is
  2.6's (24.8: 80 m = 5000h, 90 deg = 5A00h, 4.0 s = 400h). The reaction 1632:000e(pilot, P, other): P = the other
  plane's position + its velocity x 4 s (526f:0265), direction = (own - other) x (P - other), a right-handed cross
  product (611e:0230), type-14h maneuver for 2.0 s, no near-zero fallback. The remake negated the cross product (the
  listing's sign; (x, up, -y) is a rotation of GOG's axes, so no flip is needed): it now swerves the way GOG does.
- **Orders (17cd:05e8 handlers):** 0e0c, 0bd6, 1911:0005 and 1521:01ae read (2026-12-10): as the remake except the
  AA air-engaged state (2.8, ported); 03c6 is the morale reaction (2.7).
- **13fc:0217** (checked 2026-12-11): the direction 4E6B is turned into 4E8F / 4E89 only when 4E8F = 0, 4E89 = 4E87 and
  4E8D = 4E8B, so any target a behaviour wrote overrides the direction; 031c then runs 0373 (4E8F), else 055e (pitch
  off), else 0674 (bank off), and 0740 only when 4E85 != 0. `CmdGogTargets` and `target_speed_ms > 0` match. Was: in
  particular whether a behaviour's 4E8F is kept when 4E6B also differs from 4E77.
- Think rate: 1499:0222 is called per frame (GOG_BUILD); durations here are in game seconds via DS:322F.

## AI missile lock (station tick)

Read 2026-12-10 from the disassembly (`dis_gog.py`) and Ghidra's decompiler (FUN_4922_11f9, FUN_2ec2_08a0,
FUN_4f54_0002); not checked in the running game. Far calls inside 4922 are image segments + 1000h (`lcall 0x1ec2,
0x8a0` = 2ec2:08a0, `0x34df:0235` = 44df:0235 pointer store, `0x3f54` = 4f54).

**Entry and caller.** The station tick is **4922:11f9(station far, controls far)** (ends 4922:231e). Its only
caller is **488d:0016(aircraft)**, the aircraft object update: after 4772:0dbd it calls it with aircraft+5Ah
(station) and aircraft+55h -> vtable +8 (the pilot's controls block, the same block as pilot+07h) (488d:002b-005b).
So every plane with a station, AI or player, runs it once per object update (per frame; guess: the AI think and the
object update run in the same frame, order not checked). Pilot+D4 is the same station object: the attack tick reads
+D4 -> +0Dh (167c:0bbd) and 11f9 writes [station]+0Dh.

**Station fields used.** +06 current weapon index, +09 owner world object (near; its +50 = side, +12 = position),
+0B "seeker agrees with the lock" flag, **+0D lock (near object)**, +0F the other mode's lock, +13 lock mode,
+14 slot array (12h bytes each), +18 current slot (far; slot+0 = weapon model, model +4B mask, +4E lock mode,
+4F guidance type, +50 range dword, +54 cone word), **+3E lock range (dword, world units), +42 lock cone (word,
degrees)**. +3E/+42 are 20000 / 60 by default (4be1:0e2x) and overwritten from an `INFO` chunk, dword then word
(4be1:123e, 4be1:1262-127c; which file the chunk is in was not traced).

**Mode +13 = model +4E, not "IR".** Weapon selection (4922:231f, 2540-25ef; called from the tick at 4922:1576 on controls +1D) sets +13 = 1 when the new weapon's
+4E is 1 and +13 = 2 when it is 2, swapping +0D with +0F (one lock kept per mode). Mode 1 = air (candidates whose
info +11 == 1, range/cone from station +3E/+42); mode 2 = ground (info +11 == 2, range/cone from model +50/+54).
An IR air-to-air missile is mode 1: **it locks with the station's radar range and cone, not the missile's.**
Selecting a weapon whose +4E differs from the lock's info +11 drops the lock (4922:155x-1600).

**Tick order (lock part).**
1. controls +23 (unlock) -> lock = 0 (1aed-1b08).
2. 1b0b-1d90: auto-lock, **player only** (owner == DS:5092, option DS:5113 set, no lock): same search as below with
   step direction 1. Never runs for an AI.
3. 1d93: if the current model is unguided (+4F == 0) and not the gun (+4B != 800h) -> 209a.
4. 1dd1: if controls +21 == 0 and +22 == 0 -> 209a (hold). Else the **request search** (1de5-2097), then 22a4.
   The hold check is skipped on every tick that has a request.
5. 209a **hold**: if lock != 0 and not 4f54:0002(lock, owner pos, owner matrix +0Ch, +3E, +42) (and not the player
   with DS:0818 set) -> lock = 0 (20a7-2104). 4f54:0002 is true when 0 < distance <= +3E and (option DS:510D set or
   dot(unit(rel), owner forward) >= cos(+42)) (4f54:0002-00f0).
6. 22a4: +0B = (4922:10fe(current slot, lock) == lock). 4922:10fe(slot, obj) runs the weapon's seeker choice
   4f54:037d (signature 0D2h, decoys, player weight; the code the remake's `SeekerChoose` ports) and returns the
   object it would take, or 0.

**Candidate choice 2ec2:08a0(list DS:5713, owner, current, range dword, cone word, mode, dir)** (returns an object):
- Iterates the whole list with 2ec2:05c3. Skips: no info (vtable +0 returns 0), the owner, `current`, info +11 !=
  mode, distance >= range << 8 (5415:027a length of the int32 24.8 difference, 0a17-0a52), and unless cone == 180,
  dot(unit(rel), owner matrix row at vtable+3C +0Ch) < cos(cone) (60b1:0055 on cone << 8, 511e:01d4; 0a55-0a90).
  **No side, class, aspect or signature test here.**
- Keeps: nearest (bp-4), "farthest" (bp-0E, updated only when the object was not a new nearest, 0a93-0ad8), and
  the step candidate (bp-2). With dcur = distance of `current` (0 if none): dir != 0 -> the candidate with the
  smallest d > dcur (0aef-0b0d); dir == 0 -> the largest d < dcur (0b0f-0b29).
- Returns: the step candidate; else (wrap) dir != 0 -> the nearest, dir == 0 -> the "farthest"; else `current`
  (0b4c-0b81). So it is **a cycle through candidates ordered by distance** (dir 1 = next farther, wrapping to the
  nearest), not list order, and never returns 0 when `current` != 0.

**Request search (1de5-2097).** dir = controls +21 (so +21 = next farther, +22 alone = next nearer).
`old = lock; lock = 0; first = 0`; loop:
- mode 0: lock = 0, accept (1e2d-1e45). Mode 1/2: `lock = 08a0(first ? lock : old)`; **if first == 0:
  first = lock; lock = 08a0(lock)** (1e48-1eef / 1f65-202a). The first pass steps twice.
- accept test (1ef2-1f52 mode 1, 202d-204d mode 2): accepted if lock == 0, or option **DS:510A == 0**, or lock's
  side (+50) != owner's side and (mode 1 only) not [aircraft (vtable +34 == 6) whose flight block +96 bit 5 is set].
- **lock == old -> not accepted** (1f56-1f62, 2051-205a).
- repeat while not accepted and lock != first (205e-2070). Not accepted after a full cycle -> lock = old (207f-2094).

Result for one request, candidates c1..cn by distance, old = ck (k = 0 for no lock): the new lock is the first
acceptable candidate in the order c(k+2), c(k+3), ..., c(k+1) (mod n), skipping old. **Each request moves the
lock two ranks**, the next-farther candidate c(k+1) is tried last. n = 1 or 2 work in one or two requests; for
n >= 3 (all acceptable) the new lock is exactly c(k+2).

DS:510A is a game option (it costs 2% of the score multiplier at 5c6a:3670, so it is one of the "easy" ones; name a
guess: hostile-only targeting). **With it off, own-side planes are accepted too.** Flight +96 bit 5: meaning unknown.

**Why STERN can go 4 s without a lock.** The AI never locks by itself: only the attack tick asks (+21 = 1 at
167c:0c47, when may-fire, the station accepts the weapon, +1E > 0 and lock != target), and +21 is cleared only at
the start of the attack tick (167c:0ab5) and by the pilot loader (1bbe). While +21 is 1 the station steps two
ranks per frame through **every air object in 20000 units / 60 deg of the nose** (MiG-21 wingmen included when
510A is off; missiles if their info +11 is 1, not checked). The lock reaches the target only if the target's
distance rank has the right parity: from no lock it goes c2, c4, ...; with an even n >= 4 the odd ranks,
**including the nearest (usually the attack's target), are never reached** until the distance order changes.
With n odd the target is reached within n frames. Once lock == target the attack stops asking, the hold check runs
and keeps it while the target stays within +3E / +42. So in a fight with several planes in front of STERN the lock
lands on the player at moments set by how the distance order shuffles: within a frame or two, or not within the
4 s window. (Inference from the code; not measured.) Also, while TH's launch gap (30 s for STERN, TH 2) is
running, the attack makes no request and the lock stays where the last request left it, possibly on a wingman.
Then if lock == target: **4922:10fe(slot, target) != 0** fires (167c:0bfc-0c07): any seeker choice, a decoy
included (guess from the != 0 test), triggers the launch.

**Remake today.** `SCAIGogCombat.cpp` (attack tick, ~l. 335): first tick `station_tracked = g.target` (the lock is
taken at once), next tick `testMissileLock` -> `SCPlane::seekerSelect` -> `SCPlane::SeekerChoose(weapon, target)`
with the missile's `target_range` / `tracking_cone` and launches only if it returns the target. That is GOG's
4922:10fe step; the station lock search (08a0 cycle, radar range/cone, side test, double step) is missing, so the
remake's STERN always has its lock one tick after asking.

**Checked live (2026-12-10, MISN-1A, `scripts/dosbox_x/lock_watch.py`).** STERN's station: range 80000, cone 90,
mode 1; lock 0 three frames before the launch, then lock == target (a MiG at 2573 m) and 4922:10fe non-zero: the
lock came within the frames of one request. A MiG-21's station: range 20000, cone 30 (its WEAP INFO). Ported as
`SCAIBrain::stationTick` with the range / cone from the aircraft's WEAP INFO.

**Proposal (done).**
1. Give `SCPlane` a station lock (`station_lock`, `station_lock_request`) and run a `stationTick()` once per plane
   update after the AI think. With a request: build the candidate list (actors with target_type air, not self,
   0 < d < radar range, angle to the nose <= radar cone; radar range/cone = the plane's INFO values, default
   20000 / 60), sort by distance, and apply the request search above literally (two steps from the old lock, side
   test only if the 510A option is on, reject the old lock, restore the old lock after a full cycle). Without a
   request: drop the lock when it leaves range or cone (4f54:0002).
2. Attack tick: set the request when `station_lock != target` (keep it set until the next attack tick clears it,
   as GOG); fire when `station_lock == target` and `SeekerChoose(...)` returns non-null (decoy included), instead
   of `station_tracked` + `testMissileLock` == target.
3. Decide 510A for the remake (GOG's default option values were not read: check DS:510A in a live MISN-1A).
