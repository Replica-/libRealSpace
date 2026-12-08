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
