# Android app

OutRun as an ordinary Android app: an APK with its own icon, drawing straight to the screen. No root, no Termux, no
X server. It is the same game code as the Windows and Linux builds, at version 0.9.4.

Tested on **one phone**: a Samsung Galaxy A70 (Snapdragon 675, Adreno 612, 6 GB, Android 15). Most tests
were made with version 0.9.3b, a short one with 0.9.4. Everything said below about other phones comes from reading the code, not from trying them.

There is **no APK to download**, and there will not be one: the game's code is generated from your own `default.xex`
and ends up inside the APK. You build yours, from your own copy of the game, for yourself. Please do not share it.

## Will it work on my phone?

An Android app does not have to be rebuilt for each phone. One APK runs on every phone that meets what it was built
for, so if you own two suitable phones, build once and install twice. What decides:

| | Needed | If your phone differs |
|---|---|---|
| Processor | 64-bit ARM with ARMv8.2 (Cortex-A55/A75 or newer, about 2018 on) | Older 64-bit processor: rebuild everything with `ARM64_FLAGS="-march=armv8-a+crypto"`. 32-bit only: not possible |
| Android | 11 or newer | Older: not possible as it is |
| Graphics chip | Qualcomm Adreno 6xx or 7xx, which the bundled driver (Turnip) handles | See the next section |
| Speed | The A70 needs Render Scale 50% | See [TUNING.md](TUNING.md) |
| Memory and storage | Tried with 6 GB of memory. The APK is about 60 MB, plus your game files | |
| Controls | A gamepad, or the touch controls below | |

### Phones without a Qualcomm Adreno chip (Mali, Xclipse, PowerVR)

Nobody has tried one. The app then uses the phone's own Vulkan driver; it chooses by itself, and you can leave out
`build-turnip.sh`. That driver must offer Vulkan 1.2 with `bufferDeviceAddress`. The game's textures are in the BC
(DXT) formats, which many Mali chips cannot read: for those, add this line to `outrun.toml`, which unpacks the
textures at the cost of memory:

```
gpu_native_bc_textures = false
```

An Adreno chip that Turnip does not know (5xx and older, or a very new one) needs the same: delete
`apk/lib/arm64-v8a/libvulkan_freedreno.so` before `make-apk.sh`, and the phone's own driver is used.

## Touch controls

<img src="screenshots/phone-landscape.jpg" alt="Sideways, full screen, with the touch controls" width="100%">

<img src="screenshots/phone-portrait-4-3.jpg" alt="Upright, 4:3" width="240"> <img src="screenshots/phone-portrait-16-9.jpg" alt="Upright, 16:9" width="240">

| | Sideways | Upright |
|---|---|---|
| Picture | fills the screen, or 16:9 in the middle | at the top, 4:3 or wide |
| Steering | arrows on the left | arrows on the left, a little higher than the pedals |
| Pedals | on the right; the large one accelerates | the same |
| Other buttons | view and pause, top right | view, pause and the 4:3 / wide switch, under the picture |

- Choose **Automatic** gears: there are no gear buttons.
- In the menus the controls become a D-pad, A and B. Touching a line of the menu works too.
- To fill a wide screen held sideways, set **Aspect Ratio** to Auto or 21:9 in the Graphics menu. It takes effect at the
  next start.
- The switch goes between 4:3 and the wide picture chosen in that menu: 16:9, or 21:9 for example. It works at once,
  without a restart, and is remembered. It only exists upright: with 4:3 chosen, the picture becomes wide when you turn
  the phone sideways, and 4:3 again when you turn it back. The game always draws the wide picture; for 4:3 the app shows
  the middle of it, which is what the game's own 4:3 shows, and the race display moves in (`ultrawide::Crop` in
  `src/ultrawide.cpp`).
- A connected gamepad hides the controls. A touch brings them back.
- Leaving a race (Home, the notification shade, screen off) opens the game's pause menu, and the race waits for you.

## Build it

On an x86-64 PC with Ubuntu 24.04 (WSL works) and clang 20. The scripts are in `tools/android` and use the folders of
[LINUX.md](LINUX.md) under `~/outrun` (another place: `OUTRUN_ROOT`). `JOBS` sets the number of parallel jobs.

You need:

- your own OutRun Online Arcade package (title ID 58410968, title update 0.0.1.5);
- the Android NDK r28c for Linux, with `ANDROID_NDK` set to its folder;
- the Android SDK with `platforms;android-35`, `build-tools;35.0.0` and `platform-tools`, with `ANDROID_HOME` set;
- a JDK (17 or newer), CMake, Ninja, Meson (1.6 or newer), `python3-mako` and `python3-yaml`.

1. **Sources.** `rexglue-sdk` and `game` as in LINUX.md, with this repository as `game`. Then:
   - on the SDK, after the patches LINUX.md lists: `sdk-old-kernel.patch`, `sdk-commit-without-maps.patch`,
     `sdk-arm64-barriers.patch`, `sdk-android.patch`, `stereo-downmix.patch`;
   - on Plume, after `plume.patch`: `plume-android.patch`.
2. **Your game files.** `python3 tools/extract_stfs.py <your package> <assets folder>`.
3. **The game's code.** `tools/linux-arm64/build-sdk.sh host` builds the PC's `rexglue` tool; then, in `game`,
   `rexglue codegen outrun_manifest.toml` writes the C++ from your `default.xex`.
4. **Compile.** The first three do not depend on each other:

   ```
   tools/android/build-sdk.sh      # the runtime
   tools/android/build-dxc.sh      # the shader compiler
   tools/android/build-turnip.sh   # the graphics driver (Adreno only)
   tools/android/build-game.sh     # the game, after the others
   ```
5. **Pack and sign.** `tools/android/make-apk.sh` writes `~/outrun/apk/outrun.apk`. The first run makes a signing key,
   `outrun-apk-key.p12`: keep it, or Android refuses your next version as an update.

`build-game.sh` also downloads [ncnn](https://github.com/Tencent/ncnn), which the original's AI texture upscaler uses. To
build offline, get tag 20261020 with its `glslang` submodule and add `-DOUTRUN_NCNN_SOURCE=<folder>` to its `cmake` line.

After a change in the game, only `build-game.sh` and `make-apk.sh` run again.

## Install it

1. On the phone, turn on **Developer options → USB debugging** and plug it into the PC.
2. `tools/android/install.sh <assets folder>` installs the app and copies your game files into its private folder. No
   root is needed: the APK is marked debuggable, which lets `adb` write there (`run-as`).
3. Pair the gamepad and open **OutRun**.

For an update, run `install.sh` without the folder. Saves and settings stay. Uninstalling the app deletes them.

The app starts with the options for slow phones of `tools/linux-arm64/phone.toml`. In the game, set **Render Scale** to
50% first and go up from there.

## If something goes wrong

- **It closes at once, or stays black:** `adb logcat -s OutRun` shows the game folder and which graphics driver was
  taken. `adb shell run-as outrun.recomp cat files/game/console.txt` shows the rest; the game's logs are in
  `files/game/logs`.
- **Trying a setting:** `NAME=value` lines in `files/game/env.txt` are set before the driver starts, for example
  `TU_DEBUG=gmem` (the app uses `sysmem`, 13 % faster on the Adreno 612; larger chips may differ).
- **Judging smoothness:** the game's FPS counter counts the pictures it hands over, not those the screen shows. Android's
  own count is `adb shell dumpsys SurfaceFlinger --timestats`.

## How it works

- `src/android_start.cpp`: the game folder, the driver, and the threads. The system's Vulkan loader asks for a driver by
  the phone's name; that one call is redirected, in this process only, to the Turnip library in the APK. The system's
  own swapchain stays on top, and nothing on the phone is modified.
- The drawing thread keeps the fastest cores; every other thread goes to the others.
- The 3D picture is handed to Android at the size it was drawn, and Android stretches it. That
  took the start of a race from 20-23 FPS to 27 at 50 %, before the other changes.
- `patches/turnip-kgsl-priority.patch`: Turnip ignored queue priorities on Qualcomm's kernel driver, so finished
  pictures waited behind the next scenes. The queue that shows them now goes first.
- `patches/sdk-android.patch`: the window, fibers without `makecontext`, the missing pieces of C++20, no robust
  mutexes, and releasing the screen in the background (the game pauses and comes back).
- `patches/sdk-commit-without-maps.patch` and `src/vertex_locations.h` are described in
  [LINUX-ARM64.md](LINUX-ARM64.md).

## Speed

See [TUNING.md](TUNING.md) for the measurements on the Galaxy A70 and how to find your own settings.

The measured app was compiled with a profile recorded on the phone, which is not published as it comes from the game's
code. Without one, expect somewhat less; the difference was not measured. To use your own, pass clang's
`-fprofile-use=...` in `GAME_FLAGS`.

## Not tested

- Version 0.9.4 beyond the menus and short races, sideways and upright.
- The **Textures** card (AI upscaling, texture packs): it is compiled in, nobody tried it on a phone.
- Any phone other than the A70, and any graphics chip other than the Adreno 612.
- `install.sh`: on the test phone the files were copied another way, with root.
- `make-apk.sh` with Google's own SDK tools: it ran here with stand-ins for some of them.
- The pause when you leave a race, with a real gamepad connected or in a multiplayer race.
- Multiplayer. **Check for Updates** looks at the PC downloads and is no use here.
