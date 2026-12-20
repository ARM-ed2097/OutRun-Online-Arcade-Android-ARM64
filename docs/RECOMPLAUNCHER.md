# RecompLauncher support

[RecompLauncher](https://recomplauncher.com) installs recomps from their GitHub releases. The release
ZIP carries `recomplauncher.json` (source: `packaging/recomplauncher.json`, copied next to
`OutRun Online Arcade.exe` by `tools/Make-Release.ps1`), which lets the launcher set the game up and
start it without the setup window. Guide and schema: https://recomplauncher.com/sdk.

## What the file does

| Part | What happens |
| --- | --- |
| `inputs` | One input, id `game`: the player picks their XBLA package file (`58410968\000D0000\...`), a folder that holds it, or an extracted folder with `default.xex` (formats: file, folder). No `check` or `dumps`: the launcher's checks are for ISO 9660/XDVDFS discs, and there is no Redump/No-Intro entry for the XBLA package. `--prepare` does the real check (the package's `default.xex` SHA-256, revision 0.0.1.5). (Replaces the old top-level `game` block, which RecompLauncher 1.0 drops.) |
| `prepare` | `OutRun Online Arcade.exe` (Linux: `OutRun Online Arcade.sh`) `--prepare --game={input:game}` imports the game files into `resources\assets` exactly as the setup window does, without a window, printing `progress <0..1> <text>` lines. Exit 0 = ready. A wrong pick prints `wrong-input game <reason>` and exits 1, so the launcher reopens the game row with the reason. `keeps_copy`: once imported the package is not needed again; without `--game` the step only checks and exits 0 ("Already set up"). `done`: `resources\import-manifest.json` (the Linux script writes one too). Both also write `resources\pc-settings.toml` with the game's own first line when it is missing, so settings edited in the launcher count as the player's picks. |
| `start` | `OutRun Online Arcade.exe --play` (Linux: the `.sh` with `--play`, same exit codes): starts `resources\outrun.exe`, waits until the game closes (following Restart Now), returns the game's exit code. 75 = game files not imported, 76 = `resources\outrun.exe` missing. |
| `system` | Windows 10, Direct3D 12 or Vulkan 1.2; Linux glibc 2.39, Vulkan 1.2 (shown by the launcher, never enforced). |
| `config` / `settings` | Edits `resources\pc-settings.toml`, the same file Help & Options > Graphics saves. Quick setup (Default / Low-end PC: 1x, anti-aliasing and texture filtering off, 60), display mode, window size, render scale, aspect ratio (Auto, 4:3, 16:9, 16:10, 21:9, 32:9; `outrun_aspect` 0-5), anti-aliasing, texture filtering, image filter, HUD, HUD position (Screen edges / Centered 16:9; `outrun_hud_position`), Frame rate (60, 90, 120, 144, 165, 180, 240, Display refresh rate = 1, Unlimited = 0), V-Sync (`vsync` true / false), Show FPS, Language (English / German / Spanish / French / Italian; `user_language` 1 / 3 / 5 / 4 / 6, read at start-up), (advanced) Vivid Colors, Contrast, Black Level, and (advanced, Compatibility) Graphics API (Auto / Direct3D 12 / Vulkan; pc-settings.toml accepts `gpu = "auto"` from 0.9.3a) and Renderer (Native = `gpu_native = true`, Classic = false). `new` writes the first-install defaults from `packaging/outrun.toml` when the file doesn't exist yet. |
| `saves`, `folders`, `actions` | `resources\userdata` (default save folder), the three settings files, `resources\logs`, and a button that clears `resources\cache` (shader cache). |
| `looks` | Off: the game draws from `resources\outrun.exe`, not the root launcher, and has its own picture options. |

`pc-settings.toml` is strict (`src/pc_settings_store.cpp`): an unknown key or value makes the game
ignore the whole file (logged as "PC settings were not loaded"). Every key and value in
`recomplauncher.json` is one that file accepts; keep them in step when settings change.

On PCs with more than one graphics card the game itself picks the most powerful one (Windows' high-performance adapter, `src/gpu_preference.h`) unless `d3d12_adapter` / `vulkan_device` are set in `outrun.toml`.

Without `--prepare` or `--play` the launcher behaves exactly as before (setup window, Shift/--manage,
--update, a dropped package).

## Checking it

- Schema: validate `packaging/recomplauncher.json` against https://recomplauncher.com/schema/recomplauncher.json.
- In RecompLauncher: Settings > Developers > Developer tools, "Add a build", pick an extracted release
  folder. Its Developer tab lists problems.
