# strike.asm vs GOG's STRIKE.EXE

`strike.asm` (IDA, input MD5 `31D225FC…`) was made from a different build of STRIKE.EXE than the
one GOG ships (MD5 `E0758932…`), which is the one `run_original.ps1` and the DOSBox-X debugger run.
None of GOG's EXEs (STRIKE, OPTTEST, TOPTTST1, MENU) is the listing's build. Most of the game is
the same code, but the GOG build was recompiled and parts were rewritten: same-source routines
can differ in register use, stack frame size and code generation, the linker placed segments in
a different order, GOG has 133 overlays where the old build has 122, and some global variables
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
25 Hz, so a 12-frame burst lasts 0.48 s instead of about 0.57 s at the original's ~21 fps. The
source of +B0h is not found; the remake takes it from the side (enemy 0, others 2), which matches
MISN-1A only. The ATRB chunk has a tenth byte (Stern 1, MiG-21 2) that lands at plane +BAh; the
remake doesn't read it yet.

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
- The remake gives STERN the PROG slot (350, 350, 100), about 500 away, so its fly-by camera never comes within the
  200 that the whoosh needs. Not fixed yet.
- Tools: scripts/dosbox_x/whoosh_watch.py and flyby_track.py. A second instance runs alongside the first with
  DBX_PORT, DBX_CMD_PORT and DBX_WORK.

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
