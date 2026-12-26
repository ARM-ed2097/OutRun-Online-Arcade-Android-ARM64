# Guide for agents

You are helping someone build and tune this game for **their** ARM64 device. This page tells you what to check, in
which order, and where things are. The details are in the pages it links to.

The project: OutRun Online Arcade (Xbox 360) recompiled to native code. This repository is a fork of
[CaiusCodes' PC port](https://github.com/CaiusCodes/Outrun-Online-Arcade-XBLA-PC-Recomp) that adds an Android app and
more for ARM64. It follows version 0.9.4. The one device it was tuned on is a Samsung Galaxy A70, with version 0.9.3b.

## Rules

1. **The person needs their own copy of the game** (title ID 58410968, title update 0.0.1.5). Do not look for one.
2. **Never publish** the APK, a built executable, `generated/default`, `default.xex`, `assets` or a compiler profile
   recorded from the game. They hold the game's code or files. `.gitignore` covers the usual places only: read
   `git status` before each commit.
3. **Never uninstall the Android app to fix something.** Uninstalling deletes the saves and the game files. Update it
   with the same signing key instead.
4. **Say what was measured and what was not.** Only the Galaxy A70 has been tested.
5. Ask before rooting, flashing, changing system settings or replacing a driver. Nothing here needs it.

## 1. Identify the device

| | Android (`adb shell ...`) | Linux board |
|---|---|---|
| Processor | `cat /proc/cpuinfo` (`CPU part`, `Features`) | `lscpu` |
| Fast and slow cores | `cat /sys/devices/system/cpu/cpu*/cpufreq/cpuinfo_max_freq` | the same |
| Graphics chip | `dumpsys SurfaceFlinger \| grep GLES` | `vulkaninfo --summary` |
| System | `getprop ro.build.version.sdk` (30 or more) | `ldd --version` (glibc 2.39 or more) |
| Memory page | `getconf PAGE_SIZE` | `getconf PAGESIZE` |
| Kernel | `uname -r` | `uname -r` |

## 2. Check that it can run

Stop and tell the person if one of these fails. Tuning does not fix them.

| Needed | Why | If it is missing |
|---|---|---|
| 64-bit ARM | the only ARM target | no way around it |
| ARMv8.2 with `asimdhp`, `asimddp`, `aes` in `Features` | default compiler flags | set `ARM64_FLAGS` for **every** build script: `-march=armv8-a+crypto`, or `-march=armv8-a` when `aes` is missing (Raspberry Pi 4). Untested |
| Vulkan 1.2 with `bufferDeviceAddress` | shader constants | the native renderer does not start |
| `runtimeDescriptorArray`, `descriptorBindingPartiallyBound`, `descriptorBindingVariableDescriptorCount`, through `VK_EXT_descriptor_indexing` | the renderer keeps its textures in unbounded arrays | renderer work: `RenderDescriptorSetBuilder` in `src/native_gpu.cpp`, and XenosRecomp's `shader_common.h` |
| `textureCompressionBC` | the game's textures are DXT | `gpu_native_bc_textures = false` in `outrun.toml` (more memory) |
| 4 KB memory pages | guest memory protection works in 4 KB steps | use a 4 KB kernel. 16 KB pages have only been worked on for macOS ([MACOS.md](docs/MACOS.md)) |

## 3. Choose the route

| Device | Read | Graphics driver |
|---|---|---|
| Android 11+, Adreno 6xx or 7xx | [ANDROID.md](docs/ANDROID.md) | Turnip, packed in the APK |
| Android 11+, another chip | [ANDROID.md](docs/ANDROID.md), without `build-turnip.sh` | the phone's own. Untested |
| ARM64 board with Linux | [LINUX-ARM64.md](docs/LINUX-ARM64.md) and [ARM-BOARDS.md](docs/ARM-BOARDS.md) | Mesa. Untested |
| PC, Steam Deck, Mac | the [original project](https://github.com/CaiusCodes/Outrun-Online-Arcade-XBLA-PC-Recomp) | |

On a phone, prefer the app to the Linux build in Termux: on the A70 the menus reached the screen at about 31 FPS
through the X server, and at 60 in the app.

## 4. Build

Build on an x86-64 PC with Ubuntu 24.04 (WSL works), not on the device. In short:

1. Fetch ReXGlue v0.9.0 (`3eb9b51`), Plume and XenosRecomp, and apply the patches **in the order the route's page
   gives**. [patches/README.md](patches/README.md) says what each one is for.
2. Import the person's game files, then generate the C++ with `rexglue codegen outrun_manifest.toml`. The tool must
   include `sdk-arm64-barriers.patch`. Without it the code compiles but lacks its memory barriers.
3. Run the scripts of `tools/android` or `tools/linux-arm64`.

After a change in `src`, only the game is rebuilt. After a change of `ARM64_FLAGS`, rebuild everything.

## 5. Tune

Start from `tools/linux-arm64/phone.toml` and Render Scale 50%, then follow [TUNING.md](docs/TUNING.md). First find
out what limits the device, because the remedies differ:

- **The graphics chip** (busy near 100%): Render Scale, anti-aliasing, picture width.
- **The drawing thread** (one core full, graphics chip not busy): `gpu_native_trust_static`, reflections, thread
  placement. A lower resolution changes nothing.
- **Neither, yet it is not smooth:** pictures are lost on the way to the screen. Look at the display path.

Change one thing at a time, and measure in a race. Menus run at 60 on almost anything.

## 6. Where things are

| | |
|---|---|
| Android start, driver choice, thread placement | `src/android_start.cpp` |
| Touch controls: layout and drawing | `android/java/outrun/recomp/TouchControls.java`, `TouchPad.java` |
| Touch controls: link to the game | `src/android_touch.cpp` |
| Renderer and its settings (`REXCVAR_DEFINE`) | `src/native_gpu.cpp` |
| Graphics menu, saved settings | `src/pc_menu.cpp`, `src/pc_settings_store.cpp` |
| Aspect ratios and HUD position | `src/ultrawide.cpp` |
| Vertex inputs above 15 | `src/vertex_locations.h` |
| Settings for slow devices | `tools/linux-arm64/phone.toml` |
| Compiler flags for the processor | `env.sh` in `tools/android` and `tools/linux-arm64` |

On the phone everything is in the app's private folder, `files/game`: `outrun.toml` (options), `pc-settings.toml`
(what the menu saves, and it wins over `outrun.toml`), `env.txt` (variables for tests), `logs`, `userdata` (saves).
Read it with `adb shell run-as outrun.recomp`. Copy `userdata` and `pc-settings.toml` before any test.

## 7. Follow the original project

The commits of this fork sit on top of the original's `main`. To take a new version, fetch the original, merge its `main`
(`git merge`, not a rebase: others may have copies), then build and check that the app starts before pushing. What to
expect:

- `README.md`: our part ends at the line `<!-- The original README starts here -->`. Everything under it is the original's:
  never edit it here, so that it merges by itself.
- Changes that also help the PC version belong in the original project: propose them there, one subject per pull
  request, from a branch cut from its `main`.
- When the original takes one of our changes, keep its version.

## 8. Known traps

- **The game's FPS counter counts pictures made, not pictures shown.** Check with
  `dumpsys SurfaceFlinger --timestats` on Android.
- Another game or emulator left open in the background takes its share of the graphics chip. Close it before measuring.
- On the start line the countdown runs out after about 90 seconds and the game returns to the menus.
- `gpu_native_frame_stats` slows the game when `gpu_native_long_frame_ms` is left at its default. Set it to `2000.0`.
- Render Scale 37.5% and 40% draw tyre smoke as blocks. Stay on 25, 50, 75 or 100.
- Black flicker in one kind of object only: compare `maxVertexInputAttributes` with the shader's inputs.
- Freezes of 0.1 to 0.25 s with each sound effect: `sdk-commit-without-maps.patch` is missing.
- Exit Game freezes on a kernel older than 4.17: `sdk-old-kernel.patch` is missing.
- An endless wait at the start on Linux: no sound output could be opened.

## 9. When you are done

Give the person the device, system and driver version, the settings kept, the frame rate shown on screen in a race with
how it was measured, and what was not tested. If the device is new, add a row to the table in
[TUNING.md](docs/TUNING.md).
