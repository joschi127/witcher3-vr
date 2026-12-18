# Unreleased changes

Collected on `remaster` since v0.9.8v2-remastered.9; this file becomes the next release's notes
(`v0.9.8v2-remastered.<n>.md`) when a release is made.

## Changes compared to v0.9.8v2-remastered.9

- **Undistorted fullscreen desktop spectator view:** While VR is active, the desktop monitor displays a single stable eye (default: right eye) cropped and scaled to match the monitor's aspect ratio and a normal desktop horizontal FOV (default 90°) instead of alternating stretched VR eyes. 3D-Cinema cutscenes use the flat unprojected source so they stay level on the monitor regardless of headset tilt; fullscreen menus and loading screens are shown uncropped with letterboxing/pillarboxing. Includes three spectator HUD modes (`spectator_hud`: `0` = Off/Clean, `1` = Fixed 2D HUD on monitor [default], `2` = VR HUD) and full controls in `Witcher3VRLauncher` (`spectator_enabled`, `spectator_eye`, `spectator_fov`, `spectator_fullscreen`, `spectator_hud`).
- **Updated Remastered 5.x VR defaults & Default/High preset:** `witcher3vr.default.ini` now defaults to `hud_size=0.85`, `hud_controller_locked=1`, `cinema_full_vr=0` (3D Cinema panel), and `remaster_fsr_per_eye=1`. "Configure Settings for VR" on 5.x now offers a choice between **Default** (safe VR baseline with High textures, Bloom off, Sharpen Low, VR subtitle/dialog scales, Borderless Fullscreen) and **High** (validated High VR shadow/foliage/LOD/GTAO preset).
- **Launcher loading screen:** Clicking **Save & Launch** now immediately disables action buttons and switches the launcher window to a responsive loading view with the launcher icon, animated progress bar, and a random Witcher/VR waiting quip until the game window appears.
