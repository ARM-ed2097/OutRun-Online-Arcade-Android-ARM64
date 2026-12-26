# OutRun Online Arcade on Android and ARM64

> **Agents:** start with [AGENTS.md](AGENTS.md). It explains how to adapt this build to another device.

This is a fork of [CaiusCodes' PC port](https://github.com/CaiusCodes/Outrun-Online-Arcade-XBLA-PC-Recomp), based on
version 0.9.4. It adds a native Android app with touch controls. No emulator, no root. The original README follows
[below](#outrun-online-arcade-xbla-pc-recomp): for Windows, Linux PC or Steam Deck, use the original project.

<img src="docs/screenshots/phone-landscape.jpg" alt="A race on the Galaxy A70, held sideways, with the touch controls" width="100%">

**There is no APK to download.** The game's code is generated from your own copy and ends up inside the APK. You build
yours, for yourself.

**If you want to support the original author**, CaiusCodes, who made the port this is built on:
[ko-fi.com/caiuscodes](https://ko-fi.com/caiuscodes)

### What this fork adds

- **Android app:** its own icon, drawing straight to the screen. Android 11 or newer.
- **Touch controls**, sideways or upright. They disappear when a gamepad is connected and come back at a touch.
- **The picture follows the phone, without a restart.** Upright, a button switches between 4:3 and 16:9 (or 21:9)
  at once, even in a race, and your choice is remembered. With 4:3 chosen, turn the phone sideways and it becomes wide by
  itself; turn it back and it is 4:3 again. The race display (time, score, speedometer) moves to fit. In the PC version,
  a change of Aspect Ratio needs a restart.
- **Fixes for Adreno chips and older kernels:** flickering waterfalls, and short freezes with each sound effect.
- **Guides** to build, tune and adapt it to other ARM64 devices.

Render Scale below 1x, which phones need, is in the original project since 0.9.4.

| Upright, 4:3 | Upright, 16:9 |
|---|---|
| <img src="docs/screenshots/phone-portrait-4-3.jpg" alt="Upright, 4:3 picture at the top, controls below" width="260"> | <img src="docs/screenshots/phone-portrait-16-9.jpg" alt="Upright, 16:9 picture at the top, controls below" width="260"> |

### Performance

Measured in a race on a Samsung Galaxy A70, a mid-range phone from 2019 (Snapdragon 675, Adreno 612), with 2x
anti-aliasing. The table and the screenshots are from version 0.9.3b. Version 0.9.4 runs on
the same phone: 49 FPS at 50% sideways in 16:9, in one short run.

| Render Scale | Upright, 16:9 | Sideways, 16:9 | Sideways, full screen |
|---|---|---|---|
| 25% | 58 FPS | | |
| **50%** | **56 FPS** | **51 FPS** | **46 FPS** |
| 75% | 31 FPS | | |
| 1x (720p) | 20 FPS | | 16 FPS |

### Devices

| | Status |
|---|---|
| Galaxy A70 | Tested, playable |
| Other phones with Adreno 6xx or 7xx, Android 11+ | Expected to work, not tested |
| Phones with Mali, Xclipse or PowerVR | Unknown |
| Orange Pi 5 (RK3588) | Has what the game needs on paper, not tested |
| Raspberry Pi 4 and 5 | Not yet: the graphics driver lacks a feature the renderer needs |

### Guides

| | |
|---|---|
| [ANDROID.md](docs/ANDROID.md) | Build and install the app |
| [TUNING.md](docs/TUNING.md) | Settings and measurements, with the A70 as the example |
| [ARM-BOARDS.md](docs/ARM-BOARDS.md) | Orange Pi, Raspberry Pi and other boards |
| [LINUX-ARM64.md](docs/LINUX-ARM64.md) | Build the Linux ARM64 program |
| [AGENTS.md](AGENTS.md) | Guide for coding agents |

Problems with the Android app or ARM64: open an issue here. Problems with the PC version: in the original project.

---

<!-- The original README starts here -->

<div align="center">

# OutRun Online Arcade XBLA PC Recomp

<img src="docs/screenshots/title.jpg" alt="OutRun Online Arcade title screen" width="100%">

A native Windows and Linux PC port of **OutRun Online Arcade** SEGA's 2009 Xbox 360 arcade racer.

Up to 4K and **60 FPS**, ultrawide screens, an HD HUD, keyboard, mouse and controller support with button mapping, and LAN multiplayer.

### [Download&nbsp;for&nbsp;Windows](https://github.com/CaiusCodes/Outrun-Online-Arcade-XBLA-PC-Recomp/releases/latest) &nbsp;·&nbsp; [Download&nbsp;for&nbsp;Linux](https://github.com/CaiusCodes/Outrun-Online-Arcade-XBLA-PC-Recomp/releases/latest)

<em>Requires your own copy of OutRun Online Arcade (XBLA).<br>No original game files or assets are included.</em>

Free and open-source.

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/caiuscodes)

</div>

## Features

### Graphics & Performance

- **Native renderer:** Plume on Direct3D 12 or Vulkan (Vulkan on Linux)
- **Resolution:** windowed or fullscreen at 720p, 1080p, 1440p or 4K
- **Frame rate:** 60 FPS, V-Sync on or off (**Graphics → V-Sync**) and an optional FPS counter
- **FPS (experimental):** 60 (default), 90 to 240, Unlimited or Display Refresh Rate, with blended in-between frames for high refresh rate screens; the game itself still runs at 60
- **Render Scale:** 1x, 2x or 3x
- **Anti-aliasing and texture filtering:** up to 8x MSAA (4x by default) and up to 16x anisotropic filtering
- **Image filters:** AMD FSR or sharpening
- **Aspect ratio:** Auto, 4:3, 16:9, 16:10, 21:9 or 32:9; ultrawide screens show more to the sides, with the HUD at the screen edges or in the centre
- **Car reflections:** Original (Xbox 360), High or Ultra
- **HUD:** Original, Sharp, HD (redrawn at high resolution) or Off, also from the pause menu
- **Vehicle Detail** (Original, High, Ultra): traffic cars keep their detailed models and cast shadows further away
- **Picture settings:** vivid colours, contrast and black level
- **Shader cache:** shaders are prepared once on your PC so races start smoothly

### Controls & Quality of Life

- **Controller support:** Xbox, PlayStation, Nintendo and Steam Deck controllers with the original console controls
- **Button Mapping:** choose the keys and controller buttons for each driving action in **Help & Options**
- **Keyboard support:** play the whole game on a keyboard
- **Mouse in every menu:** hover, click, right-click to go back, wheel to scroll and clickable prompts
- **Button prompts:** icons that match your controller, or your keyboard keys when you use the keyboard
- **Game language:** English, German, Spanish, French or Italian, chosen on the setup screen
- **High-score initials:** entered directly in the ranking table with a controller or keyboard
- **Exit Game:** quit from the main menu
- **Built-in updater:** **Help & Options → Check for Updates** on Windows and Linux
- **Portable installation:** game files, saves and settings stay in the game folder

### Multiplayer

- **LAN multiplayer:** host and join races on your local network
- **Online play over a virtual LAN:** works with Radmin VPN, ZeroTier, Tailscale and Hamachi
- **Lobby discovery:** lobbies are found automatically, with a manual host address as a fallback
- **Online name and ping:** set in **Multiplayer → Multiplayer Options**

### Improvements & Fixes

- **Faithful rendering:** matches the original look across all 15 stages and the endings
- **Audio fixes:** clicks, loops, engine pops, start volume and cut-off announcer lines
- **Smooth frame pacing:** no regular hitch every few seconds, and no stutter waves at 60 FPS on 75, 100, 144 and 165 Hz screens (Direct3D 12)
- **Any controller everywhere:** PlayStation, Nintendo and other controllers can enter high-score initials and type an online name

## Screenshots

<table>
  <tr>
    <td colspan="2"><img src="docs/screenshots/palm-beach.jpg" alt="Palm Beach" width="100%"></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/screenshots/gameplay.jpg" alt="Floral Village at 1080p"></td>
    <td width="50%"><img src="docs/screenshots/graphics-settings.jpg" alt="Help & Options, Graphics"></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/screenshots/multiplayer.jpg" alt="Multiplayer menu"></td>
    <td width="50%"><img src="docs/screenshots/lan-lobby.jpg" alt="LAN lobby"></td>
  </tr>
</table>

## Download & Installation

1. Download the [Windows](https://github.com/CaiusCodes/Outrun-Online-Arcade-XBLA-PC-Recomp/releases/latest) or [Linux](https://github.com/CaiusCodes/Outrun-Online-Arcade-XBLA-PC-Recomp/releases/latest) release and extract the **OutRun Online Arcade** folder anywhere you can write to (not Program Files).
2. Run `OutRun Online Arcade.exe` on Windows or `OutRun Online Arcade.sh` on Linux.
3. Select your OutRun Online Arcade XBLA package. On Linux it's found automatically next to the game folder, in Downloads, on the Desktop or in your home folder.
4. Choose your options and click **Play** (on Linux the game starts after the import; all options are in **Help & Options**).

The first launch imports the game files from your package and only happens once. Your package is never changed and isn't needed afterwards.

**To reopen setup:** on Windows, choose **Help & Options → Setup** in the game, or hold **Shift** while launching `OutRun Online Arcade.exe`. On Linux, run `OutRun Online Arcade.sh --setup` to import the game again.

Playing on a Steam Deck? See [Steam Deck setup](docs/steam-deck.md).

### System Requirements

- **Windows:** Windows 10 or 11 (64-bit) with a Direct3D 12 or Vulkan compatible graphics card
- **Linux:** 64-bit (x86-64) with Vulkan 1.2 drivers, glibc 2.39 or newer, and Python 3 and curl for importing and updates
- **CPU:** x86-64 with SSE4.2 and POPCNT (Intel Core i3/i5/i7 from 2008 on, AMD FX, Ryzen or newer); AVX isn't needed
- Your own **OutRun Online Arcade** XBLA package (Title ID `58410968`, revision `0.0.1.5`). DLC isn't imported

## Controls

Open **Help & Options** from the main menu or the pause menu to change settings. **Help & Options → Button Mapping** sets the keys and controller buttons for each driving action (steer, accelerate, brake, gear up, gear down, change view), up to two of each, saved in `resources/input-bindings.toml`. Menus keep their usual buttons.

Xbox, PlayStation, Nintendo and Steam Deck controllers use the original console controls. Button prompts follow the controller you use and switch to keyboard keys when you use the keyboard; pick them yourself under **Settings → Button Prompts** and **Controller Icons**.

<details>
<summary><b>Default keyboard and mouse controls</b></summary>

<br>

| Key | Action |
|---|---|
| W | Accelerate |
| S | Brake |
| A, D | Steer |
| Space | A / Select |
| Backspace | B / Back |
| Enter | Start / Select |
| Esc | Pause (in a race) / Back (in menus) |
| Q, E | X, Y |
| Z, C | LB, RB |
| Mouse | Menus: hover, click, right-click to go back, wheel to scroll |

</details>

## Updates

Use **Help & Options → Check for Updates**. On Windows and Linux, **Update** closes the game, installs the new version and starts it again, keeping your imported game files, saves and settings. For detailed changes, see the [releases](https://github.com/CaiusCodes/Outrun-Online-Arcade-XBLA-PC-Recomp/releases).

## Known Limitations

- The Linux version has mostly been tested on the Steam Deck.
- Mostly tested on NVIDIA graphics; AMD and Intel GPUs have had less testing.
- LAN play between different PCs has had limited testing.
- Windows SmartScreen may warn about the unsigned executable.
- Windows Firewall may ask for permission for multiplayer.

## Reporting Issues

Close the game, then [open a GitHub Issue](https://github.com/CaiusCodes/Outrun-Online-Arcade-XBLA-PC-Recomp/issues):

- Attach the newest log from `resources/logs` (the highest `outrun_NNN.log`). If the game crashed on Windows, attach the `crash-*.txt` file there too.
- Say what happened, roughly when, and where (stage or menu).

The log already lists your system, graphics card, driver and settings. Setup won't accept your package, or something else isn't working? See [Troubleshooting](docs/troubleshooting.md).

## Building from Source

**Windows:** you'll need Visual Studio 2022 or later with the C++ tools, LLVM/Clang, CMake 3.25+, Ninja, Python 3 and your own copy of the game. The steps are in [docs/BUILDING.md](docs/BUILDING.md).

**Linux:** see [docs/LINUX.md](docs/LINUX.md) (clang 20 in an Ubuntu 24.04 container, `tools/linux` and `tools/make_linux_release.sh`).

**macOS (Apple Silicon):** a port is in progress and not released yet; see [docs/MACOS.md](docs/MACOS.md).

## Development & Credits

- [ReXGlue](https://github.com/rexglue/rexglue-sdk) by Tom Clay and contributors – Static recompilation framework (with Xenia-derived code).
- [Plume](https://github.com/zolaware/plume) and [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) – Native rendering and shader translation.
- [SDL3](https://www.libsdl.org/), [libmspack](https://github.com/kyz/libmspack), [Tracy](https://github.com/wolfpld/tracy), AMD FidelityFX FSR/CAS and Microsoft's DirectX Shader Compiler.
- Extract-STFS / Velocity – Xbox 360 package (STFS) layout used by the importer.
- [darkuni/outrun-arcade-recomp](https://github.com/darkuni/outrun-arcade-recomp) (MIT) – Fixes for a startup crash, sound start latency and cut-off sounds.
- [Kenney's Input Prompts](https://kenney.nl/assets/input-prompts) (CC0) – Controller and keyboard button icons.
- [ncnn](https://github.com/Tencent/ncnn) (BSD-3, with glslang), [stb](https://github.com/nothings/stb) (public domain) and [PBRify_UpscalerSPANV4](https://github.com/Kim2091/PBRify_Remix) by Kim2091 (CC0) – Textures: AI upscaling made on your own PC, texture dumps and texture packs.
- [naymapl](https://github.com/naymapl) – macOS (Apple Silicon) port.

The project's own game-port code is released under [The Unlicense](LICENSE). Third-party components keep their own licences; see [packaging/licenses](packaging/licenses).

---

*OutRun and SEGA are trademarks or registered trademarks of SEGA Corporation. Xbox and Xbox 360 are trademarks of Microsoft. This is an independent fan project and is not affiliated with or endorsed by the rights holders.*
