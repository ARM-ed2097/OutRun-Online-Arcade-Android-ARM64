# Tuning for your device

How to find good settings on a phone or an ARM board, with the Samsung Galaxy A70 as the worked example. For building,
see [ANDROID.md](ANDROID.md) or [LINUX-ARM64.md](LINUX-ARM64.md).

## The short version

1. Start with Render Scale 50% and Anti-aliasing 2x (**Help & Options → Graphics**).
2. Drive one full race, not only the menus.
3. Smooth with room to spare: raise Render Scale to 75%, then 1x. Not smooth: follow the steps below.

## The Galaxy A70

Snapdragon 675 (2 fast Cortex-A76 cores and 6 slow Cortex-A55), Adreno 612, 6 GB of memory, Android 15, Turnip driver
from the APK.

Pictures shown on screen (`SurfaceFlinger --timestats`), 12 seconds at full throttle on the first stretch of Palm
Beach, 25 December 2026, version 0.9.3b, with no other app at work:

| Render Scale | Anti-aliasing | Held | Picture | 3D drawn at | On screen | Graphics chip |
|---|---|---|---|---|---|---|
| 25% | 2x | upright | 16:9 | 320x180 | 58.4 FPS | 61% at 550 MHz |
| 50% | off | upright | 16:9 | 640x360 | 56.2 FPS | 92% at 745 MHz |
| **50%** | **2x** | upright | 16:9 | 640x360 | **56.0 FPS** | 99% at 745 MHz |
| **50%** | **2x** | sideways | 16:9 | 640x360 | **51.0 FPS** | 99% at 745 MHz |
| **50%** | **2x** | sideways | full screen, 20:9 | 800x360 | **46.5 FPS** | 99% at 745 MHz |
| 75% | 2x | upright | 16:9 | 960x540 | 31.3 FPS | 99% at 745 MHz |
| 1x | 2x | upright | 16:9 | 1280x720 | 19.8 FPS | 99% at 745 MHz |
| 1x | 2x | sideways | full screen, 20:9 | 1600x720 | 15.9 FPS | 99% at 745 MHz |

- One run each. A repeat of the third row gave 56.2 FPS.
- Version 0.9.4, 26 December 2026, one run with the settings of the fourth row: 49.0 FPS.
- Over two complete races of four minutes at 50%, 2x, 16:9, the game's own counter averaged 49 FPS. Its slowest
  two-second stretch was about 34.
- Anti-aliasing 2x costs almost nothing at this size.
- The same picture runs about 5 FPS faster upright than sideways, where it is shown larger and under the controls. The
  cause was not looked into.
- **Close other games first.** With an emulator left running in the background, the two sideways rows at 50% fell to
  48.5 and 43.8 FPS.
- The battery stayed under 27 °C over the short tests. Long sessions were not measured for heat.

**Settings kept:** Render Scale 50%, Anti-aliasing 2x, Texture Filtering 2x, V-Sync off, Frame Rate 60, plus the
options of `tools/linux-arm64/phone.toml`.

## Find what limits you

| What you see | The limit | What helps |
|---|---|---|
| Graphics chip near 100% busy | graphics chip | Render Scale, anti-aliasing, a narrower picture |
| One core full, graphics chip not | the drawing thread | the options for slow processors |
| The game counts 60 but the screen shows less | the way to the screen | the app rather than an X server |
| Short freezes on events | not speed | [the traps in AGENTS.md](../AGENTS.md#7-known-traps) |

On a Qualcomm phone with root, `/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage` gives the load of the graphics chip.
Without root, compare 50% with 25%: if the frame rate rises clearly, the graphics chip was the limit.

On the A70 both limits exist. Open stretches of road wait for the graphics chip. Dense ones, with 1200 to 1400 draws a
frame, wait for the drawing thread, and there a lower Render Scale gains nothing.

## Settings, by what they save

### Graphics chip

| Setting | Where | Notes |
|---|---|---|
| Render Scale | Graphics menu, restarts the game | By far the strongest. 25, 50, 75% or 1x and up |
| Anti-aliasing | Graphics menu, live | 2x costs almost nothing on the A70 |
| Aspect Ratio | Graphics menu | Auto fills a 20:9 screen and draws 25% more pixels than 16:9 |
| `TU_DEBUG` | `env.txt` | Adreno only. The app uses `sysmem`, 13% faster than the driver's own choice on the Adreno 612. A larger chip may prefer `gmem` |

### Processor

These go in `outrun.toml`. `phone.toml` sets them all.

| Setting | A70 | Effect |
|---|---|---|
| `outrun_big_little` | `true` | The drawing thread gets the fast cores. No effect when all cores are alike |
| `gpu_native_trust_static` | `8` | Unchanged geometry is checked every 8 frames instead of at each draw |
| `outrun_reflection_update` | `1` | Car reflection faces redrawn each time, out of 6 |
| `outrun_reflection_every` | `2` | How many frames between two updates |

On a faster processor, return the reflections to `6` and `1` first: that is the change you see.

### Memory

`gpu_native_bc_textures = false` is for graphics chips that cannot read DXT textures. It takes more memory and saves
nothing, so leave it alone otherwise.

### At build time

- `ARM64_FLAGS`: the default suits a Cortex-A76. For a newer processor, change `-mtune`, for example
  `-mtune=cortex-x1`. Keep the features after `-march` to what the device has.
- A profile of your own races (`-fprofile-use=...` in `GAME_FLAGS`). The A70 build uses one. It is not published, as it
  comes from the game's code.

## Measure properly

- **In a race, on the same stretch.** Menus reach 60 on almost anything. The first 8 seconds on the start line are
  slower, and after about 90 seconds there the game returns to the menus.
- **What the screen shows,** on Android:

  ```
  adb shell dumpsys SurfaceFlinger --timestats -clear -enable
  (drive for 15 seconds)
  adb shell dumpsys SurfaceFlinger --timestats -dump
  ```

  Look for the layer named after the app. `present2present` shows how evenly the pictures come: at 60 FPS nearly all
  are at 16 ms.
- **What the game makes:** `gpu_native_frame_stats = 120` writes the average, median and longest frame time to the log
  every 120 frames. Set `gpu_native_long_frame_ms = 2000.0` with it, or the measurement itself slows the game.
- **One change at a time,** held the same way, at the same temperature, and with no other app at work. On a Qualcomm
  phone with root, `gpu_busy_percentage` must read about 0 before the game starts.

## Results by device

| Device | Graphics | System | Render Scale | Race, on screen | By |
|---|---|---|---|---|---|
| Galaxy A70 | Adreno 612, Turnip | Android 15 | 50%, AA 2x | 46 FPS full screen, 51 FPS in 16:9, 56 FPS upright | this project |

Tried another one? Add a row.
