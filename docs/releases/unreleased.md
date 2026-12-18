# Unreleased changes

Collected on `remaster` since v0.9.8v2-remastered.9; this file becomes the next release's notes
(`v0.9.8v2-remastered.<n>.md`) when a release is made.

## Changes compared to v0.9.8v2-remastered.9

- **Undistorted fullscreen desktop spectator view:** While VR is active, the desktop monitor now displays a single stable eye (default: right eye, with HUD) cropped and scaled to match the monitor's aspect ratio and a normal desktop horizontal FOV (default 90°) instead of alternating stretched VR eyes. Fullscreen menus and loading screens are shown uncropped with letterboxing/pillarboxing so UI edges stay visible. Configurable under `[openxr]` in `witcher3vr.ini` (`spectator_enabled`, `spectator_eye`, `spectator_fov`, `spectator_fullscreen`).
