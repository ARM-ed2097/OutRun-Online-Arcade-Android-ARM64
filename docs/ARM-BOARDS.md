# ARM boards: Orange Pi, Raspberry Pi and others

The game builds for 64-bit ARM Linux ([LINUX-ARM64.md](LINUX-ARM64.md)). It has run on ARM hardware in a phone, the
Galaxy A70, both as a Linux program and as an Android app. **It has not been run on a board yet.** This page says what
the code needs and what each board offers, so that you know what to expect before you start.

## At a glance

| Board | Processor | Graphics driver | Outlook |
|---|---|---|---|
| Orange Pi 5, and others with the RK3588 | same families of cores as the A70 (Cortex-A76 and A55), with four fast cores instead of two | Mesa PanVK, for the Mali-G610 | The best candidate: the driver lists what the renderer needs |
| Raspberry Pi 5 | 4 Cortex-A76 | Mesa V3DV | The processor suits. **The graphics driver lacks a feature the renderer needs** |
| Raspberry Pi 4 | 4 Cortex-A72, ARMv8.0 without the crypto instructions | Mesa V3DV | The same obstacle, on a slower chip |

The driver columns come from reading Mesa's source (26.0 and the development branch, December 2026), not from a test.

## Orange Pi 5 (RK3588)

On paper this is the closest board to the A70. For the processor, keep the default `ARM64_FLAGS`. The board has fast
and slow cores, so `outrun_big_little = true` applies.

- Use a system with Mesa's PanVK driver (Mesa 25.2 or newer) and the Panthor kernel driver. Images with Rockchip's
  older kernel use Arm's own driver instead, which nobody has tried here.
- glibc must be 2.39 or newer: Ubuntu 24.04, Debian 13 or Armbian based on them.
- Run `vulkaninfo | grep textureCompressionBC`. If it says false, set `gpu_native_bc_textures = false`.

## Raspberry Pi 5 and 4

The renderer keeps all its textures in arrays without a fixed size, which needs `runtimeDescriptorArray` and
`VK_EXT_descriptor_indexing`. V3DV has neither. The native renderer therefore cannot be expected to work on a Raspberry
Pi today. Two ways could change that:

- V3DV gains the feature. Check with `vulkaninfo | grep runtimeDescriptorArray`.
- The renderer learns to bind a small, fixed set of textures for each draw. That is real work, in `src/native_gpu.cpp`
  and in the shaders XenosRecomp writes.

Once that is solved, three more points:

- **Memory pages.** Raspberry Pi OS starts the Pi 5 on a kernel with 16 KB pages, and the game protects memory in 4 KB
  steps. Add `kernel=kernel8.img` to `config.txt` and restart; `getconf PAGESIZE` must then say 4096.
- **Textures.** V3DV does not read the game's DXT textures: `gpu_native_bc_textures = false`.
- **Pi 4 only.** Build everything with `ARM64_FLAGS="-march=armv8-a"`.

## First start on a board

1. Build on a PC with [LINUX-ARM64.md](LINUX-ARM64.md), then copy the game's folder over.
2. Add the lines of `tools/linux-arm64/phone.toml` to `outrun.toml`.
3. Make sure a sound output is available: without one the game waits for ever at the start.
4. Set Render Scale to 50%, and continue with [TUNING.md](TUNING.md).

If you try one, please note the board, the system, the output of `vulkaninfo --summary` and the frame rate in a race.
