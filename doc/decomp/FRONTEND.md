# Front end, cutscenes, UI and sound: original vs remake (2026-12-16)

Every screen reached from the start of the game up to the first take-off was compared with the original running
(GOG CD edition, DOSBox 0.74 as GOG ships it, 25000 cycles, Sound Blaster 16 + OPL music), at 1:1 pixels and with
the sound. Also compared: the training, object-viewer and load screens, and the Tactical Operations entry.
Since 2026-12-17 the campaign runs in both games (see "Campaign runs"): ledger, kill board, the cutscenes MID 2, 3,
33 and 34 and the death are compared too.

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
| CD movie (THEFLIC.FLX) length | ~78 s, ~93 ms a frame: MENU.EXE (63113) measures the decode and waits out the rest of 475 clock units in a busy loop calibrated at 62415, which runs ~18 % long | 66 s, 78.8 ms a frame (`SCFlicPlayer` FRAME_MS now 93 ms) |
| Choice menu idle before the movie replays | ~68 s | 20 s (`TOGameSelectMenu::IDLE_MS` now 68 s) |
| Choice menu cursor | hidden until the mouse moves | arrow shown at once |
| ESC in a cutscene, the CD movie, the intro or a conversation | skips it | opened the options menu (SKIP SCENE inside); Alt+O / the menu button still open it |
| SC intro (MID_1.IFF) length | ~120 s: most 20 fps shots play at ~15 fps, the 60 fps opening shot at ~53, shot lengths measured from the scene cuts | ~97 s: frame period rounded down to whole 60 Hz tics (18 fps ran at 20); now exact periods and the measured rates in `resources/MID_1.IFF` |
| AdLib music level (OPL) | hub tune -23.8 dBFS RMS, peaks 14408 | -36.9 dBFS, peaks 3468: `OplDevice::render` now adds Nuked OPL3's output x4.5 (+13 dB); speech was already equal |
| Main menu without saves | CONTINUE GAME and LOAD GAME greyed (only the board's engraved label shows) | both drawn active. Now LOAD GAME needs a .SAV, CONTINUE GAME the remake's own AUTOSAVE.SAV (the original's own temporary save, GENSAVE/TMPSAV: with only TEST.SAV it stays grey); MAINMENU.PAK has no greyed picture, so a greyed button is not drawn |
| Registration text | as typed, FORMFONT.SHP (the licence's font, colour 2 = dark blue), first ink pixel of "smith" at (91, 97) | SM-FONT in black, 3 px left, 1 px low |
| Registration entry | the menu fades to black first | shown at once |
| Route map (Europe to Mauritania) | the red route drawn at ~20 map px/s, a town's name shown when the line reaches it, ~1 s held, never scrolled past the 817 x 437 map | 15 px/s, every name at once, scrolled into black past the map's right edge. (The earlier "0.5 s" did not come back: before this change the remake's map already ran ~11 s.) |
| Training menu | GAUNTLET button (GAUNTMEN.SHP) under SEARCH AND DESTROY: flies MISSIONS\GAUNTLET.IFF at once (loading screen, then airborne in the F-16) | missing |
| Load dialog | 11 px right of and 4 px above the screen centre, names listed without ".SAV", "_" ready in the name field | centred (11 px left, 4 px low), "TEST.SAV", no cursor until clicked |
| Object viewer name box | "F-16" in grey (56, 56, 56), centred | empty. Now SM-FONT in that grey: the original's small font is none of the data's fonts |
| PLAY TACTICAL OPERATIONS | the whole SC intro, then the TO menu | the TO menu at once |
| Pause after a voiced conversation line | ~1/3 s (tent conversation, matched by the speech band of both recordings: each line lands 0.23-0.41 s later, 0.34 s on average) | none: the next line started as the voice stopped, 4.7 s ahead after 48 s (doc said "behind": that measure was from screenshots of runs that did not line up). Now 20 tics at 60 Hz: 1.0 s over the same 48 s |
| GAUNTLET start (airborne) | flies off at the PART's 250 along the nose, throttle MIL 4 (HUD, 10 s to 150 s): Mach 0.78 at 19,500 ft, 1.21 at 23,800 ft after 150 s | the cast-PLAYER spawn left the jet at rest (stalled, shot down within a minute, music ended on tune 11), and the airborne start set throttle 100 (AFT 5): once moving, 1170 kt at 9.7 km after 150 s, out of the fight. Now 250 along the nose at notch 4: 274 -> 381 m/s, 7.9 km |
| In-flight / combat music (GAUNTLET, music-only recordings, tunes named by matching each 4 s against reference renderings of every flight tune) | 6 at 1 s, 9 at 15 s, 4 at 24 s, 9 from 28 s held to the end | 6, then 4 held (never 9: the jet had outrun the enemies, see the row above). Now 6 at 1.5 s, 4 at 17 s, 9 from 26 s held. Tune content and tempo match (correlation 0.9+); levels of the same passages within 2 dB, either way by tune (an instrument balance, not the overall gain) |
| Engine sound with SOUND FX off (Alt+S) | plays on (GAUNTLET, music off: -24 dBFS before and after Alt+S, silent only after Alt+E). GOG's Alt keys (32B4:01B5 table): E flips DS:5120, S 511D, M 511C; the engine routine 683C:0097 tests only 5120 and the digital driver 511F | stopped with the effects (`updateEngineSound` tested SOUND FX). Now plays on, -26 dBFS |
| Fly-by whoosh (GAUNTLET fight, GOG's players logged with DOSBox-X breakpoints) | once in 150 s: GOG's test (67d1:0429) skips an aircraft whose drawn-object handle (object +0Eh) is null, so only aircraft on screen count; the enemy gunning the player from behind never did | every ~3 s while that enemy sat 170-199 m on the player's six (13 plays). Now only aircraft in the view (`Camera::inView`) |
| Digitized effects (GOG's take table DS:D4F2, read live; its players 6865:0139, 67d1:003d / 00d6 and their seven callers) | a slot per event with random takes, a far take over 1000 m, always at full volume: explosion 3 (clip 2 far, 3 / 4 near), bomb release 8 (0 far, 1 near), aircraft gun hit 10 (10-12; FM when far), the player hit 9 (13-15, F1 view only), gear 4 / 5; clips 5-9 (the remake's EXPLOSION_4 and missile-launch clips) are never played and no missile launch has a sound; digitized effects need DIGITAL FX only, the SOUNDFX sequences SOUND FX | one clip per effect (explosions clip 2, the far take, even close; bombs clip 0; hits clip 10; launch clips played), volume by distance and nothing beyond 5 km, all gated by SOUND FX. Now as GOG (`RSSound::gogTake`, `SCMission::gogSlot`) |
| End of a flight once the mission is decided (MISN-1A won or lost by its flag on the runway) | the flight ends within seconds, exit 0, score 400: GOG 5F30C (listing sub_53586), each frame: mission decided (+A1h / +AFh), on the ground, not out, under 5 m/s | went on until a landing. Now as GOG (`SCMission::update`) |
| Game-flow shots (Wildcat trip: road and Hercules, shots 13 and 3) | 12 frames a second (a frame every 5-6 vblanks at 70 Hz): road 4.3 s, sky 4.4 s | a frame per 130 ms: 6.5 s and 6.75 s. Now 4.25 s and 4.5 s (`SCShot::runFrame`) |
| Ledger (Wildcat office after MISN-1A..1C) | text 6 px higher, amounts as "4850 000" with the last digit at x 241, GBU-15 before LAU-3 | lower, "4 850 000" wider. Both pages now pixel-identical |
| Kill board (same office) | header y 46, rows every 15 px from y 61, names x 83, counts right-aligned on x 249 / 289, letters touching, "ACE" in capitals; only the strip from y 151 down leaves it ("Return to office") | rows every 12 px from y 73, counts left-aligned, "ace", the whole screen a "Return to base" zone. Now pixel-identical |
| ESC on the ledger or the kill board | back to the office | opened the options menu |
| Campaign cutscenes, ends (MID 2, 3, 33, 34 recorded) | the last picture fades to black in 1.8 s (63 palette steps, one every 2 vblanks), then ~0.5 s black | cut straight to the next screen. Now every campaign cutscene ends with a palette-only fade shot (`SCAnimationPlayer::appendFadeOut`) |
| MID 33 / MID 34 openings | the sunset fades in from black in 1.8 s | the palette-only fade shot cleared the screen, so the sunset popped in after 1.8 s of black. A fade shot with no layers now keeps the picture, and fades run from the palette on screen |
| Cutscene shot lengths (MID 2, 3, 33, 34) | measured per shot at GOG's 25000 cycles; the hand-set 15 and 20 fps shots run slower (about 12 and 15-19 fps) | MID 3 1-3 s short per shot, MID 33 / 34 last shots 1.7 s short, MID 33 5 s of black before THE END. Rates set from the measurements (resources/MID_2, 3, 4, 33): every shot within 0.3 s |
| HUD pitch ladder and flight path marker in flight (MISN-1A side-by-side video, out/vid1a, 2026-12-17) | drawn | missing whenever the jet moved: `flightPathMarker` returned 320x200 screen pixels while the HUD is drawn into its own 150x128 buffer, so the marker and the ladder that slides with it landed outside the HUD box and were clipped (parked, the marker falls back to the centre, so the parked pixel check passed). Now moved into the buffer by the HINF centre |
| RAWS scope rings and cross (top left of the front cockpit) | dim brown, palette 106 | bright tan, 47. GOG's RAWS draw (2859:0729) blits NORM / ZOOM through blitter 7117:0002 with a fade range from the RAWS INFO's last two bytes (47, row 35; sub_8E450 +36h/+37h): texel 47 becomes PALFADE FADE[35][pixel underneath], 106 over the black scope. The remake skipped those bytes; `SCCockpit::drawShapeFaded`. Found with the debugger's new `fbdump NAME` (indexed picture, palette, RAWS NORM bytes) against a DOSBox paletted screenshot and a RAM dump |
| Outside views (chase, F2 etc.): the camera blended between ticks as the aircraft are drawn | steady | the jet pulsed ~10% in size at the tick / frame beat ("wobbling"): the director stepped the camera once a tick from the exact position while `SCRenderInterp` drew the jet up to a tick behind; `SCCameraDirector::drawPosition` / `drawAimPoint` |

## Differences found (not fixed)

### Start (SCCD.EXE: CD movie, game choice menu)
* One palette-change frame: the original shows one frame drawn with the old palette (beacon close-up at ~14 s),
  the remake never does.

### Strike Commander intro (SCCD.EXE -g)
* The remake prints subtitles under the pictures ("Dammit! You take him out or I will", ...); the original's CD intro
  shows none.

### Game flow, first screens
* Base exterior, "Transport to Strike Base", runway, Hercules flight, F-16 hub ("Fly Mission", "Enter tent"),
  tent, loadout: pictures identical (0-3 %; the rest was the caption and the cursor, fixed).
* The route map starts ~1.5 s later than in the original (the screens before it).
* Zone edges: the original takes "Fly Mission" at (150,10) and "Enter tent" at (110,150), the remake does not
  (2 of 160 grid points); everything else agrees.
* Tent: the original shows the visor over Stern, the woman on the cot and the objects lower right (about 15 of 160
  grid points); the remake shows the arrow there (clicks still work).

### Conversations (Stern in the tent, the briefing)
* Text, faces, backgrounds identical (1-2 % = lips). (Line pause fixed, see below.) The original shows the tent
  ~2.3 s longer before the conversation starts (a scene transition, not the conversation's pace). In the second
  recording the original showed no subtitles at all (the first had them): a setting of that work copy, not checked.
* Speech level matches (-18.0 vs -18.7 dBFS); the remake's speech has less treble (resampled with filtering; the
  original's 11 kHz VOCs are played raw).

### Object viewer
* The remake draws the model larger (closer), smooth-shaded (the original is flat-shaded) and turning another way;
  the name's glyphs differ (see above).

### Campaign cutscenes and the death
* "THE END" after the death cutscene: 14.9 s in the original, 17.6 s in the remake. Both start it 56 s after the
  cutscene starts; the remake holds it until its music ends (SCCredit `wait_music_end`), 2.2 s later.
* The original shows 2-3.5 s of black (loading) before a cutscene, the remake ~1 s.

### In-flight sound
* Matching, from GOG's play calls logged with DOSBox-X breakpoints against the remake's `SFX start` log: the enemy
  gun (slot 2, FM, every burst, louder as it closes: GOG's distances 1322, 1174, 1060, 971 ... = the remake's 1334,
  1173, 1056, 956 ...), the periodic tone, the engine.
* How recorded: `run_original.ps1 -Sound` with `key alt+e` / `key alt+s` once in flight (12 s; at 2.5 s the flight
  has not loaded and the keys are lost); the remake with `SC_WAV=FILE SC_REALTIME=1 debugger.exe --headless
  --autotest` and the script commands `sfx 0`, `music 0`, `engine 0`, `digital 0`, `tune N`, `fx N`. GOG's calls:
  `scripts/dosbox_x/start.py GAUNTLET`, `bplog.py` (`DBX_BPLOG` for a second instance's own log) on 5B33:0139
  (digitized, load 02CE) and 584A:0066 (FM), stack dumped: return, handle, slot, distance (m), emitter.

## Not compared

* Campaign cutscenes MID 5, 12, 14-17, 20, 36 (MID 2, 3, 33, 34 done): reachable with the campaign runs below;
  they now get the fade-out, their shot rates are the hand-set ones.
* In-game options, save dialog, credits, the TO screens beyond its menu, the training missions themselves. (No
  newspaper screen: none of the campaign cutscenes or game-flow scenes shows one; the item was a guess.) (No separate mission-report screen shows after MISN-1A..1C in the original: the front end goes straight
  back to the hub.)

## Campaign runs (both games, 2026-12-17)

* Original: `start.py CAMPAIGN` (SCCD -g from a clean folder) with `bridge.py`, then `campaign.py new fly:12 fly:1
  fly:3` (MISN-1A, 1B, 1C won by their success flags, the STAT[0] word their PROG 1 maps: 12, 1, 3; 13 fails 1A).
  The patched DOSBox-X adds the debugger commands MOUSE and SCREENSHOT; `ui.py` drives the menus with them and waits
  for reference screens (out/campaign/screens). Never use shot.py or save states in the front end: stopping the CPU
  repeatedly while it loads overlays crashes it (invalid opcode loop). `set_flag.py` writes a flag only in a stop
  where the flag words are mapped (the JEMM window gives garbage elsewhere).
* Remake: `frontend_check SCRIPT OUT --sc` with `flag N V` lines in flight (example scripts in out/campaign:
  remake5.txt flies 1A-1C, takes the truck to Wildcat and opens the ledger and kill board). Use `--realtime` for any
  timing: SCShot and the scenes run on the wall clock.
* Wildcat after 1C: truck, road, Hercules, conversation 30, barracks; "Return to hangar" (80,80), "Enter Office"
  (50,90), ledger (70,110), kill board (310,70). On to MID 2: `go:160,40 go:75,105 go:105,28 go:300,95 go:54,115
  go:160,180 go:12,120 fly:1@160,80 go:75,105 go:105,28 go:150,140 go:12,120 go:160,65 fly:0@170,45 fly:0@170,45`
  (Selim's bar, the mission pool, 2A, 3A, 3B); then `fly:0@170,45` (3C) and the truck at (170,45) for MID 3,
  conversation 54 and MID 34. Winning flags: 2A 1, 3A 0, 3B 0, 3C 0 (each mission's PROG mapping of STAT[0],
  `campaign_check --mission M --dump-progs`); hot spots: `campaign_check --dump-node N`.
* Death: `fly:exit=3` writes GOG's exit byte DS:3701 in flight (listing byte_706AF; the main loop runs while it is
  0); the remake's script command is `exit 3`. `frontend_check --midgame N` plays one cutscene alone.

## Front-end music timing (2026-12-20, OPTTEST.EXE under DOSBox-X vs the remake)

* The campaign front end is OPTTEST.EXE (not STRIKE.EXE; no 6502:000B tune selector there). It has no named music
  API: every call into the Miles-style sound driver goes through ONE dispatcher, image 31DC:040E (live 34AA:040E at
  load 02CE), AX = function number (AE status poll ~120 Hz, AF wait, 96 register sequence, 97/9B/9C timbre loading,
  98 release, 64/A0 start-up). `scripts/dosbox_x/music_log.py SECONDS OUT` logs them with a logging breakpoint (+
  wall time to line up with campaign.py screenshots). Ghidra listing: `out/ghidra_opt/opttest.txt` (made with
  `StrikeOverlays.java ... 6300 5C00 opttest.txt`, overlays from `fbov.py`).
* The remake logs `MUSICLOG t=ms request/started/stopped/transition TRACK` with `SC_MUSIC_LOG=1` (RSMixer).
* Found: START NEW GAME left the licence screen silent (SCMainMenu::unFocus stopped the game flow's tune 0 that had
  just started); the original plays it from the click on. Fixed (stop only a bank-0 tune).
* Original (driver calls): New Game click -> ~1.3 s of load (AF polls) -> licence tune registered; Enter on the
  licence -> ~1.1 s later the old tune is released and new sequences registered as the airfield scene appears
  (recording: music gap of ~2 s, then a new tune). After every flown mission OPTTEST restarts and re-registers its
  three sequences while the screen is black (~1.3 s). Remake: tune 0 simply continues through airfield and truck
  until the next scene tune is requested (tune 7 at the runway/map, 8 at the briefing, 9 at the hangar).
  Not yet matched scene by scene.
