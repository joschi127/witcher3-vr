# Unreleased changes

Collected on `remaster` since v0.9.8v2-remastered.10; this file becomes the next release's notes
(`v0.9.8v2-remastered.<n>.md`) when a release is made.

## Changes compared to v0.9.8v2-remastered.10


### 3D Cinema

- 3D Cinema cutscenes with the **Controller-locked HUD**: the cinema screen now appears in the recentred
  direction instead of where you happened to look when the cutscene started, so you no longer have to
  keep looking to the side for the whole scene.
  The screen also stays in place when you turn your head far away from it (before, it jumped to a
  second position beyond about 45 degrees). Controller-locked HUD and 3D Cinema cutscenes are the
  launcher defaults for new installs and *Restore Defaults*; the example INI now shows them too.

### First person on 5.x

- First person now works on the Remastered version (5.01, 5.01c, 5.02). Before, the camera sat
  beside Geralt's head and his head stayed visible; now the camera follows the head bone, the head
  is hidden, and walking, sprinting, horseback and strafing work as on 4.04 (reported on Discord).
  Crossbow bolts follow the headset; the crosshair-based aim correction and the reticle
  convergence of 4.04 are not ported to 5.x yet.
- The First Person toggle key can be changed in the launcher (**Toggle**: F11 or F4) or with
  `[engine] first_person_toggle_key`; F11 stays the default. F4 is free in the mod and the game, so
  a controller tool can send it (for example a DS4Windows touchpad swipe).
- Gamepad head follow (snap turn plus body follows the headset, launcher option) now also works
  on 5.x on Windows, where the game reads the gamepad through GameInput.
- Tested in a headset on 5.02: exploration, indoor areas, combat, horseback, switching first person
  on and off at any time and transitions into cutscenes work; the right stick turns left and right
  only (look up and down with the headset). Known limits: the crossbow is usable but less precise
  than on 4.04, the camera can briefly dip into Roach's neck at a gallop, and boats are not checked
  in a headset yet. Third person stays our recommendation for combat and riding.
  Checked without a headset (null OpenXR runtime) on 5.01 and 5.01c, and on 4.04 for regressions.
