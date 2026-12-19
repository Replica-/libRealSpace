# libRealSpace

## Changes from the original fork

This fork of [remileonard/libRealSpace](https://github.com/remileonard/libRealSpace) makes Strike Commander more accurate
to the original DOS game and turns it into one game with one options menu. Everything below is new compared with upstream.

**Purpose of this fork:** make the game faithful to the original DOS Strike Commander. Anything that is not in the original is
removed or switched off here, and changes are checked against the disassembly of `STRIKE.EXE`. Enhancements (HD graphics,
effects, extra options) do not belong in this repository: they go to
[Replica-/strikecommander-next](https://github.com/Replica-/strikecommander-next), which started from the enhanced build.


### One game, no "enhanced" build
- `neosc_enhanced`, `neops_enhanced` and the whole `src/enhanced` tree are gone. There is a single `neosc`.
- The effects of the enhanced build are removed: HD F-16 model and jet flame, HD runways, terrain detail, water waves,
  sunlit clouds, 3D cockpit, HD cockpit images, G-force vision and mouse-orbit cameras. The HD asset files
  (`resources/hdtex`, `resources/models`) and the enhanced-only `config.ini` keys are deleted.
- Graphics have no options. They are always at their highest: 8x MSAA (falls back to none if the card has no 8x), textured,
  gouraud, LOD 0, fog on, the original's 160 km view distance. The random cloud puffs are off: the original has no clouds.
- Gun rounds are drawn as thin 1 pixel lines with plain blending instead of a thick additive glow.

### ESC options menu (in the original game)
- ESC (or ALT+O, or a joystick button bound to OPTIONS MENU) opens one menu on every screen: main menu, game flow,
  conversations, nav map and in flight. The screen below is frozen, a mission is paused.
- Pages: CONTROLS (keyboard and joystick assignment, defaults), DISPLAY (fullscreen), SOUND (music, effects, engine volume)
  and GAMEPLAY (the game's own flight options in five tabs: SKILL, FLIGHT, WEAPONS, COCKPIT, CAMERAS). In flight it also has
  QUIT MISSION and QUIT GAME, plus SKIP LANDING during an automatic landing; on other screens SKIP SCENE / SKIP CONVERSATION /
  CLOSE NAV MAP.
- Drawn in the style of the game's own menus on a larger 480x300 picture with more room and bigger text. Controls are
  saved to `./assets/bindings.cfg`, settings to `config.ini`.
- DOS-only options (DETAIL, DIGITAL FX and similar) and the separate graphics options are removed.
- Joystick throttle lever (with a throttle range setting), rudder axis and pitch inversion can be bound in CONTROLS.
- Ready-made setup, found by device name: VKB Gunfighter (roll axis 0, pitch axis 1) and VKB Sim Gladiator NXT
  (throttle axis 1, rudder axis 0).

### Quality of life
- **Infinite ammo is on by default and covers the guns only.** The 20mm cannon never runs dry; missiles, rockets and
  bombs are still used up. Switch it off under OPTIONS, GAMEPLAY, UNLIMITED AMMUNITION, or with `infinite_ammo=0` under
  `[Gameplay]` in `config.ini`. Choosing a difficulty (ACE, VETERAN, ROOKIE) still resets it to the original game's preset.
- **Quick new game.** The registration screen starts with the placeholder pilot "Jack Steele" and the cursor already in the
  callsign field: type a callsign and press Return. Click the first or last name field to change either. Names set in
  `config.ini` (`player_firstname`, `player_lastname`) still win.
- **"Commander" in cutscenes.** While the player keeps the placeholder names, conversations and cutscenes address them as
  "Commander". A name the player typed is shown as written.

### Accuracy against the original `STRIKE.EXE`
Every difference was checked against the original code (`OPTTEST.EXE` for the campaign, `STRIKE.EXE` for flight; the
listing is `doc/decomp/strike.asm`) at the cited routine before it was changed. The full write-up is kept by the author
(`out/accuracy_report.md`, not in the repository). `campaign_check` flew all 43 campaign missions headless: 41 report
success (13B and 14B never do; the campaign never tests them), and a search of the campaign graph finds the victory
(42 missions, $79.75M in the bank) and the "out of money" game over.

**Campaign (gameflow, `OPTTEST.EXE`)**
- Game over tests the bank balance, as the original does; opcode 37 tests STAT[2] of the last flight; IF_PLANES_LOST is
  always false; CHECK_GAME_OVER stops the script.
- Clickable sprite requirements are the original's latch rule (e.g. "Fly Mission" 2A is not clickable before the job is
  taken). APPLY_CHANGE uses the original weapon order and clamps at 0.
- F-16 replacement cost is charged once per flight; save files keep signed money dwords (a negative bank reloaded as
  +65M before); the catalog refuses an item above money - purchases - basket + $1M; the ledger's PREVIOUS CASH adds up.
- Flight exit codes: 3 = killed (game ends), 2 = ejected and alive, with the original "planes lost" conversations.

**Mission scripts (PROG)**
- Added the missing opcodes (RANDOM, W+=V, W+=F, W-=V, W-=F, W&=F, W*=F, BLE, GOTO, IF_SCENE_ENABLED, the AC attack-area
  goal); END, TEST_FLAG, jumps to missing labels, 16-bit flags and the signed work register behave as in the original.
  This changes pay and success: 5BB now wins and pays 2.6M, 7C pays 3.2M.
- INSTANT_DESTROY, PACIFY and DEF_T edge cases, and SAM/AAA objects ignoring goals except PACIFY.

**AI and radio**
- Compared routine by routine (target scoring, weapon choice, fire solution, bursts, maneuvers, missile evasion, decoys,
  morale, flee, difficulty). Fixed: aces dodge the player's guns, a gun hit no longer makes an AI forget a tracking
  missile, morale counts the original's camp counters (enemies leave after about 3 losses in the area).
- Wingman orders: FOLLOW / DESTROY_T / DEF_T end when their object is gone; radio "attack my target" and "go home" use
  the original discipline tests. The AC order is its own order (it ran as DEFEND_AREA).
- Radio messages use the original 8-slot queue and the separate cockpit text slot with the original durations; a
  damaged RADIO shows and plays nothing; wingman reactions and the comm menu filter follow the original. Wingmen now
  call out hits, ground fire and threats on the player's six, and shot-down enemies cry out, as in the original.
- Ground vehicles (tanks, trucks, jeeps) now move: they had no AI brain before. AI ground attacks have the 2 s lifetime.
- AI pilots bail out as the original decides (the 30% roll, or always / never by the pilot file), on an ejection seat and a parachute; the pilot level (which AI aims its gun) comes from the pilot's FL.

**Weapons**
- Guns: damage times the TRCR damage factor (2 or 5), falling to 50% over the round's life (guns were 2-5 times too weak);
  EASY GUN HITS only widens the hit when set.
- Missiles: damage 60-100% on a direct hit plus the impact term, their EXPL blast when they blow up, launcher clearance,
  closing-speed collision sweep, lock cone and fuse test, aim point, turn rate and max speed from the object data.
- Bombs: the original's part test (box, sphere and line parts, tilted vehicles) and the store's own orientation, arming
  delay (a Mk82 no longer struck objects from release), the GBU-15 and the Durandal's DAPR chute, dumb bomb flight with the
  decoded AGRV drag formula, store impact on the ground.
- Chaff and flares are read from the WEAP/DCOY chunk (every jet had 30/30 before; MiG-21s and TU-20s have none).
- Stores cycle gun, STRF, SRM, E-O/IRST, Mk82 CCIP, CCRP as in the original; air and ground targets are kept apart.

**Damage and collisions**
- Ground objects read DAMG as a 16-bit value (a 3000-point bunker had 184 points; 0xFFFF scenery died to one bomb).
- Aircraft die when the damaged share of their systems reaches the JINF threshold (20-50%), or at once when the cockpit
  system goes; damage fills one zone round-robin (FUSELAGE 50%, wings 25% each); the player takes half damage; a hit on
  the EXTE hit zones damages the zone's SYSM system. Blasts fall off linearly, chain from destroyed objects, and AI
  aircraft can explode at once. An aircraft at 80% of its threshold trails smoke.
- Ramming, midair collisions (the partner goes down too), the 8x8 grid collision broad phase of 256-unit cells with the
  per-frame contact order, and the terrain patch limit (AI aircraft outside the 14000-unit patch around the player get no
  ground contact, so wingmen no longer crash into distant hills).

**Cockpit, HUD and controls**
- The OPTIONS options act as in the original: the shipped OPTDFLT.CFG defaults, ROOKIE / VETERAN / ACE presets, AUTO
  TARGET, SHOW WEAPONS, EASY GUN HITS, smart targeting, ladder, tapes, G effects, sun glare, terrain in the gun camera,
  and the realism factor on kill points.
- Warnings that the remake did not have: COLL, STAL and FUEL on the HUD, the "Betty" voice clips, the AIM-9 seeker tones.
- Air radar single-target track (K), ground radar ranges and display, time compression (Shift+Tab 1x/2x/4x, Time Burst),
  Alt+P pause, Alt+X exit dialog, the in-flight end dialog, the original keyboard modifiers.
- Autopilot: refusal messages (STAY ON TARGET, ENEMIES NEAR, OUT OF FUEL, ENGINE OUT, ALREADY NEAR), fuel cost of a
  jump, speed brake and flaps retract; the original landing sequence; mission score rules.
- Ejection seat and parachute: seat launch, drag and chute timing from the EJEC data, the canopy's weathervane
  stabiliser (STBL), drawn for the player and for AI pilots.

**Engine bugs found on the way**
- Every kill reseeded the random generator from the clock; it is now seeded once.
- A jet falling level at zero forward speed produced NaN forces and vanished; fixed.
- Wingman formation NaN, the ground-avoid reflex and ground-attack lifetime.

**Itemised list of the accuracy changes** (routine names are the original's, from the `STRIKE.EXE` listing)

*Campaign and scripts*
1. Game over "no money" tests the bank balance, not `cash`.
2. Opcode 37 tests STAT[2] of the last flight; a won 12B no longer sets "bank = 0".
3. IF_PLANES_LOST is always false; CHECK_GAME_OVER stops the script.
4. Clickable-sprite requirements use the original latch rule (05b3:011B).
5. APPLY_CHANGE uses the original stock order (SWINDERJ, SWINDERM, AGM-65D, DURANDAL, MK20, MK82, GBU-15G, POD, AMRAAM) and clamps at 0.
6. F-16 replacement cost is charged once per flight.
7. Save files store signed money dwords.
8. Catalog purchase limit (money - purchases - basket + $1M); ledger PREVIOUS CASH fixed.
9. Flight exit codes 3 (killed) and 2 (ejected, alive); "planes lost" conversations 252/253.
10. Missing PROG opcodes added; END, TEST_FLAG, missing-label jumps, 16-bit flags, signed work register.
11. INSTANT_DESTROY, PACIFY, DEF_T on unknown id; SAM/AAA ignore goals except PACIFY.
12. AC attack-area goal decoded as its own order (patrol from the SPOT_DATA spot).

*AI, radio and morale*
13. Aces break when the player's gun tracks them (sub_814C / sub_5392).
14. A gun hit no longer makes an AI forget a tracking missile.
15. "Attacker on my six" uses the gun range.
16. FOLLOW, DESTROY_T and DEF_T end when their object is gone.
17. Radio "attack my target" and "go home" obey the discipline test (LY + morale).
18. Morale (sub_CD4A) uses the original camp counters.
19. AI pilots bail out on a 30% roll (or always / never, by the pilot file), with a seat and a parachute.
20. Radio queue (8 slots) and the cockpit text slot, with the original durations.
21. Damaged RADIO shows and plays nothing.
22. Wingman reactions (0Fh, 0Ch, 0Bh, 0Dh) and the comm menu filter; hit calls (06 / 07, 13h ground fire),
    "Watch your six" (10h) and the follow-up "I'll deal with this one" (12h); death calls (09 / 0Ah) and the generic
    enemy voice's cries (17h-1Bh); no ejection without a seat.
23. Ground vehicles (GRND) get a brain and move; AI ground attack has its 2 s lifetime.
24. AI aircraft against ground objects; ground-avoid reflex; dead-leader formation; formation NaN.

*Flight, autopilot and navigation*
25. Autopilot jump costs fuel (sub_49242) and retracts speed brake and flaps.
26. Autopilot arrival altitude, refusal messages (sub_54503), nav point progress (sub_1CBF3 / sub_1CBCB).
27. Automatic landing and the landing camera.
28. Time compression (Shift+Tab 1x/2x/4x) and Time Burst (Tab), new.
29. Throttle idle and notch keys.
30. Zero-speed airflow NaN fixed; tail slides no longer destroy the aircraft's state.
31. Terrain patch limit (14000 units) for AI ground contact.

*Weapons*
32. Gun damage times the TRCR factor, falling to 50% over the round's life.
33. EASY GUN HITS only widens the hit when set.
34. Missile damage (60-100% plus impact term) and EXPL blast on detonation.
35. Missile flight, fixed-point steering, aim point, fuse test, lock cone, launcher clearance, closing-speed sweep.
36. Dumb bombs fly with the AGRV drag formula; CCRP bombing added.
37. Bomb arming delay; GBU-15 collision; Durandal (DURD / DAPR) added.
38. Store impact on the ground; bombs use the original part test, tilted vehicles and the store's own orientation.
39. Collision broad phase (8x8 grid, 256-unit cells) and per-frame contact order.
40. Chaff and flares read from DCOY (count per aircraft file).
41. Store cycling (gun, STRF, SRM, E-O/IRST, Mk82 CCIP, CCRP) and separate air / ground targets.
42. HUD store and mode texts from the original strings.

*Damage*
43. Ground DAMG is 16 bit; 0xFFFF is indestructible.
44. Aircraft destruction threshold from JINF (20-50%), or when the cockpit system goes; damage fills a zone round-robin.
45. The player takes half damage; the realism factor on kill points takes every option.
46. Blast falloff, chain blasts, explode-at-once roll, smoke at 80% damage, EXTE hit zones.
47. Ramming damage, midair collisions (partner goes down too), the player's own wreck sets off no blast.

*Cockpit, options and controls*
48. Options panel options act: OPTDFLT.CFG defaults, ROOKIE / VETERAN / ACE presets, AUTO TARGET, SHOW WEAPONS, ladder, tapes, G effects, sun glare, terrain in gun camera, auto switching.
49. HUD warnings COLL, STAL, FUEL and the "Betty" voice clips; AIM-9 seeker tones.
50. Air radar single-target track (K), ground radar, G meter.
51. Keyboard modifiers, Alt+P pause, Alt+X exit dialog, in-flight end dialog.
52. Ejection seat launch and drag, parachute (PARA) and the canopy stabiliser (STBL).

*Engine*
53. The random generator is seeded once instead of at every kill.
54. Crash and exit fixes; headless window really hidden.

*Gun aim, sights and debris*
55. The AI leads its gun shots with the original gun predict (loc_4D770) in its gun snap, fire test and steering; AI gun rounds now hit.
56. Gun rounds leave along the nose at the TRCR muzzle speed and jitter plus the shooter's speed, with no invented spread.
57. LCOS pipper from the same predict (it showed no lead before); STRF pipper from the gun or rocket pod ground predict (PODR speed now read).
58. Debris (DEBR): pieces thrown on kills and on hits an aircraft survives, with their lifetime and smoke trails.
59. Tracers drawn with their APPR TRCR palette colours and the original's length.
60. The AI's aim line follows the selected station (gun predict for the gun, the nose for a missile).
61. A stop on the ground ends the flight only after the aircraft has been above 300 m.
62. The air radar starts at twice the shown range until the first range key, as the original does. Single-target track (K) uses the original's auto-ranged B-scope, not a centred plan view.
63. Gun rounds leave from the F-16's left gun port (HPTS station point).
64. The HUD target marker uses the original TARG shapes: a square on the target, an X at the HUD edge when off the HUD.
65. Single-target track shows the original's data block (altitude, heading, speed, aspect) and a diamond on the target.
66. The air radar draws the original background (scales and attitude line); the aircraft symbol is only for the 360 radar.
67. MFD screens are cleared to the original's dark green (palette D9h), not grey.
68. The cockpit camera sits at the pilot's eye from the cockpit data (7.9 forward, 1.6 up), not at the aircraft's centre. The gun stream now comes in from the lower left of the HUD, as in the original.
69. Gun tracers are drawn as true 3D segments, one original frame (1/32 s) long, starting at the gun port.
70. View FOVs follow the original's files: the FOV number is the horizontal half-angle, so the cockpit is 55° vertical (not 45°), and the views are no longer zoomed in.
71. Each cockpit view uses its own projection centre from the cockpit data, so the side and rear views put the horizon where the original does.
72. The chase view (F2) sits at the original's distance (twice the jet's collision radius), lifts above the runway and looks ahead of the jet as the original does.
73. Outside views show the view label ("CHASE PLANE"...) as a small plaque at the bottom, as the original does.
74. Pilot level (GOG plane +B0h) from the pilot's FL (over 12: 2, over 6: 1, else 0) instead of the side; it decides
    whether an AI turns its nose onto the target when it fires its gun, so ordinary enemies and aces now aim.
75. The tenth ATRB byte is read: the AI's ejection (1 always, 2 never, else the 30% roll); 3 makes the aircraft
    impossible to shoot down (VIXEN in 14A). An ATRB chunk that is not 10 bytes gives the default pilot.

Remake extras (not in the original):
- A top-right box shows a wireframe outline of the selected target and its name.
- VKB Gunfighter: button 1 fires the gun and button 2 fires an air-to-air missile, whatever store is selected; button 3 targets the closest enemy (T steps to the next farther one). FIRE GUN, FIRE MISSILE and TARGET CLOSEST can also be bound in CONTROLS.

### Running the original for comparison
`scripts/run_original.ps1` runs the original STRIKE.EXE (GOG CD edition) headless under DOSBox, straight into a mission. It plays a script of timed key presses and saves screenshots or video:
```powershell
.\scripts\run_original.ps1 -Mission MISN-1A -Script keys.txt -OutDir shots
```
Script lines are `<ms> key <keys>`, `<ms> down <key>`, `<ms> up <key>`, `<ms> shot <name>`, `<ms> video [name]` and `<ms> quit`. Use `-Visible` to show the DOSBox window.

### Testing tools
- `campaign_check`: headless campaign and mission checker (`--mission MISN-XX --strike`), no window.
- `menu_check`: headless test of the ESC menu with screenshots (hidden window, dummy audio).
- Run tests silent: `SDL_AUDIODRIVER=dummy`, and the debugger's `--headless` switch.
- Debugger scripts (`--autotest SCRIPT MISSION`) can open the nav map with `map` (and close it with `map` again) and keep running while it is shown; `actors` logs every aircraft's position, heading and speed; `f1`..`f5` select the views.

---


A cross-platform open-source project aimed at recreating the RealSpace engine originally developed by Origin Systems for games such as Strike Commander and Wing Commander.

## Features

### File Format Support
- Full TRE Support
- Full IFF Support 
- Full PAK Support
- Comprehensive parsing for all game assets

### Rendering Capabilities
- Render Textures 3D Jets for all Level Of Details
- Render animation layers (individually)
- Render Map Textures
- Render ingame screen (conversation, transition animation, scenes)
- Environment and terrain rendering
- Cockpit and instrument simulation

### Gameplay & Systems
- Flying with realistic flight physics
- GameFlow logic and mission scripting
- Complete mission system with event-based scripting
- User interface and menu systems

### Asset Handling
- Guess PAK contents:
  - VOC sound effects
  - XMidi music
  - Animations
  - IFF
  - Images
  - Map Textures
  - Sub-pack structure

### Development Tools
- Debug interface with ImGui integration
- Performance profiling and monitoring
- Asset browser and inspector

## Programs

| Target | What it is |
| --- | --- |
| `neosc` | Strike Commander (the original game's remake), with the ESC options menu (controls, sound, gameplay) and a ready-made VKB joystick setup |
| `neops` | Pacific Strike |
| `debugger` | ImGui debugger and a scripted autotest (`--headless --autotest SCRIPT.txt MISN-XX.IFF`) |
| `campaign_check` | headless campaign and mission checker (`--mission MISN-XX --strike`), see `src/executables/campaign_check` |
| `menu_check` | headless test of the ESC menu, with screenshots |

Run the tests headless and silent: `SDL_AUDIODRIVER=dummy`, and the debugger's `--headless` switch (hidden window).

### Accuracy against the original

The flight model, AI, collisions, weapons and mission scripts are checked against a disassembly of the original `STRIKE.EXE`
(`doc/decomp`). Recent work: the original gun predict, which gives the AI its gun lead and drives the LCOS and STRF
pippers; gun rounds launched as the original does; and debris thrown by destroyed and damaged objects. Each change is checked with `campaign_check`, which flies the campaign's missions without a window.

### Options and graphics

ESC opens one options menu everywhere in the game: CONTROLS (keyboard and joystick assignment), DISPLAY, SOUND and
GAMEPLAY (the game's flight options in five tabs). The graphics have no options: the original game's graphics are always
at their highest detail. A VKB Gunfighter (roll, pitch) and a VKB Sim Gladiator NXT (throttle, rudder) are set up by name
(`GameSettings` / `SCGameEngine::init`).

## Platform Support
- Windows
- Linux
- macOS

## Goal

The long term goal is to be able to play Strike Commander with a Virtual Reality Headset (Oculus Rift)


## Dependencies

- SDL 2: https://www.libsdl.org/
- Dear IMGui: https://github.com/ocornut/imgui
- SDL-Mixer-ext: https://wohlsoft.github.io/SDL-Mixer-X/
- Legacy OpenGL

## Eye Candies

### Last update

![Alt text](pics/debbuger.png)
![Alt text](pics/catalogues.png)
![Alt text](pics/choose_pilot.png)
![Alt text](pics/sf_bridge.png)
![Alt text](pics/vc_shooting.png)

### News :)

![Alt text](pics/gameflow.png)
![Alt text](pics/flying.png)
![Alt text](pics/conversation.png)
![Alt text](pics/external.png)
![Alt text](pics/transistion.png)
![Alt text](pics/virtualcp.png)
![Alt text](pics/object_viewer.png)

### Originals Eye Candies :)

![Alt text](pics/nice_sc_scene.png)
![Alt text](/pics/F-22.png)
![Alt text](/pics/face.png)

## Build

To build the project using CMake and Vcpkg, follow these instructions:

1. Install CMake: 
   - Download and install CMake from the official website: https://cmake.org/download/
   - Follow the installation instructions for your operating system.

2. Install Vcpkg:
   - Download and install Vcpkg from the official GitHub repository: https://github.com/microsoft/vcpkg
   - Follow the installation instructions for your operating system.

3. Configure the project:
   - Open a terminal or command prompt.
   - Navigate to the project directory.
   - Run the following command to configure the project using CMake:
     ```bash
     cmake --preset=windows
     ```
   - Current presets are:
     - `windows`: to build for Windows with Visual Studio 17 2022
     - `linux`: to build for Linux with GCC 13.2.0 x86_64-linux-gnu
     - `linux_clang`: to build for Linux with Clang 18.1.3 x86_64-pc-linux-gnu
     - `macos`: to build for macos arm
     - `macos_x86`: to build for macos x86

4. Build the project:
   - Run the following command to build the project using CMake (if you have selected the windows profile):
     ```
     cmake --build .\out\build\windows\ 
     ```

5. Run the project:
   - After the build is successful, you can run the project using the generated executable.

Remember to adjust the paths and commands according to your specific setup.

## Contributors and Acknowledgments

Special thanks to:
- Origin Systems for creating the original RealSpace engine
- The Wing Commander CIC community for documentation and support
- All contributors who have helped with reverse engineering and development