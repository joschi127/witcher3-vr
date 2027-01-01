# Unreleased changes

[![Listed on UnflatVR: The Witcher 3 VR Remastered](https://raw.githubusercontent.com/joschi127/witcher3-vr/remaster/docs/assets/unflatvr-badge.svg)](https://unflatvr.com/game/pcvr/the-witcher-3-vr-remastered-joschi127/)

Collected on `remaster` since v1.0.1; this file becomes the next release's notes
(`v<version>.md`, Semantic Versioning, see `docs/adr/0006-own-version-numbers.md`) when a release is
made.

## Changes compared to v1.0.1

- **Custom FSR internal render scale on 5.x** (`[engine] remaster_fsr_render_scale` and Launcher
  `FSR Scale (5.x)`): lets you choose intermediate FSR render scales between the game's Quality
  (67%) and Native AA (100%) presets — or any custom factor from 0.50 to 1.00 (55%–100% in 5% steps
  in the launcher, plus `Game preset` = 0.0 to keep the in-game FSR quality setting). The OpenXR
  swapchain and HUD stay at 100% output resolution while FSR upscales from the chosen internal
  scale. Applies to the FidelityFX loader / FSR 3.1+ path (e.g. AMD GPUs on Windows); the game's
  built-in FSR 2 path keeps the in-game preset.
- **Dynamic FSR on 5.x** (Launcher `FSR Scale (5.x)`: `85-100%`, `75-100%`, `65-100%` or
  `50-75% (Dynamic)`; INI `[engine] remaster_fsr_render_scale_min` / `_max`): renders at the range's
  upper scale while the GPU keeps up with the headset's refresh rate, lowers the internal scale in
  5% steps in demanding scenes and raises it again after about two seconds of headroom. Both eyes
  always use the same scale. Off by default; same FSR path as the fixed scale above.
- **"VR Ultra" preset no longer marked experimental.** Tested in the headset on 5.02 (RX 7900 XTX,
  Pico 4 over Virtual Desktop, 90 Hz): smooth with `65-100% (Dynamic)`, but the scale stays at 65%,
  so VR High with `75-100% (Dynamic)` looks sharper on that GPU.

