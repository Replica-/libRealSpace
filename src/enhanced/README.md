# StrikeCommanderEnhanced

Optional extensions of Strike Commander that live outside the original classes. Everything here derives from the
original code (`EnhancedEntity : RSEntity`, later `EnhancedStrike : SCStrike`, ...) and is only active in the
`neosc_enhanced` executable. The original `neosc` is not affected.

## Replacement models

For an aircraft loaded from `F-16DES.IFF`, `EnhancedEntity` looks for `assets/models/F-16DES.obj`. If the file
exists it replaces the airframe geometry (flight model, hard points and child objects stay from the IFF). No
configuration entry is needed; any model can be replaced by dropping a file with the base name of the original.

OBJ conventions: groups `lod0`..`lodN`, game axes (x forward, y up, z lateral); `usemtl glass` marks the canopy,
`usemtl rgb_RRGGBB` a fixed palette colour.

## Creation chain

There is no factory. `main.cpp` creates `new EnhancedMainMenu()`; each class creates the next one with a visible `new`
(`EnhancedGameFlow::flyMission` -> `new EnhancedStrike()`, `EnhancedStrike::createMission` -> `new EnhancedMission()`,
`EnhancedMission::createEntity` -> `new EnhancedEntity()`).

## Effects (`EnhancedStrike`)

`SCStrike` only provides an empty virtual hook, `afterPlaneRendered(SCPlane *, Vector3D position, int thrust)`, called after each aircraft has been
drawn. `EnhancedStrike` overrides it and adds, per aircraft:

- `ExhaustEffect`: thrust dependent exhaust (hot gas with Mach diamonds, afterburner plume),
- `WingVortexEffect`: condensation trails behind the wing tips while pulling G,
- `DamageSmokeEffect`: smoke and, when badly hit, fire and embers. The damage level is computed from the same
  `system_health` values the damage display uses.

The renderer stays pure: it only offers `SCRenderer::createTexture()` and `SCRenderer::drawTriangles()` (world-space
triangles, texture, alpha or additive blending). All effect geometry and the procedural textures are built here.
Plain fixed-function OpenGL, nothing else is required.

## Mouse orbit for the external cameras (`EnhancedStrike`)

`SCStrike` provides two empty hooks, `afterInput()` (after the keyboard/mouse processing, before the simulation) and
`afterCameraPlaced()` (after the camera of the current view has been placed). `EnhancedStrike` uses them for the chase (F2),
target (F7) and rotating cameras of the camera director and for the missile camera (F8):

- the mouse position orbits the camera around the plane (screen edge = 180 degrees), no button needed,
- the mouse wheel zooms, the middle button resets the zoom,
- while orbiting, the mouse does not fly the plane.

`[Video] camera_mouse_invert_y = 0` makes mouse-down raise the camera instead of lowering it.

## Debug keys

With the environment variable `NEOSC_DEBUG_KEYS` set, F12 steps the player's aircraft through damage stages (repaired, light damage with smoke, heavy damage with fire). The aircraft is never destroyed, so the effects can be looked at without being shot at.

## 3D cockpit as forward view (`EnhancedStrike`)

With `[Video] cockpit = 3d` in `config.ini` the forward view and the left/right/rear looks (F1, F3, F4, F5) use the 3D virtual
cockpit with the head fixed in that direction instead of the 2D 320x200 cockpit; the mouse keeps flying the aircraft. The
explicit cockpit key still gives the free mouse look. Default is `2d`. `[Video] cockpit_fov` (default 45, the original value) sets
the vertical field of view of the 3D cockpit views; 55-65 shows more of the lower panel, especially on wide windows. Implemented in `EnhancedStrike::afterInput()`, the core
is not changed.

## Cockpit glass (`EnhancedStrike`)

`SCStrike` offers a second empty hook, `afterCockpitSceneRendered()`, called in every cockpit view (2D and 3D cockpit) after the 3D scene and before the 2D cockpit overlay.
`CockpitGlassEffect` draws a thin overlay directly in front of the camera: a faint reflection with a streak that follows the
sun, fine dust and scratches that light up when looking towards the sun, a glare veil and halo, and impact cracks that appear
step by step with the damage level of the player aircraft.

## Cockpit metal (`EnhancedVirtualCockpit`, `EnhancedRenderer`)

With `[Video] cockpit_metal = 1` (default 0, needs `cockpit = 3d`) the flat grey surfaces of the 3D cockpit model get a procedural
brushed metal texture: streaks, panel seams and rivets. `EnhancedStrike::createVirtualCockpit()` returns an
`EnhancedVirtualCockpit` whose `drawModel()` switches `EnhancedRenderer::setMetalDetail()` on while the cockpit model is drawn.
`EnhancedRenderer::drawModelColorPass()` then runs the base colour pass and a second pass over the same flat coloured polygons
that multiplies the texture onto the picture (planar mapping along the dominant axis of the face normal, polygon offset, depth
test LEQUAL). Textured polygons are left alone. Pacific Strike cockpits are not affected.
## G-force vision (`GForceEffect`)

With `[Video] g_effects = 1` (default 0) `EnhancedStrike` draws a screen overlay in `afterFrameRendered()` in the first person views
(forward, left, right, rear and the free cockpit look) while the pilot is on board: a tunnel vision, a grey-out and a blackout
that never gets complete at high positive G, and a red-out at negative G. The G load of the player aircraft is low-passed (the body
reacts slowly: onset about 1.2 s, recovery about 0.7 s). `g_effects_threshold` (2..9, default 6) is the G load where the tunnel
vision starts, `g_effects_strength` (0..2, default 0.6) scales all effects. The grey-out is a grey veil with alpha, not a true
desaturation. For testing, `NEOSC_GTEST=9` in the environment forces a G load.

## HD cockpit textures (`EnhancedCockpit`)

`EnhancedStrike::createCockpit()` returns an `EnhancedCockpit`. With `[Video] hd_textures = 1` its `init()` replaces cockpit
images by PNG files from `./assets/hdtex/`. The file name is the first 8 characters of the image name plus its original size,
for example `FI6PIT1_70x121.png`. The replacement may have any larger size (RGBA, mipmapped) and is uploaded to the existing
GPU texture, the renderer is not touched. Without a matching file the original image is used. The console prints
`[enhanced] HD textures: N replaced`. Example files for the side consoles are in `resources/hdtex` (see `CREDITS.md`),
`stb_image.h` (public domain / MIT) is in `third_party`.

Not verified: images that the game rewrites later (marked dirty) would show the original again; none were observed.

## Water splash (`WaterSplashEffect`)
With `[Video] water_splash = 1` (default 0) shots and bombs that hit open sea no longer show the land explosion sprite. Each
frame `EnhancedStrike::afterCameraPlaced()` looks for new entries in `mission->explosions`. If all four vertices of the terrain
cell below are sea (`type == 0`), the explosion is marked finished and a splash is started: a ring wave on the water, soft spray
puffs and droplets that rise, fall back and fade out (about 1.3 s). Hits at the coast keep the normal explosion. Drawing happens
in `afterPlaneRendered()` once per frame. There is no splash sound, the original impact sound is unchanged.

## ESC options menu (`EnhancedGameEngine`, `GameMenu`, `EnhancedSettings`)
In `neosc_enhanced` ESC opens the same options menu on every screen (main menu, gameflow, conversations, flight); ALT+O opens it on
the DISPLAY page, and a joystick button can be bound to OPTIONS MENU. It replaces the game's own CONFIGURATION panel (the old
ALT+O panel), whose flight options are now the GAMEPLAY page. The menu picture is 480x300 and covers 88 % of the window height at a
whole-number scale; the main page and the confirmations use double size text. `EnhancedGameEngine` replaces the activity loop of
`GameEngine`: while the menu is open the screen below is frozen (its last picture is kept in a texture) and the activity does not
run, so a flight is paused and sounds are paused. Pages:

- CONTROLS: keyboard key and joystick button, hat or axis for each flight command. Click a cell and press the key or button (or move
  the axis), right click clears, DEFAULTS restores the core defaults. A key or button moves away from the action that had it. Axes:
  roll, pitch, throttle lever (10..100 %), rudder, look. Saved to `./assets/bindings.cfg` (`[Input] bindings_file`). Joystick
  bindings name the device by its index in SDL's list, so they survive a restart.
- DISPLAY: fullscreen and G-force vision only. The graphics have no options: `EnhancedSettings::load` forces the original game's
  graphics at their highest (8x MSAA, falling back to none if the card has no 8x; vsync, fog, 160 km view distance, clouds,
  gouraud terrain and objects, textures, highest level of detail) and switches every HD addition off whatever `config.ini` holds:
  HD F-16 model and its thrust flame, HD runways, terrain detail, water waves and splashes, sunlit clouds, the 3D cockpit, the HD
  cockpit images (`hd_textures`). The code for those is still there; only the switches are fixed.
- SOUND: music, effects and speech switches (the game's AUDIO screen) and music, effects and engine volume.
- GAMEPLAY, five tabs: SKILL (ROOKIE / VETERAN / ACE presets, which set the enemy skill and the options of the game's own presets,
  and a reset to the original values), FLIGHT (stalls, easy landings, midair collisions, show weapons, inverted stick pitch,
  throttle range), WEAPONS (unlimited ammunition, easy gun hits, targeting options), COCKPIT (pitch ladder, tapes, sun glare, G
  effects, radars) and CAMERAS (the camera options, mouse orbit and its inversion). They are the game's `SCGameOptions`, kept in
  `config.ini`; when the menu closes `EnhancedStrike::applyOptions` hands them to the flight in progress.
- Depending on the screen: SKIP SCENE / SKIP CONVERSATION / CLOSE NAV MAP / EXIT TO MAIN MENU (what ESC did there before), and in a
  flight QUIT MISSION (asks first). QUIT GAME asks first.

### VKB sticks
`applyVkbProfile` (`EnhancedGameEngine.cpp`) finds a VKB Gunfighter and a VKB Sim Gladiator NXT by the name SDL gives them and binds
the Gunfighter's X axis to roll and Y to pitch, the Gladiator's Y axis to the throttle and X (strafe) to the rudder. It runs at every
start, so the USB order does not matter, until an axis is assigned by hand in CONTROLS (`[Input] joystick_profile = custom`);
DEFAULTS in CONTROLS brings it back.

Every change is applied at once (`EnhancedSettings::apply`, and `EnhancedStrike::syncSettings` every frame of a flight) and written
to `./assets/config.ini` (a copy `config.ini.bak` is made on the first save).

`src/executables/menu_check` is a headless test: it runs the real game loop in a hidden window with the dummy audio driver and a
scripted input (ESC, clicks at fixed positions of the 480x300 picture, key presses), flies MISN-1A, checks menu state, settings,
bindings and the activity stack, and writes screenshots to `menu_shots/`. Run it from a folder with `./SC.DAT` and `./assets`; it
changes that folder's `config.ini` and `bindings.cfg`.

`GameUI` is a small immediate-mode UI in the look of the main menu: a panel of any size cut from the silver board of
`MAINMENU.PAK` (corners and edges from its clean margins), bevelled buttons with free text in `OPTFONT.SHP`, labels with whole-number
scaling and a cursor. It draws into a 480x300 palette picture (main menu palette), uploads it as one texture and draws it over the
finished frame. `NEOSC_UI_SHEET=NAME` shows all images of `DATA\FONTS\NAME.SHP` in the dialog (debug aid to look at the game's own UI art).


## Pacific Strike enhanced (`neops_enhanced`)
`src/executables/ps_enhanced` builds `neops_enhanced`: Pacific Strike like `neops`, but with the `EnhancedRenderer` and the `EnhancedScreen`, so the
renderer features that are switched in `config.ini` work there too (`cloud_shading`, `texture_filter`, `msaa`, `runway_texture`, ...).
`EnhancedPSGameFlow` flies the missions with an `EnhancedPSStrike` (derived from `PSStrike`), which has the mouse orbit of the external cameras (F2 chase, F7 target,
F8 missile camera) and the `engine_volume` setting. The orbit code is the `EnhancedOrbit<Base>` mixin (`EnhancedOrbit.h`), shared with `EnhancedStrike`
(`EnhancedStrike : EnhancedOrbit<SCStrike>`, `EnhancedPSStrike : EnhancedOrbit<PSStrike>`). The other effects of `EnhancedStrike` (exhaust, vortices,
smoke, glass, 3D cockpit, options screen) are not available in Pacific Strike. Run it like `neops`: from a folder with `./assets/PACIFIC.DAT` and `./assets/config.ini`.
