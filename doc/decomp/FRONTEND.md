# Front end, cutscenes, UI and sound: original vs remake (2026-12-16)

Every screen reached from the start of the game up to the first take-off was compared with the original running
(GOG CD edition, DOSBox 0.74 as GOG ships it, 25000 cycles, Sound Blaster 16 + OPL music), at 1:1 pixels and with
the sound. Also compared: the training, object-viewer and load screens, and the Tactical Operations entry.
Not reached yet: the campaign cutscenes that play between missions, the death cutscene, credits, the
mission-report and newspaper screens (see "Not compared").

## How it is run

* Original: `scripts/run_original.ps1 -Sound -Command "SCCD.EXE"` (the GOG start: CD movie, then the game choice
  menu) or `-Command "SCCD.EXE -g"` (straight to the Strike Commander front end). New script commands: `move`,
  `click`, `type`, `skip`, `wav`; `-Extra FILE` puts a saved game in the work copy. Screenshots are DOSBox's own
  320x200 captures, the video/sound DOSBox's AVI/WAV captures (taken from its mixer; SDL plays to NUL).
* Remake: `frontend_check.exe SCRIPT OUTDIR --realtime --video [--sc]` (new, `src/executables/frontend_check`): the
  real neosc start (or the SC front end with `--sc`) in a hidden 1280x960 window, the same script, shots read back
  at 4 x 4.8 pixels per game pixel, the whole mix recorded through SDL_mixer's post-mix hook, the picture to ffmpeg.
  Keys are injected into `EventManager` (`injectKey`), the cursor and buttons into the engine directly.
* `bash scripts/frontend/run_pair.sh NAME SCRIPT` runs both at once (`START=sc` for the SC front end) and
  `scripts/frontend/compare.py` writes `out/frontend/cmp_NAME_pairs.png` (original left, remake right, % of pixels
  differing) and `cmp_NAME_sbs.mp4` (side by side, original's sound left ear, remake's right ear).
* The remake ran with AdLib music (`midi_music = 0`), as the original's install is set up (OPL).

Scripts used: `out/frontend/{start,intro,ng2,ng3,hub,tent,conv1,fly1,train,objs,load,to}.txt`.

## Fixed here

| What | Original | Remake before |
|---|---|---|
| Registration: ENTER moves to the next empty field (surname, first name, callsign) | yes | stayed in the surname field (all text went there) — `SCRegister::checkKeyboard` tested the fields in the wrong order |
| Game-flow hover caption ("Transport to Strike Base", "Fly Mission", "Enter tent") | centred on its width, top row y 177, glyph advance only | 3 px extra per letter, 5 px lower, centred by 8 px per character |
| Mouse cursor | arrow tip on the point, visor centred (-5..+5) | both drawn 4 px up-left (arrow 4 px off, visor 1 px) |

## Differences found (not fixed)

### Start (SCCD.EXE: CD movie, game choice menu)
* THEFLIC.FLX decodes identically (sampled frames 0.0-0.3 % different), but the remake plays it in **66 s**, the
  original in **~78 s** (same at 90000 cycles, so not the emulated CPU): the remake's 78.8 ms per frame
  (`SCFlicPlayer` FRAME_MS, from MENU.EXE's 475 units) is ~18 % short; ~93 ms measured.
* Idle on the choice menu before the movie replays: original **~68 s**, remake **20 s** (`TOGameSelectMenu::IDLE_MS`).
* One palette-change frame: the original shows one frame drawn with the old palette (beacon close-up at ~14 s),
  the remake never does.
* The remake shows the arrow cursor in the middle of the menu at once; the original shows none until the mouse moves.
* ESC during the movie: the original skips it; the remake opens its options menu (Space/Enter still skip). Same for
  every cutscene: ESC = options menu (SKIP SCENE inside), not skip.
* Sound: menu tune 23 is **~17 dB quieter** in the remake (-34 vs -17 dBFS); in the movie the remake drops to
  -35 dBFS in stretches where the original stays at -15 (the movie's music under the digitised sound).

### Strike Commander intro (SCCD.EXE -g)
* Same shots, art and order, but the remake plays it in **~97 s**, the original in **~120 s** (also at 90000
  cycles): from 37 s on the remake runs a steady **1.28x** fast. The remake's midgames are hand-written scripts
  (`assets/MID_*.IFF`, frame rates per shot), the original builds them in code.
* The remake prints subtitles under the pictures ("Dammit! You take him out or I will", ...); the original's CD intro
  shows none.

### Main menu
* Without saved games the original greys out CONTINUE GAME and LOAD GAME; the remake shows both active.
* With a saved game (TEST.SAV) the original still greys out CONTINUE GAME (it wants another file), the remake
  enables it.

### Registration screen
* Picture identical (0 %). The typed text: original as typed (lower case), dark blue ink, the licence's own font;
  remake capitalises the first letter and draws in black with another font.
* The original fades to black before it; the remake shows it at once.

### Game flow, first screens
* Base exterior, "Transport to Strike Base", runway, Hercules flight, F-16 hub ("Fly Mission", "Enter tent"),
  tent, loadout: pictures identical (0-3 %; the rest was the caption and the cursor, fixed).
* Route map (Europe to Mauritania): the original animates it for **~9.5 s** (the red route drawn in steps, the
  map panning); the remake shows the finished map for **~0.5 s**.
* Zone edges: the original takes "Fly Mission" at (150,10) and "Enter tent" at (110,150), the remake does not
  (2 of 160 grid points); everything else agrees.
* Tent: the original shows the visor over Stern, the woman on the cot and the objects lower right (about 15 of 160
  grid points); the remake shows the arrow there (clicks still work).

### Conversations (Stern in the tent, the briefing)
* Text, faces, backgrounds identical (1-2 % = lips). The remake falls behind by ~4 s over 52 s (~8 %) in the tent
  conversation, ~1.5 s in the briefing.
* Speech level matches (-18.0 vs -18.7 dBFS); the remake's speech has less treble (resampled with filtering; the
  original's 11 kHz VOCs are played raw).
* Background music ~**13 dB quieter** in the remake (-24 vs -37 dBFS) while speech matches: the AdLib music
  (Nuked OPL3, `OplDevice::render`) is mixed far below the original's OPL level.

### Training mission menu
* The original has a **GAUNTLET** button; the remake has only SEARCH AND DESTROY, DOGFIGHT, CANCEL.

### Object viewer
* The remake leaves the name box empty (original: "F-16"), draws the model larger (closer), smooth-shaded (the
  original is flat-shaded) and turning another way.

### Load game dialog
* The remake draws the dialog 5 px lower, lists "TEST.SAV" (original "TEST", no extension), and has no text cursor
  in the name field (original: "_" ready to type).

### Tactical Operations entry
* PLAY TACTICAL OPERATIONS: the original plays the full SC intro ("Origin presents ...") before its menu; the remake
  goes straight to the menu.

## Not compared

* Campaign cutscenes (MID 2, 3, 5, 12, 14-17, 20, 34, 36; node entry scripts 8, 45, 46, 47, 48 and the mission
  scripts) and the death cutscene (MID 33): they play only after a flown mission. Loading a save does not run a
  node's entry script (remake `runEffectAfterLoad`; the original probably the same). A way: a stand-in STRIKE.EXE
  that reports the mission won, or DOSBox-X save states after each mission.
* Mission report, newspaper, kill board, cash screen, in-game options, save dialog, credits, the TO screens beyond
  its menu, the training missions themselves.
