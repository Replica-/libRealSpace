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
  QUIT MISSION and QUIT GAME; on other screens SKIP SCENE / SKIP CONVERSATION / CLOSE NAV MAP.
- Drawn in the style of the game's own menus on a larger 480x300 picture with more room and bigger text. Controls are
  saved to `./assets/bindings.cfg`, settings to `config.ini`.
- DOS-only options (DETAIL, DIGITAL FX and similar) and the separate graphics options are removed.
- Joystick throttle lever (with a throttle range setting), rudder axis and pitch inversion can be bound in CONTROLS.
- Ready-made setup, found by device name: VKB Gunfighter (roll axis 0, pitch axis 1) and VKB Sim Gladiator NXT
  (throttle axis 1, rudder axis 0).

### Accuracy against the original `STRIKE.EXE`
Checked against the disassembly in `doc/decomp`:
- Terrain patch limit: AI aircraft outside the 14000-unit patch around the player get no ground contact (wingmen no longer
  crash into distant hills).
- Bombs use the original's collision part test (box, sphere and line parts, tilted vehicles) and the store's own
  orientation.
- Collision broad phase (8x8 grid of 256-unit cells) and the per-frame contact order.

### Testing tools
- `campaign_check`: headless campaign and mission checker (`--mission MISN-XX --strike`), no window.
- `menu_check`: headless test of the ESC menu with screenshots (hidden window, dummy audio).
- Run tests silent: `SDL_AUDIODRIVER=dummy`, and the debugger's `--headless` switch.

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
(`doc/decomp`). Recent work: the terrain patch limit that keeps wingmen from crashing into distant hills, the original's
collision part test for bombs (box, sphere and line parts, tilted vehicles, the bomb's own orientation) and its collision
broad phase. Each change is checked with `campaign_check`, which flies the campaign's missions without a window.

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