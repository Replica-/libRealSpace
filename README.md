# libRealSpace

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
| `neosc` | Strike Commander (the original game's remake) |
| `neosc_enhanced` | the same with the extras of `src/enhanced`: the ESC options menu (controls, sound, gameplay), effects, VKB joystick setup |
| `neops`, `neops_enhanced` | Pacific Strike |
| `debugger` | ImGui debugger and a scripted autotest (`--headless --autotest SCRIPT.txt MISN-XX.IFF`) |
| `campaign_check` | headless campaign and mission checker (`--mission MISN-XX --strike`), see `src/executables/campaign_check` |
| `menu_check` | headless test of the ESC menu of `neosc_enhanced`, with screenshots |

Run the tests headless and silent: `SDL_AUDIODRIVER=dummy`, and the debugger's `--headless` switch (hidden window).

### Accuracy against the original

The flight model, AI, collisions, weapons and mission scripts are checked against a disassembly of the original `STRIKE.EXE`
(`doc/decomp`). Recent work: the terrain patch limit that keeps wingmen from crashing into distant hills, the original's
collision part test for bombs (box, sphere and line parts, tilted vehicles, the bomb's own orientation) and its collision
broad phase. Each change is checked with `campaign_check`, which flies the campaign's missions without a window.

### Options and graphics

In `neosc_enhanced`, ESC opens one options menu everywhere: CONTROLS (keyboard and joystick assignment), DISPLAY, SOUND and
GAMEPLAY (the game's flight options in five tabs). In flight, the standard `neosc` also opens its own CONFIGURATION panel with
ESC (as ALT+O does). The graphics have no options: the original game's graphics are always at their highest detail and the HD
additions of the enhanced build (HD F-16 model and flame, HD runways, terrain detail, water, sunlit clouds, 3D cockpit) are off.
A VKB Gunfighter (roll, pitch) and a VKB Sim Gladiator NXT (throttle, rudder) are set up by name; see `src/enhanced/README.md`.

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