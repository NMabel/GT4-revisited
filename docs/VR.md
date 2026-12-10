# VR headsets (Meta Quest, PC VR)

GT4 Revisited runs in a VR headset through the shared engine's OpenXR layer (`engine/gt3r/src/xr`, its
`docs/dev/VR.md` has the session, the swapchains, the colours, the controllers and the runtimes in detail). The game's
menus, movies, replays and the app's own pages show on a large virtual screen in front of the player; while the player
drives, the race is drawn in stereo from the tracked head, with the race's display on a panel in front of the car.

Only builds with `GT3R_XR` have it: the Meta Quest app (`-Pquest`, [android/README.md](../android/README.md)) and a
desktop build configured with `-DGT3R_XR=ON`. Every other build compiles none of it.

## Status

| | |
|---|---|
| Linux + Monado's simulated headset | ✅ the session starts, frames go out, the menus and the app's pages show on the screen (pictures of the canvas: Settings, the opening movie); stereo races in the chase view, the in-car view (the mirror and the display on the panel) and at night (Route 5: the lamps' glows in each eye), the eyes offset from each other; the own car's body round the in-car view sits the player in the car's driver's seat (the NSX-R: on the right) |
| macOS (a build with `GT3R_XR=ON`) | ✅ compiles; with no OpenXR runtime it opens the normal window (its pictures are the flat build's, byte for byte) |
| Meta Quest 3 / 3S / Pro / 2 (`-Pquest`) | ⚠️ the APK builds (debug, and release signed with the phone APK's key; the release's `gt4r-quest.apk`, job `package-quest`); not run on a headset. Nothing here is checked on a Quest: the frame rate, the controllers, the pointer, the system's menu over the game |
| Camera shake (experimental) | ⚠️ the in-car view's shake in a headset ([Camera shake](#camera-shake-experimental)): its feel is not yet judged on a headset |
| PC VR (Quest Link, SteamVR) | ⚠️ the release's `gt4r-windows-x64-vr.zip` (job `package`, with `openxr_loader.dll`), not yet built on Windows; the engine's runtime choice and the window's mirror are in, untried here |

## How it works

```
App::init      xr_start (app_xr.cpp): the 3D device made through OpenXR when a headset is there ([vr] enabled), its
               session (canvas, eyes, controllers); without one the window as always
App::iterate   xr_begin_frame: the session's events (the system's menu over the game pauses a race the player
               drives: SDL_EVENT_DID_ENTER_BACKGROUND to the top screen), the wait for the headset's frame, the
               step by its display times
               xr_input: the controllers into the engine's virtual pad, the right controller's pointer into the
               page as the mouse's events (not while driving), Recenter view
               the frame drawn into the session's canvas (1280 x 720: the 640 x 360 UI at 2x)
               RaceScreen: render_eyes in a stereo frame (below)
               SDL_RenderPresent, then the session's end_frame: the canvas (or the eyes and the panel) to the headset
```

**The race in stereo** (`race_vr.cpp`; the race's hook in `screen_race.cpp` `Race::render`). Only the car's own views while
the player drives (`Race::stereo_seat`): the opening shots, the trackside and pit cameras, replays, demonstrations, B-spec, the
menus' scene, a test's end and the split screen stay on the virtual screen. The headset's seated space (its origin at the head
when centred) is placed at the race camera's eye:

| View | Placement |
|---|---|
| In-car (mount 0) | the car's camera point with the car's attitude (`[vr] level_horizon`: its heading only); the seat moved from there by `seat_side`, `seat_forward`, `seat_height`; looking back turns it half round |
| Roof, bumper | the camera's point with the car's attitude |
| Chase, far chase | the camera's eye, level, along the camera's lagged heading (looking back included) |

The camera's own nod, shake and sideways look are left out: the head does them. The optional camera shake below is the
headset's own, applied in the in-car view only. The pad's right stick look is off in a
headset (`vr::head_looks`). Each eye's view is that placement times its tracked pose; its lens the eye's own off-centre
frustum.

`RaceWorld::render_eyes` (`race_world.cpp`) collects the scene once from the head (`collect`: the course's lists and fades,
the cars and their levels of detail, the smoke, the cars' reflection picture) and draws each eye into its canvas with
`draw_view`, the flat view's own second half: the road's reflection buffer, the sun's glare and the lamps' glows per eye
(their frustum), the picture's grade. The sky and the sun's disc are drawn round each eye, not round the head (a dome tens of
metres across centred between the eyes would stand that near in stereo). The cars' reflections are looked up from the race
camera's view (`DrawOptions::reflection_view`), so turning the head does not turn them. The canvas, cleared transparent,
then takes the race's display and the in-car view's mirror as on a screen: the engine shows it as the panel in front.

`[vr] car_body = on` draws the own car's body round the in-car view; `seat_side = car` sits the player where the car's
driver sits (its figure's seat in the car file's cockpit record, `race::posture::Cockpit::seat`, +x to the right; the
NSX-R's is on the right). GT4's car bodies have a plain dark cabin, so the body is off by default, as in the engine's game.
The engine's `car_windows` (its game's tinted glass) has nothing to do here.

## Settings ([vr] in config.ini, Settings > Display in a headset build)

The engine's `xr::Settings` (its docs/dev/VR.md "Settings"): Races (on the screen / in 3D), In-car view (turns with the car /
level horizon), Your car in the in-car view, Steering (thumbstick / both grips as a wheel) and its rotation, the screen's and
the race display's size and distance, In-car seat (middle, left, right, the car's driver's) and how far aside, the seat's
height and reach, the refresh rate, the eyes' resolution, Recenter view (F9). On a PC with more than one kind of VR software,
Headset software. In a headset the display's rows a headset decides (Screen, VSync, Frame rate, Gamma, 3D resolution, Dynamic
resolution) show "The headset's".

## The desktop window in a race

While the race is in stereo, the computer's window shows the left eye's picture under the race display. An eye's lens is
off centre: it sees further to the outside than toward the nose (a Valve Index's left eye: 57 degrees to the left, 46.5 to
the right), so the middle of its picture is turned toward that eye's side, about 14 degrees on that headset. **Settings >
Views & replays > VR > Crop** (`[vr] window_crop`, on by default) centres the window on where the head looks instead: it
shows the widest view about the head's forward direction that the eye's picture holds, at the window's shape, from the
headset's own lens each frame (a headset with angled screens included). Recordings of the window then look straight
ahead, as the driver does. The eye is still the left one, so very near things (the dashboard, the wheel) stand a little
to the side, by half the distance between the eyes; Off shows the eye's whole picture as before.
The crop is the engine's (`xr::Session::set_mirror_centered`); with an engine without it the row reads "needs a newer
engine" and the window shows the eye's whole picture.

## Camera shake (experimental)

An optional shake of the in-car view, in a headset, for a more vivid, dramatic drive. It is
off by default and can be turned off at any time. It is one setting for both: Settings > Views & replays > **Camera shake**
(tagged Experimental) opens its page. **Caution: a moving view may cause eye strain or nausea. Use it with care, start with Subtle, and turn it
off if you feel unwell.**

What the player sees: the whole view (both eyes together) turns by a few tenths of a degree, at most 3 degrees an axis:

- **Road sway**: slow wobbles that grow with the square of the speed;
- **Engine vibration**: a fine buzz that rises with the rpm, surges while the rpm climbs and is strongest at the top;
- **Bumps, kerbs and landings**: a short, springy kick when a wheel's suspension jumps away from its own average, when the
  car lands after all four wheels left the ground, and at a gear change. Below about 15 km/h there are no kicks.
- **Settle on straights**: on a straight at a steady speed the sway and the buzz calm down, and they come back in a bend,
  under braking, on a hard climb of the rpm or after a kick.

Hits against walls and cars add nothing: the in-car view's own jolt already shows them. The shake is drawn into each eye's
picture; the pose the headset gets stays the player's real head, so the shake does not fight the headset's own
correction. It is stepped once per race step (`race/vr_shake.h`, `Race::vr_shake_`) and turns the seated space about the
head's centre (`vr::race_eyes`). Chase, roof and bumper views, replays and the virtual screen do not shake.

### Settings

Settings > Views & replays, "Camera shake (experimental)" (under Races), and `[vr]` in config.ini. Every value but `shake` is a percent; a change
in the menu applies at once, also during a race.

| Key | Row | Range (default) | What it does |
|---|---|---|---|
| `shake` | Camera shake | `off` / `on` (`off`) | Turns the whole shake on or off. |
| `shake_head` | Shake strength | 0 .. 200 (60) | Multiplies everything below at once. |
| `shake_sway` | Road sway | 0 .. 200 (60) | Size of the slow wobble. It grows with the square of the speed, so it is mostly felt fast. |
| `shake_engine` | Engine vibration | 0 .. 200 (60) | Size of the buzz (9 .. 24 Hz, with the rpm). It is larger with the throttle open, up to 2.5 times while the rpm climbs fast and 1.4 times at the top of the rpm. |
| `shake_bumps` | Bumps, kerbs and landings | 0 .. 200 (60) | Size of the kicks from a jumping suspension, a landing and a gear change. |
| `shake_speed` | Shake speed | 30 .. 200 (50) | Pace of the whole shake: the sway, the buzz (at most 28 Hz) and how fast a kick rings out. The sizes stay the same. |
| `shake_variation` | Variation (randomness) | 0 .. 100 (50) | 0: a drive shakes the same way each time. Higher: the sway becomes a random wander, the sway's size drifts (about 0.3 .. 1.6 times) and the buzz's too, each kick gets its own strength (up to ±50 %) and direction. |
| `shake_settle` | Settle on straights | 0 .. 100 (65) | How much of the sway and the buzz goes away on a straight at a steady speed. From 65 the buzz is gone there. 0: no settling. |
| `shake_settle_speed` | Settle speed | 50 .. 200 (100) | How fast it calms (about 1 s at 100) and wakes again (about 0.15 s). |
| `shake_corner` | Cornering sensitivity | 50 .. 200 (100) | How small a bend (steering, turn rate, side force) is enough to wake the settled shake. |
| `shake_custom_head`, `_sway`, `_engine`, `_bumps` | Shake preset: User 1 | 0 .. 200 | The four sizes of User 1 (below). Written by the game; absent until sizes of no preset have been set. |
| `shake_user2_head`, `_sway`, `_engine`, `_bumps` | Shake preset: User 2 | 0 .. 200 | The same for User 2. |

### Presets

A preset sets the four sizes at once (Shake strength, Road sway, Engine vibration, Bumps, kerbs and landings):

| Preset | Sizes | Feel |
|---|---|---|
| Subtle | 60, 60, 60, 60 | a light hint of the road and the engine; the place to start |
| Bumps and shifts | 100, 0, 0, 100 | no sway and no engine buzz: only the kicks of bumps, kerbs, landings and gear changes |
| User 1, User 2 | yours | the sizes you set by hand (below) |

- **In the menu:** Shake preset, left or right. Camera shake must be On.
- **During a race:** the settings page cannot be opened in a race, so **F2** steps through Off, Subtle, Bumps and shifts,
  User 1 and User 2 (those that are saved) and Off again. The choice shows on the
  race's notice line and is kept in config.ini.
- **Fine-tuning:** pick the nearest preset, then move any size slider: the sizes are kept as **User 1** (or **User 2** when
  User 1 is taken) and the preset row shows it. A preset never changes Shake speed, Variation or the settling, so those stay as
  tuned when switching presets.
- **Your presets are remembered:** there are two slots. Moving a size slider while Subtle or Bumps and shifts is chosen
  fills the first free slot (the second, once both are taken). Moving one while User 1 or User 2 is chosen changes that
  slot. Choosing another preset does not erase them.

### Tuning

- **Too much overall, or any discomfort:** lower Shake strength first, or go back to Subtle. Off is one F2 press away.
- **Too busy or frantic:** lower Engine vibration or Shake speed; raise Settle on straights.
- **Kerbs and landings too weak or too strong:** Bumps, kerbs and landings alone; Bumps and shifts keeps only those.
- **Quick jolts instead of rolling motion:** raise Shake speed (100 % is the shake's natural pace). Lower it for longer,
  rolling motion; very slow paces (30 .. 40 %) are the likeliest to cause nausea.
- **Feels repetitive or mechanical:** raise Variation (100 % wanders freely); 0 % repeats the same motion each drive.
- **Shake on long straights is tiring:** raise Settle on straights toward 100 %, or lower Cornering sensitivity so only
  real bends wake it.
- **Shake fades too late or comes back too slowly:** raise Settle speed.

## Building

Quest: `android/fetch-sdl.sh --xr`, then `./gradlew assembleDebug -Pquest` in `android/` (app-quest-debug.apk; the same
application id as the phone app: `org.gt4revisited.gt4r`, and a debug build's `org.gt4revisited.gt4r.debug`).

Desktop: `cmake -S . -B build-xr -DGT3R_XR=ON` (SDL's development branch at the engine's pinned commit; a local copy with
`-DFETCHCONTENT_SOURCE_DIR_SDL3=<path>`). Windows also gets the Khronos OpenXR loader next to `gt4r.exe`, and the package
(`cmake --install`) carries it.

Release packages (`.github/workflows/build.yml`, docs/BUILDING.md "Making a release"): `gt4r-quest.apk` and
`gt4r-windows-x64-vr.zip`. A VR build's **Download update** fetches its own package, never the flat one.

## Testing without a headset

Linux with Monado's null compositor and simulated headset (the engine's docs/dev/VR.md "Testing"), e.g. in a VM:

```bash
sleep 900 | XRT_COMPOSITOR_NULL=1 SIMULATED_ENABLE=1 monado-service &
```
```bash
XR_RUNTIME_JSON=/usr/share/openxr/1/openxr_monado.json GT3R_VR_EYE_SIZE=720 GT4R_DATA_DIR=<scratch> SDL_AUDIODRIVER=dummy GT4R_RACE="course=r_apricot,car=nsx_r_02,view=in,drive=auto,skip=600" xvfb-run -a build-xr/gt4r <gt4 iso> --screen race --shot-frame 300 --shot out.png
```

In a stereo frame `--shot` writes the canvas (the display over transparency) and `out-eyes.png`, the two eyes side by side.

## Open items

- Everything on a real headset: the Quest's frame rate (the race draws each eye through `View3D::draw`, with its composite
  pass, where the engine's game renders straight into the eye's image), the controllers' layout and the pointer on the game's
  menus, the system's menu pausing a race.
- The race's pause and results pages take no pointer (the engine's race menus aim the ray at the panel; ours read the pad).
- The online race's car names are placed for the flat view.
