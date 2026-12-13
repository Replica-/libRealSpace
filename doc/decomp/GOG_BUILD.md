# strike.asm vs GOG's STRIKE.EXE

`strike.asm` (IDA, input MD5 `31D225FC…`) was made from a different build of STRIKE.EXE than the
one GOG ships (MD5 `E0758932…`), which is the one `run_original.ps1` and the DOSBox-X debugger run.
None of GOG's EXEs (STRIKE, OPTTEST, TOPTTST1, MENU) is the listing's build. Most of the game is
the same code, but the GOG build was recompiled and parts were rewritten: same-source routines
can differ in register use, stack frame size and code generation, the linker placed segments in
a different order, GOG has 133 overlays where the listing's build has 122, and some global variables
sit at different data offsets (the data delta found for a few variables is not safe for all).

Note: `SCCD -g` (the normal way to play) starts OPTTEST.EXE, the campaign front end; our test
scripts patch the loader to start STRIKE.EXE with a mission name instead.

## Files

- `strike_gog_map.tsv`: every routine of `strike.asm` and where it is in GOG's STRIKE.EXE.
- `strike_gog_confirmed.tsv`: pairs confirmed by hand (call stacks in the running game); they
  override the automatic matches.
- `strike_gog_overlays.txt`: GOG's 133 overlays: stub offset in the image, code offset in the file, size.

Map columns:

| column | meaning |
|---|---|
| old_name, old_seg | routine and segment in strike.asm |
| gog_block | Ghidra memory block: `CODE_n` = a main-image segment, `ovrNNN` = overlay NNN |
| gog_image | offset in the loaded main image (runtime address = load segment × 16 + this; the load segment is 02CE under `scripts/dosbox_x`); blank for overlays, which are loaded on demand |
| gog_linear | address in the Ghidra project (image at 10000h, overlay NNN from A0000h upwards) |
| gog_file | offset in GOG's STRIKE.EXE |
| similarity | 1.000 = same instructions; below 0.7 the pairing is doubtful unless `how` is `confirmed` |
| how | which pass found it (below) |

Results (3,449 routines; 561 are overlay stubs, not code, leaving 2,888):

| similarity | routines |
|---|---|
| identical | 1,823 |
| 0.9 – 1.0 | 2,081 (includes identical) |
| 0.7 – 0.9 | 174 |
| below 0.7 (doubtful unless confirmed) | 124 |
| not found | 509 (451 of them under 10 instructions) |

Of the 271 routine names cited in `src/`: 6 confirmed in the running game, 197 at 0.9 or more,
38 at 0.7 – 0.9, 18 below, 12 not found.

Passes, in order: `exact` (identical and unique), `exact-dup`, `similar` (n-gram candidates then
difflib), `sweep` (searched in a linear disassembly of all GOG code, for routines Ghidra didn't
make a function of), `segment` (old segment → GOG block learned from confident pairs; weak pairs
landing elsewhere are dropped), `moved` (large routines compared with every unused function),
`confirmed` (from `strike_gog_confirmed.tsv`), `caller` (a matched routine making the same
number of calls in both builds calls the same routines).

## The AI routines

The AI module is the most changed part. Breakpoints in the running game (MISN-1A, MiG fight,
`scripts/dosbox_x/profile.py break`) give GOG's call chain, in the same order as strike.asm's:

`sub_68D4` (14BB2) → `sub_5E53` (14D01) → `sub_814C` (15216) → `sub_A8AC` (182B8) →
`sub_9D05` (15F9A) → `sub_8D30` (17204) → … → `sub_6977` (14EA7) → `sub_6469` (14D50)

(Ghidra linear addresses; GOG image offset = linear − 10000h.) In GOG, `sub_8D30` is a small
wrapper that reaches the rest of the routine (1724A) through a virtual call, and that method
makes a different set of calls from the old `sub_8D30`. The guidance routines `sub_702A`,
`sub_6F5C`, `sub_6388`, `sub_75A9`, `sub_91DF` have no counterpart found by code, by call graph or
by data references: in GOG this code was rewritten, merged or split, so it has to be read in
GOG's own code (start from 1724A) rather than mapped. `sub_73940` (the AI bank cap, old overlay
228 → GOG overlay 0) and `sub_3314` (missile threat scoring) aren't found either.

## AI weapon firing in GOG's build (read 2026-12-09)

Decompiled with `scripts/decomp/ghidra/DecompileTree.java` and checked in the running game
(`scripts/dosbox_x/attack_watch.py`, MISN-1A fight, about 180 s of game time).

**Attack object** (method at Ghidra 1724A, reached from `sub_8D30` 17204 through a virtual call):
+0Dh plane, +14h weapon flags (800h = gun), +16h timer (24.8 s, starts at 4.0, minus dt each
frame; at 0 or with no target the attack ends, 167c:0061), +12h missiles fired, +13h gun frames
fired, +1Ah time of the last missile, +1Eh count, +20h target. In the fight each MiG runs one
attack object after another, 4 s each, back to back.

**Plane bytes** (matched against the MISN-1A pilot files): +B0h level 0..2 (MiG-21 0, Stern 2;
indexes word table DS:4E5Eh), +B1h FL, +B2h TH, +B3h VB, +B4h CN, +B5h LY, +B6h AG, +B7h AA,
+B8h SM, +B9h AR, +BBh..BDh FL/AG/AA as in the file.

**May it fire** (176FA), by TH (+B2h):

| TH | gun: frames per attack | missile: time since last launch must exceed |
|---|---|---|
| below 5 | 3 | 30 |
| 5 – 9 | 6 | 12 |
| 10 – 13 | 12 | 4 |
| 14 and up | 20 | 2 |

**Gun**: each frame while the budget lasts, the trigger is held if the aim test passes, or a
burst is already going (+13h > 0), or the pilot *fails* an AA roll (1521:08e3: three draws of
0..5 plus 1, passes when AA > roll). So a weak pilot opens fire unaimed: MiG-21 (AA 6) fails
84% of the time, so its 12 frames go out in the first second of every 4 s attack, aimed or not.
Measured: MiG-21 12 gun frames per attack, used up before the timer reaches 2.84; Stern (TH 2)
3 frames per attack.

**Missile**: needs a weapon station (4922:28c4), a lock on this target, and the TH gap above.
Measured: Stern fired 1 missile in each of 2 of its first 3 attacks, about 30 s apart.

**Aim test** (`sub_6977`, 14EA7): target within ±700h (7°) in heading and pitch and inside gun
range. Only if plane +B0h (level) is non-zero does it then turn the plane's nose onto the target
(virtual +40h). MiG-21s (level 0) never get this; Stern (2) does. No skill roll, and no window
scaling with bearing (strike.asm's version scales by cos(bearing/4) and rolls 3d6 against AA).

**Ported** (SCAIBrain::behaviorSelector, attackMayFire, aaRoll, gunSnap): the remake's AI thinks at
25 Hz, so a 12-frame burst lasts 0.48 s instead of about 0.57 s at the original's ~21 fps.

## Pilot level (+B0h) and the tenth ATRB byte (+BAh) (read 2026-12-09)

The pilot file loader `FUN_1bbe_051b` (CODE_13) reads the ATRB chunk only when it is exactly 10
bytes (`[SI+72h] == 0Ah`); any other size gives the defaults TH/CN/VB/LY 8, FL/AG/AA 10, SM/AR 8 and
0, and a profile with no `AI_` form gives all zeros. The pilot record it fills is the attack
watch's plane frame minus 1Ah: byte 0 TH -> +98h (+B2h), CN +9Ah, VB +99h, LY +9Bh, FL +97h,
AG +9Ch, AA +9Dh (+B7h), SM +9Eh, AR +9Fh, byte 9 -> +A0h (+BAh), capped at 3. FL/AG/AA are also
kept at +A1h..+A3h as the base for the difficulty shift.

**+B0h (record +96h) is the pilot level, set from FL** at the end of the loader and again by
`FUN_1bbe_06cc` after the difficulty shift (FL/AG/AA = base >> byte DS:510Fh): FL over 12 gives
2, over 6 gives 1, else 0. MISN-1A: Stern FL 15 -> 2, MiG-21R FL 6 -> 0, as read in the RAM. Over
the campaign's pilots: the "A" aces (FL 14-15) are 2, the plain enemy files (FL 10-12) 1, the "R"
files (FL 5-8) 0 except TWPGOONR and GOGOONR (FL 8, 1); friendlies mostly 2, TEX, GWEN and the
SURF pilots 1. The listing's build (strike.asm) kept FL itself at +B0h (tests against 0Ch / 0Dh).

**+BAh, the tenth byte, is the ejection rule** in the AI kill handler (ovr088:c9f6): 1 always bails
out, 2 never (the 30% roll is still drawn first), anything else bails out on the 30% roll. The
handler's two allocator queries (sub_48B4 against C800h and FFFFh) only choose the low-memory seat.
In the damage routine (ovr089:ca11 032D) a 3 skips the system damage and the kill test: the hit
only throws debris. Data: 1 for Stern, Billy, Gwen, Janet, Lyle, Miguel, Prideaux and Tex; 2 for
the "R" files (but PUNKR and GOGOONR), the A-10s, TU-20s, THE747 and Mendez; 3 for VIXEN only
(MISN-14A), who cannot be shot down.

**Ported**: `RSProf` reads the tenth byte (`AI_ATTR::EJ`) and uses the defaults for any size but
10; `SCAIBrain::pilotLevel` is the FL rule; `SCMissionActors::destroyedBy` and `hasBeenHit` apply
the ejection rule and the 3. Debugger `atrb` prints `ej` and `level`.

**Not ported yet:** GOG indexes level tables at DS:4E55 / 4E58 (bytes) and 4E5E / 4E64 (words) in
13fc, 1499, 1521, 167c, 1797 and 17cd, and branches on level 2 in 1521:00b1 / 0ccd, 1632:035e and
167c:0d37. The remake's AI there follows the listing's build's FL tests (for example aces at FL > 13).

## The level tables (read 2026-12-09)

**Where they come from.** `FUN_a000_068f` (ovr000) opens an `INTL` file and reads its `NUMS` chunk only
when `VERS` is 6; otherwise (and if the file is missing) it stores built-in defaults. The CD's
`INTEL.IFF` is `VERS 2` (a 65-byte NUMS the remake reads as `RSIntel`), so GOG always runs on the
defaults. Confirmed in the original's RAM (MISN-1A fight, DS = load + 6C4Ch, `fight_6c4c.bin`):

| DS | type | level 0 / 1 / 2 |
|---|---|---|
| 4E55 | byte | 8 / 12 / 16 |
| 4E58 | byte | 8 / 10 / 16 |
| 4E5B | byte | 50 / 60 / 70 |
| 4E5E | word | 1000 / 660 / 400 |
| 4E64 | word | 150 / 175 / 250 |

and seven dwords 4E39, 4E3D, 4E41, 4E45, 4E49, 4E4D, 4E51 = 1400, 4000, 45000, 1800, 17700, 5000, 8333
(not indexed by level); the loader also sets byte +1F6 of its argument to 1. The dwords are the
INTEL ranges in `RSIntel`'s order (gun, medium, far, close, long, ground, unknown). Against the CD's
INTEL.IFF that the remake reads, two differ: gun 1400 (CD 1800) and the last, a height limit for two
1797 behaviours, 8333 (CD 25000). 4E5B is written by the loader only, never read.

**Ported (2026-12-09):** the seven ranges as GOG's built-in values (`SCMission`, when INTEL is not
VERS 6); `SCAIBrain::levelFloor` / `levelTurnSpeed`; missile reaction by level while busy (1521:0092);
the evasion's low test, level-2 dive and speed 300, beam keeping the missile's height (1521:0b05,
1499:011c); the 140 deg target cutoff below level 2 (1632:035e); no missile beyond 2800 ft for a
level-2 shooter (167c:0d22, attack object +0Dh is the shooter: `attack_watch.py`); the formation
slot floor (17cd:108f); the pursuit speed (167c:0791: target within 30 deg -> its speed + 100, the
speed itself inside 700 ft unless level 0; else 4E64). Checked against the original: the table values
and ranges (RAM); the behaviours from the listing only. **Not ported:** the jink (167c:01ae), the
attack refusal (167c:0987) and the 1797 behaviour weights (no matching remake behaviours), and the
stick authority (needs GOG's 13fc stick controller in place of `SCPilot`'s PID loops).

**Watched in the running original** (`scripts/dosbox_x/level_watch.py`, MISN-1A fight, 90 s,
`out/dosbox_x/level_watch.tsv`): MiG-21R (level 0) pursuit demand = target speed + 100 both far
(13 800 ft: 364 -> 464) and inside 700 ft (622 ft: 222 -> 322); Stern (level 2) inside 700 ft demands
the target's speed (373 ft: 356, 356 ft: 352); Stern's missile window passes inside 2800 ft (747, 845
ft). As ported. Not seen in that run: the refusal beyond 2800 ft, the off-nose speed (pursuit ran with
the target within 15 deg), evasion (no missile fired).

**Units (settled 2026-12-09):** positions are metres and speeds m/s in both builds. In the original
the player moved 914 units per 60 frames of 0.0391 s = 390 units/s at height 9900, and its HUD showed
about 800 kt, Mach 1.34, 32 500 ft (`out/dosbox_x/hud_speed.png`): 9900 m = 32 500 ft, 390 m/s =
760 kt. DS:4E83 (|velocity| >> 8) is the same m/s. The remake's |v| is m/s too (201 m/s shows as 391
kt). So the level speeds 150/175/250, the +100 and the evasion's 300 are m/s and need no conversion.
The original's fight speeds (350-480) were higher than the remake's (70-330) because its script flies
the player at full throttle (390 m/s) and the MiGs chase at its speed + 100.

Uses (decoded 2026-12-09): 4E5E is a minimum height above ground in feet
(height = DS:4E91): missile evasion stays level under 3x it (1521:0bbe); jinks dive only above it
(167c:01ae); no attack on a lower target under it (167c:0987); 1797 behaviour weights (019f, 029d,
031d at 2x); formation slot height floor when leader + offset < 500 (17cd:108f). 4E64 is the speed
demand while jinking or with the target 30 deg or more off the nose (167c:0200, 06b9, 07e4; inside
30 deg: target speed, +100 for level 0 or inside 700 ft). Level 2: still evades a missile while busy
(level 1 only drops decoys, level 0 nothing; 1521:00b1); dives -45 deg at idle from a close missile
instead of beaming (1521:0ccd); considers air targets past 140 deg off the nose (1632:035e); gets no
missile window beyond 2800 ft (167c:0d37).

**4E55 / 4E58: stick authority.** `13fc:031c` is a fuzzy stick controller with hysteresis (states 1..6
kept at plane +F8h / +F9h / +FAh, `FUN_13fc_025f`): `13fc:055e` works on the pitch error 4E89 - 4E87
(bands 15, 3, 0, -4, -16) and, while flag DS:4EA1 is set, takes the pitch stick (+32h) as 4E55[level]
in states 1-4 and 0 in states 5-6 (with the flag clear, a jump table at 13fc:066c picks small fixed
values; not yet decoded); `13fc:0674` works on the bank error 4E8D - 4E8B (bands 30, 10, 0, -11, -31)
and takes the roll stick (+34h) as -/+4E58[level] (states 1 / 2, else -2, +2, 0). Control +32h is the
pitch stick (the alpha command 5401:0812 reads it, checked live) and +34h the roll stick (the roll
command 5401:0be2 reads it). So a rookie pulls at most 8 of 16, an ace the full 16. No counterpart
found in strike.asm; the remake's `SCPilot` steers with PID loops instead.

**How GOG's AI steers (read 2026-12-09, code only).** GOG's per-plane AI tick (1499:0222, the routine the
call stacks pair with sub_68D4) starts with `13fc:002b`, which resets the steering targets from the
plane's state, runs the behaviours (1499:0371 onwards), and ends with `13fc:031c` when the plane flies
on its forces (flight block +6Dh = FFh, old +68h). The behaviours do not move the stick themselves as
strike.asm's do (sub_702A and friends, ported in `SCPilot`): they write a wanted direction DS:4E6B/6F/73
against the current one 4E77/7B/7F (1499:0866, 1521:0b96, ...), a wanted speed 4E85 (167c), or set
4E89 / 4E8D directly (ovr003). `13fc:031c` then: `13fc:0217` turns the two directions into an angle
4E8F (0499:0019) and a target 4E89 (511e:045a) when no target is pending; with 4E8F set, `13fc:0373`
classes it in bands (> 30, > 5, >= 0, > -6, > -31, else: states 2, 4, 6, 5, 3, 1), filters the state
through the hysteresis table `13fc:025f` (state kept at plane +FAh), then states 1-2 (large angle) run
`13fc:043e`, a banked turn: bank target 4E8D = 50 when the pitch error 4E89 - 4E87 > 30, 140 when it
is under -30 and |bank| 4E8B > 90, else the level byte DS:4E5B[level], negated when 4E8F < 0; `0674`
on it; then pitch stick (+32h) = 4E55[level] when DS:4EA1 is set or the remaining bank error is under
15. States 3-4 run `055e` and, unless the state at +F9h is 1 or 2, `04eb` (bank target 25, signed,
pitch stick 2); states 5-6 run `055e` (which sets the bank target to 0 or 180). With no 4E8F, `055e`
holds the pitch 4E87 -> 4E89 and `0674` the bank 4E8B -> 4E8D; `0740` holds the speed 4E85. Hysteresis `13fc:025f(state, band)`: states 0, 5, 6 take the new band; 1 keeps
itself for bands 0, 1, 3 and goes to 3 for band 5; 2 keeps itself for 2 and 4 and goes to 4 for 6; 3 keeps
itself for 3 and 5; 4 keeps itself for 4 and 6.

**The controller, ported (2026-12-09).** Read in full with `dis_gog.py` (Ghidra left the jump tables
undecoded; `out/ghidra/ctrl13fc.c` is the decompiler's partial view). Besides the above:
- 13fc:0432 (0373's table): states 1-2 -> 043e, 3-4 -> 055e then 04eb unless the pitch state (+F9h) is 1 or 2,
  5-6 -> 055e.
- 055e, the pitch hold: bands 15 / 3 / -4 / -16 on 4E89 - 4E87; bank target 180 in state 1, else 0; pitch stick
  (table 13fc:066c) 4E55[level] in states 1-2, -6 in 3, +6 in 4, 0 in 5-6; written once |bank error| < 15
  (or with 4EA1 set, which then also gives 4E55 in states 1-4).
- 0674, the bank hold: bands 30 / 10 / -11 / -31 on wrap(4E8D - 4E8B); roll stick (+34h) -4E58 / +4E58 / -2 /
  +2 in states 1-4, 0 in 5-6.
- 04eb: bank target 25 signed to the turn; once within 15: rudder (+36h) +-16 and pitch stick 2.
- 0740, the speed hold: bands 200 / 20 / -21 / -70 on 4E85 - 4E83 (m/s); throttle byte +31h (table 13fc:07f7)
  10 in states 2 and 4, 1 in 3, 1 plus the speed brake (+28h) in 1, 5 in 5-6.
- 1499:0019: the turn angle is the difference of the two vectors' horizontal headings, whole degrees.
- 002b resets the stick, the targets (to the current state) and 4EA1 every tick.
`SCPilot::gogSteer` replaces the listing's sub_702A decision (`combatDecision`, kept) for every direction the
behaviours steer to; `gogSpeedHold` replaces the bang-bang throttle when a behaviour asks for a speed (notch x
10 %). 4EA1 is `gog_pull` (set by the ported climb-out, slow recovery and missile evasion). Ported 2026-12-11: the rudder
(04eb: +36h = -16 / +16 into the turn once the bank is within 15 of 25, zeroed by 002b every tick; the AI's control
event now carries it, +-10 full) and the speed brake (0740 state 1 writes +28h = !(flight +96h bit 0); +28h is a
toggle the flight model applies, 5401:2a3b, and 002b writes it = bit 0 every tick, so the brake is out exactly while
the speed hold is in state 1; `SCPilot::gog_brake`, the plane's spoilers).
The behaviours themselves are still the listing's (`SCAIBrain`, `SCAIManeuvers`): 3b's other half.

Measured (debugger `blog MIG-21R`, MISN-1A, MiGs placed in flight after the autopilot): MiG#5 and #6 (level 0)
roll to 52 / -58 deg by 0.8 s, hold 55-62 / -58 deg while the nose rises to 16 / 28 deg (the controller's pull
4E55 = 8 once the 50 deg bank is reached), then roll into the pursuit at about 3.6 s. The original: 54 / -52 deg
in 0.6 s, the bank held, the nose rising 4-10 deg, pursuit at 4.0 / 4.7 s. So the "pause after appearing" the
remake had calibrated (0.6 s of steering, then neutral controls until 4 s) was this controller's banked turn; the
pause is removed. MiG#7 differs (the original's held -14 deg; the remake's rolls past 90 toward the 140 bank of a
target well below). In the MISN-1A fight nobody is hit now, as in the original (before: STERN killed two or three
MiGs); MISN-2A: the hands-off player is shot down after a missile hit about 95 s after the autopilot (original
46 s, one missile and three gun hits; one run each).

## World objects, start positions and radar range (read 2026-12-09)

**Where they live.** One data segment, DS = load segment + 6C4Ch (Ghidra 7C4C; Ghidra's 812D is the
same memory 4E10h higher). Objects are DS near pointers: +0 vtable word, +2 next object in a list,
position int32 24.8 at +12h (x east), +16h (y north), +1Ah (z up); the remake shows them as
(x, z, -y), in the same units. The player object is DS:[5092h] (Ghidra DAT_812d_0282). In MISN-1A
the vtables are 25F6h aircraft, 23C6h ground objects, 2A3Ch the Strike base, 2B54h the runway.
The game links objects in lists (header +0Bh first, +0Dh last, appended by sub_22C23) that it
rebuilds every frame, so a debugger stop often lands mid-rebuild; `scripts/dosbox_x/objects.py`
scans DS by vtable instead. Only objects near the player are loaded: at the start of MISN-1A the
base's 8 objects, the player and Stern; the MiGs exist only once their scene activates.

**Start positions match.** MISN-1A, 2A and 8A at mission start: every object the original has
(player, wingman, base, runway, base buildings) is where the remake puts it, to the unit. The
MiG-21s of MISN-1A (placement 1, relative to the player) spawn at player + c0 x right + c1 x
forward + c2 x up from the player's matrix (sub_51EDC, 0.995 similar in GOG): read in the running
game after the second autopilot, the three MiGs sat at the remake's spawn offsets to within the
few seconds they had flown ((2696, 7354) predicted, (2361, 6969) read 6 s later, and so on). The
remake's placeRelativeToPlayer gives the same offsets after the same autopilot jump.
(campaign_check teleports the player with yaw 0, and the debugger's `takeoff` leaves the AI
flying the player unless `noai` follows: both give other headings, so other spawn points.)

**One difference, not ported:** ground parts placed relative to an area keep the area's altitude in
the original (MISN-1A runway 2580, MISN-2A base buildings 1845); sub_51EDC does not snap them to
the terrain. The remake raises a part to its terrain height when below it, which there is 5
higher (2585, 1850). Lowering them would put them 5 under the remake's terrain, so this needs a
look at the remake's terrain height at the bases first.

**Air radar range matches.** The radar object is DS:C68Eh in MISN-1A (+1Dh maximum nm, +1Fh
current nm, +21h working range, sub_1CF64, identical in both builds): 80, 80 and 296320 = 80 x
1852 x 2 before any range key, what SCCockpit::radarRange() gives.

Tools: `objects.py` (list objects live or from a `dump_ds.py` dump), `track.py` (follow objects
over time). Stopping the game every second or so while it loads overlays makes it fail with
"Runtime overlay error": wait about a minute after `start.py`, or poll no faster than every 5 s.
The remake debugger's autotest `objects` and `areas` commands print the remake's side.

## Autopilot fly-by and its whoosh (read 2026-12-09)

- The whoosh test is 67d1:0429 (strike.asm sub_59B10), called from 67d1:06b9 only when the frame counter & 3 is
  0. It returns code 1 when the line of sight turns more than 80° (50h) over a second, code 2 for 30–80°.
- 06b9 plays slot 0Bh with "distance" code × 2EEh (750 or 1500). The digitized player (6865:0139) only uses that to
  choose a take; its table (DS:D4F2) flags clips 16 and 17 as far (above 1000) and clip 18 as near, all at full
  volume. The AdLib player turns it into volume 25 or 5.
- On A, the AUTOPILT camera sequence runs over the flight while it keeps flying, then the jump happens. The camera
  starts 15 to the side, about 50 ahead and 5 above the jet, keeps its altitude, and moves at 256/384 = 2/3 of
  the jet's speed (COMP opcode 17h computes `(v << 8) / d`).
- MISN-1A after a 40 s hand-flown climb: STERN flies about 100 abeam and 50 ahead of the player, passes the
  camera at about 85, and the whoosh plays (code 2).
- Where that comes from (read 2026-12-09): sub_7A054 (GOG ovr006 a64b:025c) lines the flight up twice with
  sub_79DA0 (a64b:0000; lateral 100 = 64h x matrix row 0, back -50 = FFCEh x row 1, both doubled when its last
  argument is set). Before the fly-by (a64b:049c-0651, argument 0): the leader (flight list[0]) is raised to 2000 m
  above the ground, turned level toward the nav point and given 350 m/s (15E00h); every other member gets 100 m
  right / 50 m back per slot. After the jump (a64b:091d, argument 1): 200 / 100 m.
- Live (`slot_track.py 4 8 0.4 9F24 90C0`, `out/dosbox_x/slot_flyby.log`): from A (frame 1423) to the jump (about
  frame 1510, 3.4 s) STERN holds 50-52 m ahead, 101 m to the side, 2-4 m up; after the jump 101 / 199.
- Outside the autopilot STERN holds about 348 m abeam (`slot_orig2.log`), the PROG slot's 350; his height and
  distance ahead swing with the hands-off player's climb oscillation.
- Ported (`SCStrike::autopilotLineUp`, called when the fly-by starts; `holdAutopilotLineUp` keeps the wingmen at
  their line-up offset through the fly-by, since the remake's formation AI would otherwise fly STERN straight back
  across the player to his PROG slot). Remake now: STERN 54 / 95 / 1 through the fly-by, and the whoosh plays with
  STERN passing the camera at 83 m. Its first trigger reads a 119 deg turn (code 1, the original's was code 2).
  The test is the original's (aircraft position + its velocity method +4Ch against a still camera, GOG 67d1:0429),
  but it runs every 4th frame at 60 Hz here against every 4th of the original's ~25 Hz frames, so it samples the
  pass at other moments. Left as is.
- Tools: scripts/dosbox_x/whoosh_watch.py and flyby_track.py. A second instance runs alongside the first with
  DBX_PORT, DBX_CMD_PORT and DBX_WORK.

## The player's hit shake (measured 2026-12-13, MISN-4A)

- The aircraft hit handler (ovr089, listing sub_9D910 loc_9DBE0) sets the player-hit byte DS:1655 (listing
  byte_6E4CF) when the player is hit by anything but the terrain. GOG's plane update (Ghidra 488d:0368, listing seg087
  loc_3E115, the same code), after the motion step (3772:06df, sub_3D31D), for the player: while the byte is set the
  timer at object +68h is set to 1.0 (100h, mode byte +6Ch = 0); it counts down by the frame step (4b0f:004e), and
  while it is above 0 the frame at +2Ch turns by angle = sign x timer (8.8 degrees) with 611E:25E8 (pitch 1FE6, then
  orthonormalise keeping the right row, 2714, when |angle| > 38h) and 611E:2692 (yaw about the up row 23EB, then
  orthonormalise keeping the up row, 281A, when |angle| > 38h). The sign is the word +6Dh, +-1 (read live: -1 before
  the first hit), negated after each step. The byte is cleared by the cockpit (sub_15B67) as it starts the red flash.
- The frame is 8.8 integers and every product floors, so the alternate turns do not cancel. Read live
  (`player_hits.py misn4a_su27 ... PH_RAW=1`): after one missile hit the up row went from (0, 0, 256) to (-1, 22, 255),
  5 deg nose down, and the hands-off jet's climb from +9.8 to -19 m/s for good. The orthonormalise also gives an
  autopilot jump's short nose its full length back (256).
- Ported: `SCJetpPlane::hitShake` on the 8.8 frame (`SCMissFixed::Matrix::pitchOrtho`, `yawOrtho`).
- Logging breakpoints at 488d:0389 / 0446 (`shake_log.py`) fire only now and then (block starts), not every frame.

## Gun rounds: the TRCR think and move (read 2026-12-13, MISN-4B)

A gun round (vtable 3032h) thinks at 58D5:0F6A: life timer +3Ch -= DS:322F (ends below 0); scatter +40h (1/256 m)
+= dynamics +6Eh = (end - start jitter) x step / life; velocity (58D5:0E4C) += (0, 0, DS:2D8F = -2508) x step, then
+= floor(v x -7/256) per axis once a frame. It moves at 58D5:1116: position += v x DS:3235 + random(2s) - s per
axis, distance flown +38h += the step's length. Start (as before): nose x (TRCR muzzle +- speed jitter) plus the
shooter's velocity. 20 mm: 900 +- 40 m/s, scatter 0.2 -> 1.0 m, life 2.0 s; the rounds stop at about 1650 m. Ported
in `GunSimulatedObject::ComputeTrajectory` (drag at 22.5 original frames a game second). `round_dump.py`.

## The attitude step: GOG's fixed-point rotation (read and measured 2026-12-14, MISN-5B)

The pitch servo (52e0:0bb0, listing sub_4791E) is the remake's law: q' = q x [flight +12h] / 100 (0.2 for the
MiG-21 and the F-16), target rate +-2 sqrt(q' |err|) clamped to err x DS:322B (the frame rate), acceleration
(target - rate) x DS:322B clamped to 3 q', rate (+04h pitch, +0Ch yaw) += acceleration x DS:322F (the frame time;
DS:3235, the position step, is the same value). Read live (`servo_all.py`): a MiG-21 pulling holds 28-31 deg/s.

The rate turns the object once a frame (4000:7eb5 .. 8014): angles = rates x DS:322F into the object's +30h method
(4741:01dd -> 611e:1fad), which turns the rows +2Ch span / nose / up (24.8 integers, east-north-up) about the span
(611e:1fe6, pitch), the nose (21ee, roll) and the up axis (23eb, yaw), in that order. Each turn: c, s from a byte
table of floor(256 cos) in quarter degrees (load+67B7h, 6415:004f / 0093, angle >> 6, so a negative angle rounds
away from zero; cos is 255 for any angle from 0.25 to 5.25 deg), a' = c a + s b, b' = c b - s a with every product
floored (imul + shrd 8); skipped under 0x38 (0.22 deg). After a turn the other two rows are rebuilt by cross
products (611e:0230, floored) from the kept one (pitch keeps the span: 2714; roll the nose: 2795; yaw the up row:
281a) and all three normalised (0aec: v x 256 / |v|, truncated).

At about 1 deg a frame the floors eat a large part of the turn, more or less with the attitude (the floor of s x up
runs toward -inf on each world axis): the MISN-5B MiG-21 at 28 deg/s (1.2 deg a frame) turned its nose 0.2-1.1 deg
a frame, on average 51% of the angle asked (`rot_test`: the rows before and after the +30h call, 259 frames). So
its alpha builds slowly, it pulls 6-7.7 g instead of the 9 its command asks and keeps its speed. Ported for AI planes
in `SCJetpPlane::gogRotate` (the remake's ticks summed into one step per original frame, 1 / 24.75 real s); the
player keeps the float rotation (at 24.75 Hz the step would show on screen). Not ported: the second half of the
step, which turns the pitch and yaw rates by the roll angle (4000:7f2b .. 800d).

## Who hits whom: the MISN-1A fight (measured 2026-12-09)

- Every hit on an aircraft (gun round, missile, ram, terrain) goes through the aircraft hit handler, overlay ovr089
  (listing sub_9D910; the listing's sub_6C2F0 is its stub entry, held in the aircraft vtable). Calls go far to the
  stub in the main image (image 6B450, entry +20h: live load + 6B45h : 0020), which does not move, so a code
  breakpoint there sees every hit, loaded or not. The kill handler ovr088 (sub_9D770) has its stub at 6B420.
  Arguments at the stub: far object, then the hit object's DS pointer (the player is DS:A63E), the partner's DS
  pointer, a dword. Checked by diving the player into the ground: the breakpoint fires with the player and the
  terrain object.
- `scripts/dosbox_x/hit_watch.py [--fly] SECONDS OUT.tsv` logs both. MISN-1A with the usual inputs
  (`misn1a_combat.py`: full throttle, climb, two autopilots, then hands off): **no aircraft was hit in any of three
  runs** (240, 240 and 150 s of the fight). Objects (DS): 9F24 STERN, 90C0 the C-130 (level at 5100 m), 87F4 /
  8B50 / 8CBA the MiG-21Rs, A63E the player.
- What happens instead (`track.py`, `out/dosbox_x/track_fight.log`): the MiGs come in from 8-11 km; one (87F4)
  sits 1-4 km behind the player for the whole 100+ s and fires a 12-frame burst, never hitting. STERN leaves the
  formation, closes to about 1 km on 87F4 for about 8 s, carries missiles armed (attack flags 0003) through one
  4 s window without launching, fires two 3-frame gun bursts (`attack_watch.py`, `out/dosbox_x/attack2.tsv`), then
  loses the MiGs and falls 30 km behind.
- The remake, same inputs (debugger `leth3.txt`: `takeoff`, two `autopilot`, `throttle 100`): MiG#7 also sits about
  1 km behind the player without a hit, but STERN closes to under 400 m, fires 24-33 gun frames, hits 3-4 times and
  launches a Sidewinder: two or three MiGs dead within about 100 s in both runs.
- The gun hit test itself is the original's (part test, `GunSimulatedObject::partTest`); the difference is how
  close STERN gets and stays. That is GOG's steering by targets (GAPS item 3b), not the weapons.
- `hit_watch.py` must run to the caller's return point after each stop: once the overlay is in, the manager runs
  the stub entry again for the same call (a first version logged one hit 280 times and froze the game).

**MISN-2A, same inputs** (`out/dosbox_x/hits_2a.log`; remake `sam2a.txt`, same as above with four autopilots):
- Original: an aircraft (DS:9F06) flies into the ground at frame 2059. The player (DS:A68C) is hit at frames 2545,
  2585 (partner vtable 2842, last argument 1), 2586 and 2638 (vtable 2E66, argument 0), and is killed at 2638,
  about 46 s after the first autopilot. Later hits land on the wreck. 2E66 is the gun round (the listing's TRCR
  vtable 31A6h, same layout); 2842, with argument 1 (a blast), is probably the enemy's missile.
- Remake: TWPGOON#12 and TWPGOONR#13 attack. TWPGOONR fires one missile at the player, which misses, then
  TWPGOON#12's 6-frame burst hits the left wing four times (19 each) and the player is down 50-60 s after the
  first autopilot.
- So the time to be shot down and the number of hits agree; one missile hit (original) against one miss (remake),
  too few to compare missile hit rates.

## SA-2 sites and the original's integer missile steering (MISN-8A, measured 2026-12-10)

**Getting there.** The autopilot route of MISN-8A passes 9 km or more from every SA-2 site (range 6 km), so a
hands-off flight draws no launch in either game. Both games were given the same run: full throttle from the
runway (no pull), gear up at 25 s, then the player put 12 km west of STASAMLN#45 (56400, -29100), 1000 m above it,
still heading east. Remake: autotest `samrun 12000 1000` (`samrun8a.txt`). Original: the player object's position
(DS:[5092h] +12h) written live (`place.py`); the jet flies on from there. The north coordinate keeps its old low
word (-29100 reads back as -28928), harmless here. The terrain area's ground objects (SA-2 sites, 40 mm guns) are
loaded by the original only near the player: right after the move, the SWPN objects (vtable 28CEh) of #45 and #46
are in DS, at the remake's positions (#45's height 2100 in the original, 1492.5 in the remake).

**What happens.** Original: #46 and #45 fire four SA-2s (missile objects vtable 2842h, +55h the player) in the
first 40 s; none hits (hit stub never stops; closest passes 945, 994, 1085 and 1970 m). Remake before the fix:
the first SA-2 of #46 bursts 41 m from the player after 15 s and kills it (43 damage, cockpit).

**Why the original's SA-2 misses.** The launch and the first 10 s match (speed 268 m/s at 10 s in both). Then
the original's missile stops closing: its velocity swings round onto the world east axis, up and north
components exactly 0 (`(385 0 -2)`, `(492 0 0)` m/s), level at 2194 m while the player is 460 m above and 625 m
to the side. Its target and seeker flag stay set (GOG dynamics record: listing offsets + 3, so +38h target, +3Ch
seeker, +24h turn rate 12.0, +28h top speed 686, +2Ch acceleration 49), and the steering (sub_42738, GOG
4EBE:0304) runs every frame with a sane aim point (lead 1 s, the player's velocity, read at the return point
4EBE:03E7). The cause is the arithmetic: the missile's orientation is a 3x3 matrix of **8.8 integers** (DS:5542
while steering; row 0 right, 1 nose, 2 up), loaded from the object every frame and stored back. Roll, pitch,
cross products and transforms floor every 8.8 product, the normalise truncates, cos of half a degree is 255/256.
The turn per frame (turn rate x frame step: 12 x 11 / 256 = 0.52 deg) is of the size of that rounding, so the nose
drifts onto a world axis and holds there. The routines, from GOG's code: roll 611E:21EE and pitch 611E:1FE6 (the
listing's sub_570C5 / sub_56EC3, 0.94 similar: both skip angles under 38h), orthonormalise keeping the nose
611E:2795 (sub_57660) or the right row 611E:2714 (sub_575DF), cross product 611E:0230, normalise 611E:0AEC
(scale up to 1000h, then (c << 8) / length, idiv), length 611E:007D with the root 6415:0304 (floor(sqrt(x << 8))),
to the body / world 6415:076E / 082E (64-bit sums, >> 8), cos / sin 60B1:0055 / 008C (SCTrig's cos88 / sin88).

**Ported** as `SCMissFixed.h`, used by every MISS missile (air-to-air and SAM, as in the original) while it boosts
or has a target. It steps at the original's frame step, 11/256 s (the GOG build ran at 10 - 12 in this run): at
the engine's 60 Hz the turn limit (12 x 4 / 256) would fall under the 38h dead zone and the missile would never
turn. `SC_MISS_FLOAT=1` brings back the engine's earlier MISS update (float vectors) for comparison. Same run after the port:
no SA-2 hits the player in 60 s (closest 418 m), the speed build-up is the original's (176 / 263 / 318 m/s at 5 /
10 / 15 s against 169 / 268 / 325); the remake's missile still climbs a little more (2392 m at 20 s against the
original's 2194). A second run, head-on (player 6 km west of #45 at 2400 m, `samrun 6000 908`, `run8a.py 0
50400 2400 -29100`): original three SA-2s, closest 829, 927 and 4201 m, the first flying level at its launch
height under the player; remake with the port 855, 892 and 1199 m; remake with the earlier float update
(`SC_MISS_FLOAT=1`) the second missile bursts at 42 m and kills. Tools: `scripts/dosbox_x/sam8a/` (`run8a.py`, `place.py`, `misstrack.py`, `aimtrace.py`,
`rottrace.py`); `samrun` in the debugger autotest.

## Regenerating

Needs Ghidra 12 (`C:\development\tools\ghidra`), Java, Python with capstone.

```
python -I scripts/decomp/fbov.py out/dosbox_x/game/STRIKE.EXE > out/ghidra/overlays.txt
analyzeHeadless out/ghidra strike_gog -import STRIKE.EXE -overwrite -scriptPath scripts/decomp/ghidra
    -postScript StrikeOverlays.java out/ghidra/overlays.txt STRIKE.EXE out/ghidra
python -I scripts/decomp/match_builds.py doc/decomp/strike.asm out/ghidra/functions.txt
    out/ghidra/build_map.tsv STRIKE.EXE out/ghidra/overlays.txt doc/decomp/strike_gog_confirmed.tsv
```

`StrikeOverlays.java` adds each overlay as a memory block (overlay file offsets count from the
end of the 16-byte FBOV header), disassembles from its stub entries and writes `functions.txt`,
`blocks.txt` and a full text listing `strike_gog.txt` (40 MB, not kept in git). The Ghidra
project `out/ghidra/strike_gog` can be opened in the Ghidra GUI.
