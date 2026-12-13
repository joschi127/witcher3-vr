# Remaster port: open issues

Current list of known problems, limitations and untested areas on 5.x (5.01, 5.01c, 5.02). Keep it
short and current: remove an entry when it is fixed (and record the fix in
`remaster-port-status.md`, the chronological log), update an entry when something new is learned.

Test setup unless noted: AMD RX 7900 XTX, Pico 4 over Virtual Desktop (VDXR, symmetric field of
view, `native_stereo=0`), 2292x1884 per eye, FSR per eye, the 5.x VR settings of the launcher
(**Configure Settings for VR**), gamepad, third person.

Requirement on AMD GPUs: Adrenalin 26.9.2 or newer. Older drivers render some 5.x grass solid
black, with or without the mod (see `remaster-port-status.md`, 2026-10-17).

---

## Bugs

### FSR per eye on 5.02: grass shimmers, image slightly washed out, eyes do not match
- Headset check of v0.9.8v2-remastered.7 on 5.02 (2026-12-13, AMD, Pico 4 over Virtual Desktop): with
  FSR per eye grass shimmers clearly, the image looks slightly washed out and the two eyes do not
  quite match. The game's sharpening (`[PostProcess] SharpenStrength`, new in 5.02, default Low) and
  the texture quality make no visible difference. An NVIDIA user (#35) reports FSR on 5.02 as much
  sharper than on 5.01 but grainy and unstable; DLSS per eye and FXAA look unchanged there.
- Suspect: the per-eye FSR history gets wrong previous-frame camera data on 5.02 (the 5.02 temporal
  camera record path, `ff0b915`), so FSR reprojects with the other eye's or a stale camera. Next step:
  headless comparison of 5.01 and 5.02 with `[debug] history_event_log=1`.

### Distant water switches between blue and white depending on head pose
- River seen from the Kaer Morhen balcony. It shows either blue or white. Holding the head still
  keeps the current state; moving the head switches it. Some head poses show white in the left eye
  and blue in the right (2026-10-15, with light shafts off, so the shafts are ruled out).
- Not reproducible with the static null HMD (only the pose changes it). Does not occur on 4.04 at
  the same spot. Not seen on Linux (2026-10-24, WiVRn, screen-space reflections off).
- Suspect: a view-dependent water term (reflection probe selection, screen-space reflection or
  water fog; 5.x adds `[PostProcess] WaterFogPerPixel=true`) that switches at a threshold of the
  camera angle or position. Next steps: the same spot on Windows with the current settings and
  driver; a test script with small `hmd` head movements on the balcony.

### Rare crashes at game start or exit
- Seen occasionally while playing 5.01 (2026-11-15: one crash on exit, one access violation inside
  the game executable at start). Not reproducible so far and not attributed to the mod; to watch.

## Limitations and usability

### Crossbow reticle does not follow vertical aim with the controller-locked HUD
- Reported in #23 (2026-11-17): with `hud_controller_locked=1` the crossbow aim follows the
  vertical stick/mouse movement, but the reticle stays in the centre of the HUD, so the vertical aim
  cannot be read. Likely cause: the mod locks the game camera's pitch for VR, so the game no longer
  pitches the camera when aiming and its reticle stays centred. Not investigated yet.

### Gameplay HUD follows the head by default
- Head-locked is the upstream design. The launcher's **Controller-locked HUD** option
  (`[openxr] hud_controller_locked=1`) with `hud_size=0.85` keeps the HUD, subtitles and dialogue
  choices in the recentered direction and is clearly easier to read; it is the recommended setup
  but not the default yet.

### Scene behind the system menu
- The menu renders one centred view (no double image); the scene behind it is anti-aliased but
  shimmers slightly and is a little less smooth than gameplay. Accepted (2026-11-18).

### Anti-aliasing and upscaling
- FXAA, FSR per eye and DLSS per eye (NVIDIA) are available. XeSS keeps one history for both eyes,
  so the launcher does not offer it. TAAU does not exist on 5.x.

## Untested

- **5.01c and 5.02 in a headset** (headless null-HMD runs passed; headset check in #36).
- **DLSS per eye on 5.02** (#35) and DLSS under Proton on 5.02 (5.02 no longer blocks Streamline
  under Wine; the mod's bypass is not needed there).
- The cutscene camera light fix (`64b7aad`: camera-attached lights keep the cutscene camera's yaw
  instead of following the head; checked with the null HMD on 5.01 and 4.04): headset check on 5.x
  and 4.04.
- 4.04 headset check of the menu panel and menu mono camera changes (#30/#31 apply to 4.04 too).
- Headsets and runtimes other than a Pico 4 over Virtual Desktop on Windows and WiVRn on Linux;
  NVIDIA GPUs beyond one user's setup.
- VR controllers and the first-person mode on 5.x.

## Not ported yet

- Native asymmetric projection: runtimes with an asymmetric per-eye field of view (Quest over
  SteamVR/Steam Link, Quest Link, WiVRn) get a wider centred image per eye with about a third
  cropped away.
- TAAU and ray tracing backends, AER + AFW, OptiScaler, ReShade and OFXR frame generation.
- Foliage native snapshot (V1521): falls back on every draw on 5.x (it expects the 4.04 vertex
  shader binding layout).
- Far camera modes (also not supported on 4.04).

## Verified in the headset (for reference)

Details and dates in `remaster-port-status.md`. On 5.01, Pico 4 over Virtual Desktop:
- Third-person gameplay with correct 3D depth, intro, menus, loading screens, combat, horse riding,
  cutscenes and dialogues, fire and smoke.
- Controller-locked HUD including subtitles in Full VR cutscenes (2026-11-15); world-locked
  loading screen pictures; no flash at camera cuts with FSR per eye.
- FSR per eye (since 2026-10-25); system menu as one view without double image and sun shadows
  identical in both eyes (2026-11-18).
- Ongoing playthrough since 2026-10-19 without blockers (on 5.01, continued on the latest 5.x
  patch).
- On NVIDIA (one user, RTX 5090, SteamVR): DLSS per eye, and the controller-locked HUD with DLSS,
  FSR and FXAA (2026-11-17/22).
