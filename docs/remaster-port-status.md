# Remaster port: status log

Chronological record of what has been verified. Details live in `remaster-porting-analysis.md` (code
dependencies, runtime findings) and `remaster-research.md` (public information). Raw logs,
reverse-engineering output and machine-specific data stay out of the repository.
Current known problems and untested areas: `remaster-open-issues.md`.

## 2026-10-10

### Environment and baseline
- Two game installations side by side on GOG: Next-Gen 4.04b (separate GOTY product) as the
  reference, and Remaster 5.01. Both run without the mod.
- Upstream v0.9.8v2 builds with Visual Studio 2026 (MSVC 14.51) through a local
  `CMakeUserPresets.json` that inherits `release` with the "Visual Studio 18 2026" generator.
  All upstream tests pass.
- Baseline on 4.04 with a Pico 4 over Virtual Desktop (VDXR), Stereo + TAAU, AMD GPU:
  - **Run 1: official release.** Works. No hook or OpenXR errors.
  - **Run 2: self-built `dxgi.dll` from the same commit.** Behaves identically (same OpenXR setup,
    same set of log message kinds, comparable frame pacing).
  - So the local toolchain is a valid base for the port.
- Observations on this setup:
  - VDXR reports the system name "Oculus Quest2" for the Pico 4.
  - With Virtual Desktop's FOV-tangent reduction, both eyes get a symmetric FOV, so asymmetric
    projection has no effect.
  - DLSS/DLAA are unavailable on AMD, so TAAU is the reference AA path on 4.04.

### Settings comparison (fresh defaults 4.04 vs 5.01)
See `remaster-porting-analysis.md` §6. In short:
- TAAU settings are gone in 5.01, `AAMode` semantics changed, and RT plus wider distances
  are on by default.
- The launcher's 4.04 VR profile must not be applied to 5.01.
- For tests, a Remaster "parity" profile is used: shared keys get the 4.04 VR-profile values,
  and new features (RT, ray reconstruction, editor preset detection) are switched off.
  "Configure Settings for VR" should later apply this automatically per build (see roadmap
  in `docs/guidelines.md`).

### Build guard (first code change)
- `src/game_build.h` identifies the exe from PE `TimeDateStamp` + `SizeOfImage` (4.04, 5.01,
  unknown). `engine_build_supported()` in `dxgi_proxy.cpp` logs the result once and makes
  all 22 `install_engine_*` / `initialize_engine_*` routines return early on unsupported builds.
  The unit test is `tests/game_build_tests.cpp`.
- Verified on 4.04: `engine_hooks=enabled`, hooks installed as before.
- Verified on 5.01: `engine_hooks=disabled_unsupported_build`. The proxy loads and the game
  runs stably (menu, map, Witcher Senses, free roaming). No engine patches are applied.

### Key finding: command-list interception on 5.01
- On 5.01, D3D12 device, queue and DXGI hooks fire, but **no command-list hook fires**
  (zero draws counted).
- A diagnostic (`[DIAG:COMMAND-LIST-VTABLE-MODULE]` in `dxgi_proxy.cpp`) found the cause:
  - 5.01 uses the bundled D3D12 Agility SDK runtime.
  - Its command lists carry a per-object function table whose entries point directly into the
    GPU driver (AMD `amdxc64.dll`). The detours on the runtime's functions are bypassed.
- Disabling the Agility SDK is not possible: 5.01 then refuses to start ("Support for
  DirectX 12 is required").
- Next step: intercept command lists by patching each list's embedded function table at
  creation/reset. Success criterion: draws and PSO binds appear in the log on 5.01. After
  that, check which of the 28 shader fingerprints still match.

### Script side
- All vanilla script methods wrapped by `support/mod*` still exist in 5.01 (signatures not
  yet compared).
- 5.01 save files carry an extra `.json` with build id and mod list.

### Tooling notes
- `ctest` loads the built `dxgi.dll` (`swapchain_identity_tests`), which writes the HUD frame
  scale into the real `Documents\The Witcher 3\dx12user.settings`. Back up the file or restore
  it after running the tests.
- With `[openxr] enabled=0`, set `render_width`/`render_height` to 0. Otherwise the proxy
  forces the swapchain to the VR per-eye size and the flat image is stretched.

## 2026-10-11

### Embedded command-list tables patched (branch `port/embedded-command-list-table`)
- Mechanism: every command-list hook slot is registered. After `Reset` and at
  `ExecuteCommandLists`, the hook is written into each list's embedded function table. The
  original pointers used by the hooks dispatch per list: the remembered embedded entry for
  embedded-table lists, the MinHook trampoline otherwise. 4.04 lists have a shared vtable and
  keep the old path.
- Verified on 5.01, flat (no OpenXR), AMD GPU: stable, no visible issues, no errors in the log.
  - The dummy list used to place the detours has a shared vtable. The game's lists have
    embedded tables at object + 0x5C8.
  - Patched slots: DrawInstanced, DrawIndexedInstanced, Dispatch, SetPipelineState,
    SetDescriptorHeaps, SetCompute/GraphicsRootSignature, SetCompute/GraphicsRootDescriptorTable,
    SetGraphicsRootConstantBufferView. Embedded entries point into the driver (`amdxc64.dll`),
    except SetDescriptorHeaps, which points to a separate `D3D12Core.dll` function.
  - The embedded `Reset` entry is the detoured runtime function, so the Reset hook fires without
    patching.
  - No list had an entry differing from the first remembered one.
  - Draws are now counted (about 1,900 indexed draws per frame in free roaming, 0 before).
- Verified on 4.04 with the same build (commit `ac8cd7f`), Pico 4 over Virtual Desktop, Stereo +
  TAAU: no table is patched (shared vtables), OpenXR setup, draw counts, log message kinds and
  frame pacing match the earlier reference run. No visible difference.
- Open: compare the 28 shader fingerprints on 5.01. The first recording of a newly created list (before its first Reset/submission) is not yet
  intercepted. Hook `CreateCommandList`/`CreateCommandList1` if that turns out to matter.

### Shader fingerprint census (4.04 vs 5.01)
- New diagnostic: `[DIAG:SHADER-FINGERPRINT-CENSUS]` with a table of the 29 fingerprints in
  `src/shader_fingerprint_census.h`, a per-run shader inventory file and an optional bytecode dump
  (`[debug] shader_inventory_dump=1`). Same route on both builds (main menu, load, outdoor view
  with trees, Witcher Senses, map).
- 4.04: 21/29 known fingerprints seen. Missing: the six RT shaders (RT off) and the TAAU motion
  writer pair (not created on this route).
- 5.01: **0/29.** No shader hash of 4.04 occurs in 5.01; every shader was recompiled (newer DXIL
  with native 16-bit types). Shader and pipeline counts are of the same order, and no bound
  pipeline escaped the creation hooks on either build, so no extra creation path needs hooking.
- Offline matching of the bytecode dumps (signatures, resource bindings, thread groups, DXIL op
  histograms) finds plausible 5.01 counterparts for most of the 21 fingerprints. Several are
  still ambiguous and need a closer check before new hashes go into the code.
- Shared constant buffers grew in 5.01:
  - `CameraShaderConsts` (b6, mirrored by the mod's replacement HLSL): append-only, all 4.04
    offsets unchanged, two matrices and one vector added at the end.
  - `SharedPixelConsts`: unchanged up to 0x7F0. One array there grew by 0x100, so everything
    after it moved by 0x100, and new members were appended. The tiled-culling path checks the
    4.04 size (4608 bytes, 4368 aligned to 256) and therefore falls back safely on 5.01.
  - `CSConstants` (tiled light/dimmer compute): members inserted near the start and in the
    middle, so most offsets moved.
- Next: resolve the ambiguous matches, then list for each feature which constant-buffer offsets
  it reads and whether they moved.
- Central fingerprint table `src/shader_fingerprints.h` (one entry per recognized shader, hash per
  build). All call sites go through `matches()`. 5.01 hashes are mapped where the feature's other
  assumptions were checked: terrain motion replay, smoke, foliage snapshot, aim probe. Not yet
  mapped: HUD composite (two render targets), tiled culling (moved offsets), nudge probes
  (ambiguous), RT history (not compared), TAAU (removed in 5.01). Unverified at runtime; the
  census logs `build=5.01` sightings.

### Test mode (unattended runs)
- `[test]` input scripts, gamepad recording and PNG captures work on 4.04: the smoke script
  (`scripts/test-input/smoke-continue.txt`) skips the intros, continues the latest save, walks,
  uses Witcher Senses, opens the game menu and quits, without anyone at the controller.
- Flat stereo without OpenXR (`mode=3`, `[openxr] enabled=0`) renders both eyes alternately;
  two consecutive captures show the two eyes with the expected horizontal offset.
- **5.01 reads the gamepad through GameInput** (the game loads `GameInputRedist.dll`; the exe also
  references ScePad). It never calls `XInputGetState` (0 calls in a full run), so the XInput hook
  sees nothing: test scripts cannot drive 5.01 yet, and the first-person snap-turn/head-follow
  input remap (XInput) has no effect there.
- Test mode now also hooks GameInput on 5.01 (`GameInputInitialize` → IGameInput v3
  `GetCurrentReading`/`GetNextReading` → `IGameInputReading::GetGamepadState`). Verified: with a
  connected gamepad every reading goes through the hook and the game switches to gamepad prompts.
  Without a connected gamepad GameInput returns no readings, so 5.01 runs need a controller.
- 5.01 smoke script (`scripts/test-input/smoke-continue-remaster.txt`, derived from a manual
  5.01 recording) runs unattended with a switched-on gamepad: intros, Continue, walk, camera
  turn, Witcher Senses, game menu, then EXIT through the system menu (the game closes itself,
  the `quit` fallback is not needed).
- Virtual gamepad for 5.01 test runs: the game registers one GameInput device callback for
  gamepads and then queries `GetCurrentReading(Gamepad, device)` for each reported device. With
  a script loaded and no real gamepad reported 3 s after the first Present, the test mode reports
  a virtual device through that callback and answers its queries with a reading that carries the
  script pad. The game only calls `GetDeviceInfo` on it. Verified: the full smoke script runs
  with the gamepad switched off and disconnected.

## 2026-10-12

### Smoke test
- `scripts/smoke-test.ps1` runs the 5.01 smoke script unattended (no controller needed) and
  checks the log: script loaded, all captures written, no hook failure or signature mismatch,
  no timeout. A full run takes about 90 s.

### First engine hooks on 5.01 (per-build address table)
- `src/engine_addresses.h` holds per-build RVAs. 4.04 keeps its original values. A 5.01 entry
  also carries the expected function bytes, which are checked at runtime before hooking
  (`engine_function_target()`); a mismatch disables that hook. Hooks resolved this way run on
  5.01 although `engine_build_supported()` is still false for it.
- Method: the 5.01 address comes from the earlier exe matching; the 4.04 function bytes must
  occur exactly once in the 5.01 exe, at that address. Struct offsets the hook (or code
  mirroring it) relies on must be visible and unchanged in those bytes.
- `IsAnyMenu` (5.01 RVA 0x01DF41A0, whole 35-byte function identical): verified on 5.01, the menu
  state toggles while loading and with the game menu (START/B).
- `IsLoadingScreenVideoPlaying` (5.01 RVA 0x0227A0F0, identical incl. the +0x198/+0x38/vtable
  +0x18 layout mirrored by `poll_engine_loading_screen_video_state()`): moved out of the
  camera-authority installer into its own installer.
- Scene queries, unique and byte-identical in 5.01, now resolved through the table:
  `Actor.IsInGameplayScene` 0x0210B410 (+0x2F3), `Actor.IsInNonGameplayCutscene` 0x0210B430
  (+0x2F2), `Game.IsCurrentlyPlayingNonGameplayScene` 0x022753C0 (+0x11F). The flags read by
  `read_native_camera_authority_snapshot()` are the same offsets. Verified on 5.01: all three
  hook; the game calls the cutscene and global scene queries (result 0 in free roaming).
  `IsInGameplayScene` was not called on this route (on 4.04 mainly the mod scripts call it,
  which are not installed in the 5.01 test setup).
- **5.01 is an AVX build** (VEX-encoded SSE instructions), so most functions are not
  byte-identical even where the logic is unchanged; byte comparison only works for small
  integer-only functions. **Camera object layout moved:** `GetCameraDirection` reads the
  direction at +0x790 in 5.01 (4.04: +0x6C0, so +0xD0). The camera director list layout
  (+0x58 entries, +0x60 count, stride 0x28) is unchanged. Every struct offset used on camera
  objects therefore needs a 5.01 check.
- `CameraDirector.GetCameraDirection` located at 5.01 RVA 0x023826F0 (registered script name;
  both builds have an identical second copy 0x110 bytes later, the hooked one is the first in
  both). The hook reads no camera fields, but **MinHook cannot hook it on 5.01**:
  `MH_CreateHook` returns `MH_ERROR_UNSUPPORTED_FUNCTION`, because its disassembler (HDE64)
  rejects VEX-prefixed instructions and the function has one at byte 4, inside the 5 bytes the
  jump overwrites. This affects small leaf functions; the larger 5.01 candidates (frame data
  factory, view rebuild, temporal writer, gameplay entry, head-bone getters, ...) start with
  plain prologues. Options: patch the native-function registration instead of the code for
  script natives, or teach the trampoline builder VEX instruction lengths. Left 4.04-only.
- Still 4.04-only in the camera-authority installer: `GetTopmostCameraObject` (5.01 candidate
  0x023825D0, compiled differently but same director layout: +0x58 entries, +0x60 count,
  stride 0x28) and `EnableManualControl` (5.01 RVA 0x01E0D800 by registered script name, plain
  prologue). Comparing `EnableManualControl` shows the **custom-camera fields moved by +0x10**
  in 5.01: manual-control flag 0x259 → 0x269, float pairs 0x248/0x250 → 0x258/0x260; the +0x1C0
  pointer is unchanged. The hook and `read_native_camera_authority_snapshot()` read 0x259, so
  enabling them needs a per-build field offset. Worth doing together with the view/frame
  hooks that consume the snapshot.
- `GameplayEntry` (4.04 0x01D00260) confirmed at 5.01 RVA 0x01D0C570: instruction-for-instruction
  the same structure. Fields of the global game object it reads moved by +8 (0x78 → 0x80,
  0x80 → 0x88, 0x88 → 0x90) and +0xC (0x91 → 0x9D); fields of the inner object (0x280, 0x2A0,
  0x70) are unchanged. Not hooked yet: it only matters together with the frame builder and its
  return-address identities.
- 4.04 regression (commit `885c229`, flat mono smoke test): passed. All table-resolved hooks
  land on the original 4.04 addresses; the game calls all three scene queries there.

### Third-person stereo core on 5.01 (mapping)
The second eye comes from the frame-factory hook (calls the factory twice, enqueues the second
frame itself); the view-rebuild hook sets the per-eye camera; gameplay entry maps frames to eyes on
the render thread; render-scene setup paces pairs. Located through the call graph of both builds
(Ghidra decompilation, local only) and the `CRenderCommand_RenderScene` / `CCustomCamera` RTTI:

| Role | 4.04 | 5.01 | Evidence / layout notes |
|---|---|---|---|
| Render-scene setup | 0x01553070 | 0x0227D1F0 | calls the factory, builds a RenderScene command |
| Frame-data factory | 0x016214C0 | 0x022C0820 | calls view rebuild, then the same wrapper |
| Scene enqueue | 0x01621FC0 | 0x022BE990 | same logic; render-context field +0x620 → +0x5440, scheduler global 0x057F5930 → 0x05A5B8F0 |
| View rebuild | 0x015FE550 | 0x02293240 | called from the factory |
| Factory → view rebuild return | 0x0162196D | 0x022C101A | |
| Wrapper → view rebuild return | 0x015FF863 | 0x02292EA7 | |
| Gameplay entry → frame builder | 0x01D00260 → 0x01D86400 (return 0x01D002CF) | 0x01D0C570 → 0x01C1A210 (return 0x01D0C5E1) | task +0x8 frame, +0x10 extra unchanged |
| `CCustomCamera` vtable (subobject +0x170) | 0x02D645B0 | 0x03810198 | RTTI complete-object locators |

Layout changes that block a direct port:
- Scene descriptor: the factory reads up to about +0xB765 in 4.04 (the mod copies 0xC000) and up
  to about +0xF714 in 5.01. The second-eye copy size must grow accordingly (to be confirmed).
- View array: indices 0x00–0xAB (position, angles, FOV, aspect, near/far, projection at 0x80,
  basis at 0xA0/0xA4/0xA8) are used identically. **Centre offset and viewport moved from
  view[0x100..0x103] to view[0x130..0x133]**; 5.01 uses 0x100–0x12F for matrix copies, so the
  hook's writes to view[0x100]/[0x102] must not run unchanged on 5.01. view[0x11A] has a new
  meaning as well.
- Ported through the address table (5.01 values in `src/engine_addresses.h`): frame factory,
  scene enqueue, view rebuild, gameplay entry, render-scene setup, `GetTopmostCameraObject`,
  the CCustomCamera vtable, both view-rebuild return addresses, the scene-descriptor copy size
  (5.01: 0x10000, minimum 0xF800) and the centre-offset/viewport index (`engine_view_centre()`,
  0x100 on 4.04, 0x130 on 5.01; all 30 accesses go through it). Frame builder, temporal writer,
  shadow cascade and the TAAU/DLSS hooks stay 4.04-only.
- Verified on 5.01 (flat, `mode=3`, OpenXR off): all of these hook; at runtime the director's top
  camera carries exactly the predicted 5.01 CCustomCamera vtable (0x03810198) and the scene flags
  read 0 in free roaming; the view rebuild accepts the gameplay camera and renders the eyes
  alternately per frame (two consecutive captures show the expected horizontal offset), as the
  4.04 flat stereo run does. The real dual render (two frames per Present) only starts with a
  valid HMD pose, so it needs an OpenXR run with the headset.
- 4.04 regression of this build (commit `328679e`, flat stereo `mode=3`): passed; the alternating
  eyes show the same offset as before and stay sharp (the mod's per-eye TAAU history).
- On 5.01 the alternating eyes blur: the game's own temporal anti-aliasing blends left and right
  frames, and the per-eye history only exists for 4.04 TAAU. The 5.01 VR baseline should use FXAA
  (no temporal history); the strict pair mode renders both eyes per Present, but consecutive
  frames still alternate eyes, so temporal AA would mix them there as well.
- Not ported yet: frame builder and temporal writer, which 4.04 needs for the asymmetric
  projection (`native_stereo=1`). On 5.01 the engine itself applies the centre offset at
  view[0x130] when building the projection, so a first headset test should start with symmetric
  projection (`native_stereo=0`) and then compare.
- Temporal writer located at 5.01 RVA 0x022BD750: same logic as 4.04 0x015E5A90 (writes the
  centre/jitter block of two views, calling the view rebuild after each). It shows the 5.01 frame
  layout: first view at frame+0x10 in both builds, second view at +0x5F0 instead of +0x520 (view
  stride 0x510 → 0x5E0), centre blocks at +0x4D0/+0xAB0 instead of +0x410/+0x920. 5.01 calls it
  from the frame builder once and from two other functions; render-scene setup no longer calls it,
  so the 4.04 return-address list does not carry over. Frame-builder offsets (+0x420/+0x930,
  +0x428/+0x938, +0x530, +0xA4C, +0x560) need to be re-derived with this stride.

## 2026-10-13

### Headset-free OpenXR runs (SteamVR null driver)
- The SteamVR runtime with its built-in null driver provides a virtual HMD (fixed pose, 72 Hz,
  configurable render size) with the full OpenXR frame loop: session, swapchains, xrWaitFrame,
  xrEndFrame. `scripts/smoke-test.ps1 -OpenXrRuntimeJson <SteamVR>\steamxr_win64.json` selects it
  for the game process only (`XR_RUNTIME_JSON`); the system runtime stays unchanged. `-IniSet`
  changes INI values for one run (`openxr.enabled=1`, `openxr.native_stereo=0`, ...).
- SteamVR needs `steamvr.forcedDriver=null`, `steamvr.requireHmd=true`,
  `steamvr.activateMultipleDrivers=false`, `driver_null.enable=true` and
  `steamvr.startMonitorFromAppLaunch=false`. Without the last one vrmonitor launches Room Setup
  for the uncalibrated null HMD, which sends the game a quit event.
- The null driver reports a constant orientation with 180° roll; use
  `openxr.hmd_roll_scale=0` in these runs, otherwise the scene renders upside down.
- Nothing about the headset path is covered (lenses, real tracking, Pico/VDXR specifics), but the
  complete mod pipeline runs: dual render, pair barrier, OpenXR submission, HUD/smoke routes.
  Successful `xrEndFrame` calls alone do not prove that images were submitted: check the
  `OpenXR layer transition` lines (and the null driver's "Headset Window"). The null HMD also
  enters standby after a few seconds without motion (session drops to SYNCHRONIZED); set
  `power.pauseCompositorOnStandby=false` and a long `power.turnOffScreensTimeout`. SteamVR reports
  every null-HMD frame as dropped on both builds; that counter is meaningless there.

### First dual render on 5.01 (Mode 3, symmetric projection)
- Verified unattended (smoke script, null HMD, `native_stereo=0`): the dual render starts, both
  eyes are produced per pair through the 5.01 frame factory / scene enqueue / gameplay entry,
  captures of consecutive presents show the expected horizontal eye offset, and the run ends
  normally. Scene-descriptor copy on 5.01: 0xFD20 bytes readable (the factory reads up to about
  +0xF714), so the 0x10000 copy size with zero-padded tail holds.
- Initially only ~25 presents/s with ~100 timed-out pairs per run. The new render-thread stack
  sampler (`[debug] thread_stack_sampler=1`, report through the test-mode `flight_dump` action)
  showed ~60% of the render thread inside DXC: the real-smoke world-up GS was recompiled on
  every call because its PSO creation kept failing. With a retry limit: ~90 presents/s.
- Cause of the PSO failure: the 5.01 root signature binds VS b0-b4 as VERTEX-only root CBVs and
  PS b0-b4 as PIXEL-only root CBVs, has no GS parameters and sets
  `DENY_GEOMETRY_SHADER_ROOT_ACCESS` (flags 0x1D). 4.04 has per-stage CBV tables including one
  for the GS (the smoke route copies VS table 3 into GS table 6). On 5.01 the mod now appends a
  GEOMETRY root CBV b1 to root signatures with that layout, drops the GS deny flag and binds the
  appended parameter to the VS b1 address at the smoke draw. The root signatures are created
  before the swapchain on 5.01, so the CreateRootSignature hook is installed from a
  D3D12CreateDevice hook on that build. Result: all three smoke projection PSOs are created,
  ~6 timed-out pairs per run (startup), Present pacing ~11 ms.
- Same as 4.04 (no port issue): the cinema detector's alternating "gameplay authority
  lost/confirmed" lines and the dual-render auto-start reason `automatic_full_vr`.
- Open on 5.01: the foliage native snapshot (V1521) falls back on every draw
  (`reason=graphics_state`): it expects the 4.04 VS CBV table with b0 and b12; on 5.01 b0 is a
  root CBV (parameter 5) and b12 sits in the b5-b15 table (parameter 17). Needs its own 5.01
  binding path.
- Not yet run with these changes: 4.04 regression (the 4.04 paths are unchanged by design:
  early hook and root-signature extension are 5.01-only, the smoke retry limit only matters when
  creation fails).

### Further 5.01 ports (verified with the null HMD unless noted)
- Frame builder (5.01 0x01C1A210, called from the gameplay entry, return 0x01D0C5E1) and the frame
  offsets its helpers read, all in the address table: secondary view core +0x600, centre/extent
  blocks +0x4E0/+0xAC0 (+8), input extent +0xBEC, camera transform +0x630. The builder reads the
  input extent at +0xBEC (4.04 +0xA4C) and passes frame+0x10 to the temporal writer, which writes
  +0x4D0/+0xAB0 relative to it. Enables the cinema/Full VR final-frame camera; not exercised by the
  smoke route (no cutscene). The native asymmetric route stays 4.04-only (temporal writer hook).
- `CCustomCamera.EnableManualControl` (5.01 0x01E0D800): the setter stores the flag at +0x269
  (4.04 +0x259) and copies the float pairs at +0x258/+0x260 (4.04 +0x248/+0x250). The camera
  authority snapshot reads the director's top camera with the same table offset, but that pointer
  carries the +0x170 subobject vtable, so its `top_manual` value is diagnostic only.
- `GetCameraDirection` (5.01 0x023826F0) through `src/prefix_hook.h`: relocates the verified 20-byte
  prefix (inc [rdx+0x30]; vmovss x2) that MinHook cannot decode. Called in gameplay, returns a unit
  direction.
- Viewport resolution (5.01 0x0228F3B0, same signature and logic; the DXGI desktop-size part moved
  into 0x0228E230): `render_width/height` now set the game's render size on 5.01.
- HUD composite: runtime pair VS 2668F02C9B6C7FDD / PS 0816B1C02F3BAF8B (the offline matcher had
  picked another VS). The 5.01 PS adds a colour-blindness filter on the scene colour
  (CustomPixelConsts row 17: mode .x, strength .w, active when .w > 0), otherwise it is the 4.04
  composite the replacement HLSL mirrors. Verified: per-eye HUD variants are created and the HUD
  shifts by ±36 px between the eyes.
- 5.01 anti-aliasing options (`user_config_matrix/pc/graphics.xml`): `AAMode` 0 off, 1 FXAA,
  5 FSR, 6 DLSS, 7 XeSS. VR baseline on 5.01: FXAA.
- The HUD frame scale is written to `dx12user.settings` only inside `witcher3.exe` (ctest no
  longer touches the user's settings).
- VDXR with the user's Virtual Desktop settings reports symmetric eye FOVs (centres 0.5/0.5), so the
  first headset run can use `native_stereo=0` without losing the optical centre.
- 4.04 regression of these changes (commit `33ae4d2`): flat stereo smoke run passed with the same
  hook set as the previous regression run; a null-HMD OpenXR run with the normal 4.04 VR
  configuration (TAAU, `native_stereo=1`, 1748x1468) passed as well: dual render, smoke projection
  PSOs and per-eye HUD PSOs created, 3 timed-out pairs, Present pacing ~11 ms. The 5.01-only
  paths (early CreateRootSignature hook, root-signature extension) stay inactive on 4.04.

### First headset run on 5.01 (Pico 4, Virtual Desktop) and fixes
- Run 1 (`33ae4d2`): session FOCUSED, but the headset stayed black. At startup 5.01 briefly
  presents an R10G10B10A2 backbuffer; the menu/panel projection path copied it into the RGBA8
  swapchain, the D3D12 debug layer rejects that copy, the XR command list failed to close and was
  never usable again, so no later frame carried a layer. The earlier null-HMD runs had the same
  failure (layer `none` after present 3). Fixed in `dd02d89` (format-family guard on the direct
  copy, recreate the list after a failed close; `[debug] d3d12_debug_layer=1` logs the debug
  layer's errors).
- Then both headset eyes flickered in gameplay (steady in menus and on the map), confirmed in the
  null-HMD headset view on 5.01 and absent on 4.04. Cause: `temporal_backend=taau` made the packed
  pair promotion wait for TAAU submissions that 5.01 never produces, so both eyes were fed from the
  alternating backbuffer. Fixed in `4ad8fbd` (5.01 forces the No-AA route). Null-HMD view: steady,
  one image per eye.
- The menu panel appears upside down in the null-HMD view only (180° roll of the null driver).
- Run 2 (`4ad8fbd`, Pico 4 / Virtual Desktop): image in both eyes, intro, menus and loading
  screens as on 4.04, gameplay smooth, but no usable depth; the user suspected swapped eyes.
  Confirmed without the headset: the test mode now also saves the two images submitted to OpenXR
  (`xr_eye0/1` captures). On 4.04 near objects shift left in the right-eye image; on 5.01 they
  shifted right. The built frames had the correct cameras (right eye +IPD along the right
  vector), so the swap happened when the presented backbuffer was tagged with its eye: 5.01
  records the backbuffer PRESENT barrier on the render worker inside the gameplay frame task,
  before that task's completion tag is queued, so the capture took the previous task's tag
  (the other eye). 4.04 records it afterwards on another thread. Fixed in `c892871`: a PRESENT
  inside the running frame task uses that task's own tag. Null-HMD captures now show the 4.04
  parallax direction. Headset check pending.

### First playable VR on 5.01 (headset run 3, `c892871`)
- Pico 4 over Virtual Desktop (VDXR), symmetric projection (`native_stereo=0`), 1748x1468 per eye,
  FXAA, No-AA route. Third-person gameplay in Kaer Morhen, indoors and on the balcony.
- Result (user): real 3D depth, correct in both eyes (checked with one eye closed at a time),
  intro, menus, loading screens and menu panel as on 4.04, performance subjectively close to 4.04,
  fire/smoke, HUD and trees look right. Log: every gameplay projection submits the packed pair
  (one image per eye), no timed-out pairs, Present pacing ~7.4 ms.
- Open:
  - Distant water (river seen from the balcony) slowly alternates between dark and light (about
    once per second, also with camera movement), in both eyes at the same time as far as the user
    can tell. So probably not an eye-alternation artefact; candidates are a reflection/water shader
    or exposure effect, or a mod hook acting on it on 5.01. Not yet checked flat (without the mod)
    or on 4.04 at the same spot.
  - Colour saturation in VR felt lower than on 4.04 (subjective). The mod passes colours through
    unchanged on both builds (monitor and submitted eye image of the same frame have equal mean
    saturation). 2026-10-14, balcony save made on 4.04 (5.01 loads it via Continue), null-HMD and
    flat captures of the same spot, mean saturation / value: 5.01 flat mono 0.244 / 0.395, 5.01 flat
    stereo (alternating eyes) 0.243 / 0.395, **5.01 OpenXR 0.150 / 0.525 (hazy, washed out)**, 4.04
    OpenXR 0.213 / 0.448. So the haze is specific to the 5.01 OpenXR path, not the game itself and
    not the eye alternation. Narrowed down further (same spot, mean saturation / value): flat with
    the forced 1748x1468 render size 0.247 / 0.407 (vivid), OpenXR without HMD camera
    (`hmd_freelook=0`) 0.148 / 0.482, OpenXR mono without dual render 0.154 / 0.494, OpenXR with the
    game's own projection (`hmd_compositor_only=1`, view parameters identical to flat) 0.157 / 0.462.
    So render size, HMD camera, dual render, eye alternation and projection are ruled out, and so is
    the mod's replacement HUD composite (VR with `[debug] disable_hud_composite_replacement=1`:
    0.152 / 0.491). Indoors there is no difference (flat 0.742 vs VR 0.732). **Cause: the 5.01 light
    shafts ("God rays", `[PostProcess] AllowShafts`, on by default in both builds).** With the sun in
    view 5.01 lays a bright veil over the whole image, also flat without OpenXR (camera tilted
    towards the sun: 0.186 / 0.509 vs 0.273 / 0.351 looking down). The wider VR field of view keeps
    the sun or a large part of the sky in view, so the veil is almost always there. With
    `AllowShafts=false`: flat towards the sun 0.266 / 0.443, OpenXR balcony 0.269 / 0.465 (vivid,
    more saturated than 4.04 OpenXR at 0.213). Not a mod defect; the 5.01 VR settings profile
    switches light shafts off (to be applied by the build-aware launcher later). The 5.01
    settings add `[PostProcess] WaterFogPerPixel=true` (also of interest for the water flicker). The water flicker does not occur on 4.04 at the same spot.
  - Aiming (crossbow) untested; cinema camera and cutscenes not yet checked in the headset.
  - Not ported: foliage native snapshot (V1521), native asymmetric projection, TAAU/DLSS/RT
    backends.

### Rough VR performance comparison (2026-10-14)
- SteamVR null driver at 240 Hz (so `xrWaitFrame` does not cap), same balcony save on both builds,
  15 s standing plus 8 s slow camera turn, no captures, identical diagnostic settings, AMD RX 7900
  XTX class GPU. One run each, so only the direction is meaningful.
- Mean time per Present in gameplay: 5.01 (FXAA, No-AA route) ~8.4 ms at 1748x1468 and ~8.8 ms
  at 2448x2448 per eye; 4.04 ~15 ms in all three variants (TAAU at both sizes, and FXAA with
  `temporal_backend=none` at 1748x1468). SteamVR app CPU/GPU time: 5.01 ~10.5/4 ms, 4.04
  ~11.7/3.3 ms.
- 5.01 is not slower in VR; on this machine it delivers about 1.8x the frame rate. Both builds
  are CPU-bound here: 2.3x the pixels per eye barely changes the frame time, so a GPU-limited
  comparison (weaker GPU) is still open.
- The mod's diagnostics are expensive: the same 5.01 run (1748x1468) with all `[debug]` switches
  off (`logging_enabled`, `runtime_diagnostics`, both flight recorders, the TAAU-drop, cinema,
  first-person and world-marker diagnostics) cuts SteamVR's app CPU time from 10.4 ms to 6.0 ms
  per frame and GPU time from 3.9 ms to 2.5 ms (about 40 % less CPU). The numbers above were all
  measured with diagnostics on, so they overstate the cost for normal play. Turn diagnostics off
  for playing and for performance judgements; without them the mod writes no log, so smoke
  tests need them on (`-IniSet 'debug.logging_enabled=1,debug.runtime_diagnostics=1'`).

## 2026-10-15

### Headset play session at 90 Hz (diagnostics off)
- Pico 4 over Virtual Desktop at 90 Hz, same FOV and render size as before, all `[debug]`
  diagnostics off (no log).
- Cutscenes work in the headset, including the cinema camera position.
- Combat (combat tutorial, first ghoul fight) works well. Horse and crossbow not yet tested.
- New findings (details in `remaster-open-issues.md`): background trees in the first Ciri cutscene
  follow the head; the distant river switches between blue and white with the head pose (also per
  eye, light shafts off); one kind of grass is always almost black (courtyard and elsewhere); the
  background-tree problem also appeared in a second cutscene. Overall: nice and playable at 90 Hz.

## 2026-10-16/17

### Black grass: AMD driver, not the port
- One kind of grass rendered solid black everywhere outdoors. Reproduced without a headset with an
  outdoor save, both with OpenXR (null driver) and flat without OpenXR. Not changed by any of: ray
  tracing on, the texture keys copied from the 4.04 profile removed, grass/SpeedTree/foliage values
  at their 5.x defaults, FSR instead of FXAA, the game's native 2560x1440 without the forced render
  size (where the mod no longer changes rendering).
- Community reports describe the same black grass on Radeon GPUs since the 5.0 update. The game's
  launcher also asks for a newer driver. The automatic AMD update offered only Adrenalin 26.8.1;
  26.9.2 WHQL (full download from the AMD website) fixes it: grass correct flat and in the OpenXR
  eye images with the same save and script.
- AMD users need Adrenalin 26.9.2 or newer for 5.x.

### Test action for head motion
- New script action `hmd <yaw> <pitch>` turns the located OpenXR head pose, so head-motion bugs can
  be reproduced with the static null HMD (verified: 30 degrees yaw and -25 degrees pitch turn the
  submitted eye images as expected).

### Cutscene background following the head: fixed (`8d94088`)
- In some cutscenes trees and sky stayed fixed in the image while the head turned (reported from
  the headset on 2026-10-15). Reproduced without a headset with a 5.01 checkpoint before an evening
  cutscene and image pairs at 0 and 20 degrees synthetic yaw: characters and ground shifted, trees
  and sky did not move by a pixel.
- Cause: these cutscenes reuse the native camera stored in the frame data, so the mod's Full VR
  fallback (`prepare_full_vr_frame_camera`) writes the HMD-corrected camera into the frame
  itself. It corrected only the primary view at frame+0x20; the frame carries a second camera
  copy right after it (`FrameSecondaryViewOffset`, 0x600 on 5.01, 0x530 on 4.04), and sky and
  trees read that one.
- Fix: mirror the corrected camera into the secondary view for the frame build and restore it
  afterwards, like the primary. Verified with the null HMD (whole image turns together) and in
  the headset (Pico 4, Virtual Desktop): background no longer attached to the head.
- Found in the same scene: a cutscene camera light that follows the head; fixed in `64b7aad`
  (camera lights placed with the game camera's yaw, see open issues).

### Both cutscene fixes also apply to 4.04 (2026-10-17)
- A 4.04 checkpoint before the same evening cutscene (made flat on 4.04) loads on 4.04 and on 5.01.
  On 4.04 the cutscene also takes the Full VR reused-camera fallback.
- 4.04 without the fixes (build `bbb0231`, No-AA route, null HMD, 20 degrees synthetic yaw):
  characters and ground turn, trees and sky stay fixed in the image, the same as 5.01 before the
  fix. So upstream 4.04 has the background problem too.
- 4.04 with the fixes (`7cbef19`): the whole image turns together; the secondary-view mirror runs
  (offset 0x530, 1296 bytes); the camera light hook at 0x718310 is active and replaces the
  composed yaw (129 degrees) with the game camera's (109 degrees). The TAAU route runs through the
  scene without errors (its desktop captures do not show the HMD view, so only stability was
  checked there).
- Open: headset check on 4.04.

## 2026-10-22

### Square render size breaks 5.01 with an upscaler
- With a symmetric full field of view (Virtual Desktop FOV tangent 100/100, about 104 x 104
  degrees) VDXR recommends a square per-eye size (2880x2880). With that size forced and the game's
  FSR upscaler on (`AAMode=5`), 5.01 draws sky and clouds only into a top-left rectangle (width
  scaled once, height twice by the upscale ratio: 1920x1280 at 2880x2880, Quality) and the camera
  looked unstable in the headset. Without per-eye FSR the same build crashed reproducibly while
  loading.
- Reproduced with the null HMD and also flat (OpenXR off), at 1872x1872 too. FXAA at 2880x2880,
  and 1872x1572, 2888x2880 and 2880x2888 with FSR are fine: only exactly square sizes fail.
- Workaround: on 5.01 a square `render_width/height` drops 8 rows (2880x2872, 0.3 % aspect
  error) for the game viewport and the OpenXR swapchain. Verified with the null HMD: no crash,
  full sky; headset check open.

## 2026-10-23: taken over from kaarele/witcher3-remastered-vr

The following sections come from the port status log of
[kaarele/witcher3-remastered-vr](https://github.com/kaarele/witcher3-remastered-vr) (MIT, state
`e729bd9`), taken over feature by feature as decided on 2026-10-22. Measurements in his sections
were made on Linux/Proton with NVIDIA unless stated otherwise; our own results follow each section.

### Fixed foveated rendering, Phase 0: VRS measurement build (`[vrs] mode=3`)
- Purpose: measure the most variable rate shading can save before building per-eye foveated
  rate maps. Mode 3 shades the scene passes at one uniform coarse rate everywhere (centre
  included), so it is for measurement only. Default `mode=0` installs no detour and changes
  nothing; modes 1/2 are reserved and currently mean off.
- Classes come from each graphics PSO's render-target signature at creation (scene depth
  D32_FLOAT_S8X24, one sample): `gbuffer` = 4 RTs RGBA8, RGBA8, RGBA8, RGBA16F velocity;
  `decal` = 1 or 3 RGBA8 RTs; `scene_hdr` = RT0 RGBA16F (forward/transparent, sky, ocean, light
  volumes). Everything else (shadows, UI on D24S8, post passes without depth, HUD composite, the
  mod's own PSOs) stays at 1x1. `RSSetShadingRate` is called at SetPipelineState only when a
  list's rate changes; Reset/ClearState/Close return the record to 1x1 and the list is classified
  again on its next bind. Bundles, compute lists, the XR list and ReShade's list are never
  touched. The mod's own terrain motion replay draw runs at
  1x1; its smoke/focus-fire PSO substitutes replace one engine draw and keep that draw's rate.
- Startup logs `VRS caps` (OPTIONS6: tier, tile size, additional rates); tier below 1 turns it
  off, and 2x4/4x2/4x4 fall back to 2x2 without additional-rate support. Every 600 Presents a
  `VRS census` line gives Presents/s and per-class bind counts for the window, the list states,
  and `unknown_pso_binds` (binds of PSOs that neither creation detour saw; it should stay 0, or
  the measured ceiling is too low). The first bind of each classified PSO logs one `VRS pso` line
  (64 at most), and the first 8 unknown binds log their PSO.
- Measurement INI: `[debug] runtime_diagnostics=0` (`logging_enabled` does not matter, so the
  launcher's or a test run's diagnostics-off state works); `[vrs] mode=3`, `uniform_rate=2x2`,
  `classes=gbuffer,decal,scene_hdr`, `log=1`. The VRS lines are the only ones written to
  `witcher3vr.log` in that state.
- Baseline: the same INI with `uniform_rate=1x1`. It runs the same detours and census but never
  calls `RSSetShadingRate`, because every list record starts at 1x1. A `mode=0` run writes no
  census, so it can only be timed from outside the mod.
- This fork (AMD GPU, Windows, SteamVR null driver): taken over unchanged and off by default.
  `scripts/smoke-test.ps1 -IniSet` can now set keys of sections that are missing from the INI,
  such as `vrs.mode=3`.

### Descriptor metadata store (`[engine] descriptor_metadata_store`)
- Problem (null HMD, 5.01, Proton): the `CopyDescriptors`/`CopyDescriptorsSimple` detours took
  about 15% of the engine render thread and 16% of both RenderDispatcher threads. Every copied
  descriptor did several hashed lookups (Witcher Senses cache, 1M-slot CBV table, resource
  mirror), and each CBV miss, i.e. every non-CBV source, also locked a shared fallback-map mutex.
  `[perf] skip_descriptor_tracking=1` raised CPU-bound throughput from 69 to about 100 eye
  renders/s; the render thread's job wait at 0x141D335A9 fell from about 3.2 to 1.0 ms.
- `shadow` (default): one 48-byte entry per descriptor holds every metadata kind (CBV address and
  size, retained-HUD resource and format, Witcher Senses target). Entries are ordered by CPU
  handle in lazily allocated pages of 2048 granules. The granule is the largest power of two
  dividing the CBV_SRV_UAV increment: 32 on NVIDIA and on vkd3d-proton's default path, the
  native descriptor size on its embedded/descriptor-heap paths (64 on RDNA2/Steam Deck, 128 on
  Intel). Handle bits below the granule (vkd3d-proton's per-heap tag) are part of the page key,
  so heaps whose handle windows overlap never share entries. A copy walks source and destination
  entries run by run under a per-entry seqlock, with no hashing or lock; a per-thread page
  cache resolves the pages. Waits on a writer pause, then yield the core. The startup log has
  `Descriptor metadata store=...` (in the census log during a measurement run); an increment
  that is not a multiple of 8 keeps `legacy`.
- Deliberate difference: a copy now gives the destination exactly the source's metadata, empty
  included. `legacy` kept the destination's old CBV/resource entry when the source had none.
  The shadow store also never evicts (the legacy Witcher Senses cache and the full legacy
  resource table could lose entries). The smoke lookup finds handles the legacy one could not:
  those in the fallback map, and descriptors briefly mid-write (up to 8 attempts instead of 1).
  Witcher Senses lookups wait for a writer instead of giving up after 3 attempts. All of these
  only add hits. TAAU/RT keep the `g_resource_descriptors` map path unchanged under
  `g_reverse_mutex`.
- `legacy` runs the previous code; its CBV lookup no longer takes the fallback mutex on an empty
  probe slot (slots are never cleared, so such a handle cannot be in the map).
- Memory: 96 KiB per touched page, never freed; a fully used 1M-descriptor heap is 48 MiB. Each
  census has `PERF descriptor store=... pages=... shadow_mib=...` and guard counters
  (`directory_overflows`, `alloc_failures`, `owner_collisions` (should stay 0),
  `long_waits`); a legacy run logs `PERF descriptor store=legacy`. One line warns past 4096
  pages.
- `[perf] descriptor_shadow_verify=1` (needs the VRS census log) keeps both stores and compares
  every lookup. Each census adds a `PERF descriptor verify kind=...` line per kind with
  `+window/total` counts: match, empty, legacy_only_stale (expected: legacy kept stale data
  after a copy), legacy_only (shadow lost data), shadow_only (legacy evicted or missed),
  differ, transient (a difference that did not repeat on a second look) and copy_source_lost
  (copies whose legacy source had data the shadow source lost). The first 20 examples of
  differ, shadow_only and legacy_only are logged once.
- Status: on by default; verified with the null OpenXR runtime; headset check on Linux done
  (2026-10-24, see below).

### Render-thread CPU trims (descriptor copy, aim detector, pair barrier)
- Descriptor copy, shadow store (`copy_descriptor_shadow_ranges`): both copy detours read one
  atomic route mask instead of about eight predicate chains per call. The mask holds only terms
  that depend on the INI and build constants; it is computed in `load_config` and again when the
  store falls back to legacy. The runtime-variable terms of `descriptor_metadata_hooks_needed()`
  (native-asymmetric state, cinema panel, AFW) are evaluated in full only when the configured
  terms are all off. The startup log has `Descriptor copy routes=0x...` (in the census log
  during a measurement run).
- Per copy: switches are read once per call instead of once per run. The last source and
  destination pages are kept across runs, so a gather looks its destination page up once. With
  one entry per descriptor (stride 1, NVIDIA/vkd3d-proton) the run limit needs no division.
  The run minimum no longer uses the initializer-list `std::min`.
- Per descriptor: source and destination are read header first. A source without metadata
  kinds (or held by another owner) loads no value fields. An empty copy onto an entry that
  already reads as empty is skipped: no owner stamp, lock or store. Owner bits alone are not
  observable: every consumer checks the kind bits, and under verification also the
  copied-empty markers, which count as content here. No new key: `[engine]
  descriptor_metadata_store=legacy` bypasses the shadow copy entirely, and
  `[perf] descriptor_shadow_verify=1` checks it (expected: differ 0, legacy_only 0).
- Aim detector (`sample_aim_pso_probe`, feeds `g_aim_crosshair_last_present`): the 6x1 draw
  check no longer takes `g_reverse_mutex` or runs `strstr` on the draw source. Every record into
  `g_pipeline_infos` refreshes a 4-slot lock-free set of PSOs recorded with the AimProbe VS/PS
  pair. A PSO recorded again with another pair leaves the set, so the set stays equal to the map.
  A fifth AimProbe PSO logs `Aim probe PSO set full` and the detector goes back to the locked
  map lookup. With `[debug] first_person_aim_diagnostics=1` every candidate draw is also checked
  against that lookup: `FPAIM probe set hit ... lookup=1` (first 4), `FPAIM probe set mismatch`
  (must never appear).
- Strict-Stereo pair barrier (`wait_for_engine_pair_completion`): the spin before parking is a
  pause budget, `[engine] pair_barrier_spin_pauses` (default 4096, roughly 60-130 us), instead
  of a ~200 us window that called `QueryPerformanceCounter` (a syscall under Proton) on every
  pause. `0` restores the timed spin. Measurement runs log `PERF pair_barrier_spin_pauses=...`.
- This fork (AMD Radeon RX 7900 XTX, Windows, SteamVR null driver at 240 Hz, 1872x1572
  per eye, FXAA, diagnostics off, scripted benchmark with about 70 s of gameplay): SteamVR application CPU
  time per frame 13.77 / 13.85 ms with the previous release DLL, 10.12 / 10.14 / 10.10 ms with the
  descriptor store and CPU trims (about -27 %); GPU time unchanged (4.2 ms). Verification run
  (`descriptor_shadow_verify=1`, census with `[vrs] mode=3 uniform_rate=1x1`): differ 0,
  legacy_only 0, shadow_only > 0 (extra hits, as expected); increment 32, no overflows,
  collisions or long waits. Smoke test with diagnostics passed; eye images correct.
  4.04 checked on 2026-10-24 (Windows): smoke run and verification census green (differ 0,
  legacy_only 0).

## 2026-10-24: first headset run on Linux

- Setup: GOG 5.01 in Heroic 2.22 (Flatpak), GE-Proton 11, WiVRn 26.9 (per-user Flatpak) with a
  Pico 4 over Wi-Fi, laptop with an AMD integrated GPU (Radeon 890M). Stereo, FXAA, 1280x1024 per
  eye, diagnostics on. DLL built on Linux with clang-cl from this repository.
- Heroic's Flatpak sandbox needed a `flatpak override` for the active-runtime file, the WiVRn
  Flatpak and the WiVRn socket, plus `PRESSURE_VESSEL_IMPORT_OPENXR_1_RUNTIMES=1` in the game's
  environment (setup in `LINUX.md`, "Heroic with WiVRn"). Proton's `wineopenxr` handled D3D12
  without further setup in the prefix.
- Result: `xrCreateSession(D3D12)` succeeded on the first try, session focused about 9 s after
  start; full stereo 3D in the headset while walking around. WiVRn reports symmetric FOVs
  (about +-52 degrees) and recommends 2592x2592 per eye for the Pico 4. The frame rate on the
  integrated GPU was too low to play smoothly, but enough for compatibility tests.
- Headset check of the descriptor store and CPU trims on Linux, DLL from `remaster` 5a495d5, same
  setup:
  - Verification run with the null runtime (`descriptor_shadow_verify=1`, census with `[vrs]
    mode=3 uniform_rate=1x1`): vkd3d-proton uses `increment=32 stride=1`, the path not seen on
    Windows/AMD. differ 0 and legacy_only 0 in every census; no overflows, allocation failures,
    owner collisions, increment mismatches or long waits. The short smoke script made no CBV or
    Witcher Senses lookups, only resource lookups.
  - Headset run by hand (mouse and keyboard, about 2.5 minutes, Witcher Senses used several times):
    no flickering or wrong textures, no differences between the eyes.
- The river seen from Kaer Morhen (open issue "Distant water switches between blue and white")
  looked correct in the headset. The Windows observation predates `configure` turning off
  screen-space reflections and the AMD driver update; which of them matters is not known.

## 2026-10-24: SteamVR null-driver smoke on Windows

- Build: `remaster` 9e19cef (no DLL source change since 0607003; the DLL is byte-identical to that
  build), MSVC 14.51 Release, CTest 99/99.
- `scripts/smoke-test.ps1` with the default `smoke-continue-remaster.txt`, diagnostics on,
  `openxr.enabled=1,openxr.hmd_roll_scale=0` and SteamVR's `steamxr_win64.json`; SteamVR null
  driver at 240 Hz, AMD Radeon RX 7900 XTX.
- Result: PASSED in 93 s, 14/14 captures, gameplay reached, the game closed itself through the menu
  (one stick flick up), virtual GameInput gamepad, dual render started. `xrCreateSession(D3D12)`
  succeeded; stereo-array swapchain at the INI size 1872x1572 (runtime recommendation 1488x1560,
  forced as intended). Eye pairs from 53 s to 78 s; the one at 48 s comes right at the end of the
  load and has no pair, as before. The 57.5 s pair shows the same scene in both eyes with plausible
  parallax and correct colours. No failed, exception or device-removed lines in the log.

## 2026-10-24: pair barrier run-ahead, taken over from kaarele/witcher3-remastered-vr

From kaarele's port status log (state `e729bd9`, MIT), as in the 2026-10-23 sections. Parts that
refer to features not yet taken over are marked; our own results follow.

### Strict-Stereo pair barrier run-ahead (`[perf] pair_barrier_lag`)
- Problem (null HMD, 5.01, Proton): after RenderSceneSetup queues both eyes of pair P, the game
  (main) thread waits in `hook_engine_render_scene_setup` until P has rendered
  (`wait_for_engine_pair_completion`). The next game tick therefore never overlaps rendering, and
  the render thread idles in the engine's command-ring wait (0x141C69AE0, ~26% of its samples)
  for a whole tick per pair.
- `pair_barrier_lag=1` (5.01 only; other builds log it and keep 0) waits for the pair queued by
  the previous tick instead, so tick P+1 runs while P renders: at most one pair of run-ahead.
  The masks and floors of a pair are still settled by the same wait, one tick later; a pair is
  never released on its first eye (that would drop its second completion, its captures and its
  0x3 mask). A tick that queues no pair (menu, loading video, retry window) waits for the
  pending pair; a pending pair from before a route reset (new capture generation) is dropped
  without waiting, because it can no longer complete. Default 0: unchanged behaviour.
- Audit of state that assumed one pair in flight:
  - The right-eye scene descriptor copy was indexed by `present % 16`; with lag 1 every pair gets
    its own slot of the 16 (a counter), since the next factory can run before the Present count
    moves.
  - Capture ring: a full ring drops the capture, it never overwrites a slot in use (fence and
    `recording_pending` checks). With lag 1 the ring has 4 slots per eye instead of 3, because
    the render thread no longer idles through the tick while the GPU still holds the oldest slot.
    The census counts dropped captures (`ring_full`).
  - Pair-frozen views, HMD pose snapshots, FOVs and frame tags travel with the frame data
    (`g_engine_dual_frame_eyes`, pruned only 256 pairs back). The live HMD globals (`g_xr_views`,
    `g_hmd_*`) are written and read on the game thread (pair factory, view rebuild); render-thread
    hooks read the frame tag instead. kaarele's audit also covers his native-asymmetric,
    shadow-cascade, temporal-matrix and world-marker camera rings, the world-marker hook and the
    per-eye DLSS guards; those features are not in this fork yet.
  - Pair pose lead: the pose was predicted 2 display periods after the last completed frame, which
    assumes no run-ahead. Every pair now remembers the completed time its pose was located from,
    and its first real publication measures how many periods passed (average over pairs). With
    `pair_barrier_lag=1` and `pair_pose_lead_adaptive=1` the rounded average (1-6) replaces the 2
    after 8 samples.
- Census (VRS census log), one line per window: `PERF pair barrier lag= waits= waits_per_present=
  ms_per_wait= ms_per_present= max_ms= long_waits= timeouts= drains= stale= masks= ring_slots=
  ring_full= pose_lead= observed_lead= lead_samples=`. `ms_per_wait` is the game thread's wait per
  pair (lag 0 expected about one pair's render time, lag 1 near 0 when the render thread keeps
  up); `masks` (completion-mask backlog) must stay small; `timeouts` and `ring_full` should stay 0.
  The pipeline flight recorder still times the wait as `EnginePairWait`.
- kaarele's status: off by default; with lag 1 the game thread's wait per pair fell to near 0 with
  no timeouts; CPU-limited headless runs gave about 15% more frames per second. With lag 1 the eye
  rendered second showed moving characters one game tick ahead, fixed by
  `pair_enqueue_after_fence` (next section); with the fix, lag 1 is used in his headset setup.

### Same animation pose in both eyes with run-ahead (`[perf] pair_enqueue_after_fence`)
- Symptom (run-ahead `pair_barrier_lag=1`): moving characters (Geralt running, NPCs walking) are
  in different animation poses and positions per eye, while the camera and the static world stay
  identical; the affected eye flips between the same tick and the next one, which shows as
  stutter. (With kaarele's shadow reuse, not in this fork, the pose difference also turned into
  dark/light patches.)
- Cause: 5.01 sends skinning and relink updates (pose slot, localToWorld, bbox) through the batched
  ParallelRenderCommands queue, not through the command ring: producers append (renderer vtable
  +0x300), constructing any `CRenderCommand_RenderScene` or `CRenderCommand_Fence` publishes what
  was appended (renderer vtable +0x2F8), and every frame build applies what is published at that
  moment (`ParallelRenderCommands::FlushCommands` 0x01C1CA10, called by the frame builder, so once
  per eye). RenderSceneSetup (0x0227D1F0) calls the frame factory (0x0227D97D), waits on the fence
  that the previous tick's Fence command signals after that tick's primary eye (0x0227D9F4), then
  commits the primary RenderScene and the next Fence command. The factory hook queued the duplicate
  eye (rendered first) inside the factory call, before that wait. With lag 1 tick N+1 therefore
  published its batch while pair N's second eye (the primary, left by default) was still queued, and
  that eye applied it: tick N+1 poses and positions with tick N's camera.
- Fix (`pair_enqueue_after_fence=1`, default): inside RenderSceneSetup the factory hook keeps the
  duplicate and its reference in a per-thread slot instead of queuing it. A detour on the
  CRenderFence wait (vtable +0x18, 0x01CABDE0) queues it as soon as the wait called from
  RenderSceneSetup (return 0x0227D9F7) has returned, before the primary is committed. The duplicate
  still renders first and the primary second, and both publishes of tick N+1 follow pair N's Fence
  command, as with one eye. Barrier masks, pair/eye/generation tags, capture rings and DLSS slots
  are unchanged; with lag 0 the order changes the same way (the wait returns almost at once there).
- Checks: the wait's code (18 bytes, unique), the factory call and the fence wait call in
  RenderSceneSetup (bytes ending at both return addresses), and per setup call that the renderer
  already has a fence (+0x1D0) whose vtable wait is the hooked one. Otherwise the duplicate is queued
  in the factory as before: other factory callers, the first setup call (it creates the fence and
  does not wait), a mismatch. A duplicate still held when RenderSceneSetup returns is queued then,
  after the primary, before any pair barrier. Each duplicate is queued and released exactly once.
- `0` restores the old order. 5.01 only; other builds keep 0.
- Census (VRS census log), one pair of lines per window:
  `PERF pair enqueue after_fence= hooked= deferred= late= replaced= factory outside= other_caller=
  no_fence= fence_class= unhooked=` (`deferred` should count one per pair, the others stay near 0)
  and, from a probe on FlushCommands that sums the staged entries (count at +0x15C, 17 buckets of
  12 bytes) before each flush, `PERF parallel flush first= first_entries= second= second_entries=
  second_nonzero= second_max= second_eye= untagged= untagged_entries=`. The role comes from the frame
  tag: the first flush of a pair id is the eye rendered first. Expected: `second_entries` about 0
  with the fix; with `pair_enqueue_after_fence=0` and lag 1, tens to hundreds per pair at the second
  eye while characters move. The probe reads the counts without the bucket locks.
- kaarele's status: verified with the null OpenXR runtime (zero IPD, symmetric FOV, Geralt walking
  and running past NPCs; the largest left/right difference on moving characters fell from about 110
  to about 2-3) and confirmed in the headset.

### This fork: results (2026-10-24)
- AMD Radeon RX 7900 XTX, Windows, SteamVR null driver at 240 Hz, 1872x1572 per eye, FXAA. Build
  and CTest 99/99 green (new address-table check: the RenderSceneSetup factory call bytes reach
  FrameDataFactory).
- Smoke run with `pair_barrier_lag=1`, diagnostics and census: PASSED, 14/14 captures, gameplay
  reached, game closed itself; eye pairs correct. Census in gameplay: about one `deferred` per pair,
  `late`, `replaced` and the factory reasons 0; `second_entries=0` (both eyes see the same tick);
  `timeouts=0`, `ring_full=0`, `ring_slots=4`, `masks` 2-3.
- Census benchmarks (about 70 s of gameplay): the game thread waited 6.8-7.3 ms per pair with lag 0
  and about 0.001 ms with lag 1. Both runs held exactly 120 Presents/s (60 pairs/s): the windowed
  desktop swapchain caps Present at the monitor rate, so this setup cannot show the throughput gain
  kaarele measured. SteamVR application CPU time per frame is unchanged (10.2-10.3 ms in all
  variants; run-ahead overlaps work, it does not remove it). With lag 0 the enqueue after fence is
  also active: one `deferred` per pair, `second_entries=0`.
- The measured pose lead in this setup is about 8 periods at 240 Hz (one pair takes about 33 ms);
  the adaptive lead uses the maximum of 6. At 90 Hz in a headset it should be 2-3.
- 4.04 (smoke with `pair_barrier_lag=1` requested, census): PASSED, gameplay reached; the log shows
  `pair_barrier_lag=0 requested=1 build=next-gen-4.04` and `pair_enqueue_after_fence=0`, so 4.04
  keeps the old order.
- Not taken over: kaarele's pair rate limit (`[openxr] pair_rate_divisor`, measured by him as not
  worth using) and the world-marker part of the audit (the world-marker hook is not in this fork).
- Open: headset check (smoothness, latency, moving characters) with `pair_barrier_lag=1`.

## 2026-10-24: per-eye upscaler and motion vectors, taken over from kaarele/witcher3-remastered-vr

From kaarele's port status log (state `e729bd9`, MIT). His tests ran on Linux/Proton with an NVIDIA
RTX 3080 and a Meta Quest 3 through WiVRn unless stated otherwise; our own results follow.

### DLSS SR on 5.01 under Proton
- Proton blocks it before the mod does anything: 5.01 skips its Streamline setup when
  `ntdll!wine_get_version` exists. The DLL now NOPs that jump in memory at load (exact 5.01 build,
  18 context bytes checked), on by default with `temporal_backend=dlss`.
- Flat (no OpenXR): Streamline 2, `_nvngx` and `nvngx_dlss` load, no Streamline errors, DLSS image.
- Strict Stereo: the game evaluates DLSS once per eye frame through one state and viewport, so one
  history mixed both eyes. Fix: hooks on the constants builder, input prepare and SR apply give
  each eye its own Streamline viewport (engine id, +0x100 for the right eye) and their own copy of
  the state's frame guards (both eyes of a pair share `frame_data+0xC44`, so the second eye's
  constants were otherwise skipped). The per-eye motion-vector camera record (V14003) is ported
  (builder 0x02291600, view+0x530). Null HMD: every pair gets constants/prepare/apply for both
  viewports, 0 Streamline errors, both eyes clean and consistent (no blending), same frame rate
  as FXAA (CPU bound).
- Status: tested in the headset (DLSS Quality to DLAA).

### Same jitter and noise in both eyes (`remaster_pair_jitter`, `remaster_pair_noise`, 5.01)
- Symptom (owner, headset): fine detail such as Geralt's outfit looks noisy in VR, worse than on a
  flat screen; very noisy at DLSS Balanced, barely acceptable at Quality.
- Cause found statically:
  - The frame builder (0x01C1A210) asks the jitter generator (0x01C0A9B0; Halton(3,2) of
    index + 1, or the FidelityFX query for FSR) for the current jitter with the render counter
    (render context +0x7F0) and for the previous jitter with counter - 1.
  - The counter is advanced once per engine render (0x01BF85A2, `inc [extra+0x1B8]`), so in
    strict Stereo the eyes take turns: each eye's own DLSS history only sees every other sample
    (one half of the pixel in y), the two eyes never use the same offset, and the "previous"
    jitter is the other eye's.
  - The same counter, copied to frame_data +0xC40, is the GTAO noise index (& 63, 0x01D1A0AD)
    and the screen-space shadow noise input (0x01C6D1AA), so each eye gets a different noise
    pattern and each eye's GTAO history only 32 of the 64.
- `remaster_pair_jitter=1` redirects the generator's two calls in the frame builder (call-site
  redirect, code checked first): both eyes of a pair use the sample for the pair index, the
  previous sample is the one for the pair before (what this eye used last), and each eye's
  history steps through the whole sequence. The game builds the projection, the previous
  projection and the DLSS constants from these values, so they stay consistent.
- `remaster_pair_noise=1` replaces the two 7-byte loads of frame_data +0xC40 with a call into a
  small stub that returns the pair index. Other users of +0xC40 are unchanged, in particular the
  DLSS once-per-frame checks (0x01B7E0A0 and its siblings compare it with the last frame they
  handled, so both eyes must keep distinct values there).
- Pair index: the tag the mod gives every duplicate-render pair (same for both eyes, also with
  run-ahead); renders without a tag keep the game's counter.
- Status (2026-10-22, 0.1.3): on in the release ini; tested headless (zero-IPD left/right disagreement 3-4x lower) and in the headset. Census line `PERF pair temporal jitter_calls= jitter_pair=
  previous_pair= noise_reads= noise_pair=`.

### Second eye keeps object motion (`remaster_pair_previous_transforms`, 5.01)
- Symptom (owner, headset): with DLSS Quality/Balanced/Performance the left eye was more jagged
  and flickered on moving characters (Geralt's armour). With FSR 2 per eye at 63 mm IPD, the left
  eye smeared a running Geralt. The right eye was clean.
- Cause: every eye render gets its own frame index:
  - the collector init 0x141BF84D0 increments scene+0x1B8 and copies it to collector+0xB0;
  - the right eye renders first in each pair.
- The writers of a proxy's previous transform copy +0x40 to +0x80 and stamp "previous valid" (+0xC0)
  as last-visited index (+0xEC) + 1:
  - relink 0x141D46670;
  - UpdateTransform 0x141D46AA0 (vtable +0x50);
  - decal 0x141CF5A10.
  The tick's updates are applied in the first eye's flush, so the stamp matches only the first
  eye. The second eye treated moving objects as static (camera-only motion vectors).
- Proof: swapping the render order (`taau_reverse_eye_order=1`) moved the smear and the lower
  detail to the right eye (headless high-frequency L/R 0.96/0.94 -> 1.03/1.06).
- Fix: the three writers are hooked to record the updated proxies of a pair. On the second render,
  every recorded proxy whose +0xC0 still equals the first render's index is re-stamped to the current
  index. About 270 proxies per pair in the village, no overflow.
- Result (headless, DLSS Quality, zero IPD):
  - L/R detail 0.963 -> 0.993 standing and 0.938 -> 0.982 walking.
  - Moving-Geralt L/R difference 4.2 -> 1.8.
  - FSR 2 at 63 mm: both eyes crisp.
  Tested in the headset by the owner: "looks amazing". On in the release ini for 0.1.3.
- Diagnostic: `[debug] dlss_eye_constants_log=1` (with logging and diagnostics) logs the Streamline
  constants each eye's DLSS receives.

### Per-eye FSR history in Stereo (`[engine] remaster_fsr_per_eye`, 5.01)

- Problem: with Anti-aliasing = FSR (AAMode 5), 5.01 dispatches one upscale ffxContext for every
  render. Strict Stereo renders both eyes through it, so one FSR history alternates between the
  eyes and blends them (ghosting); the per-eye frustum gate also stays on the envelope route
  because temporal jitter runs without a per-eye history.
- Game path (Steam 5.01): the exe imports `ffxCreateContext`, `ffxConfigure`, `ffxQuery`,
  `ffxDestroyContext` and `ffxDispatch` from `amd_fidelityfx_loader_dx12.dll` (FidelityFX SDK 2.x
  API; the game ships loader 2.3.0, upscaler 4.1.1, frame generation 4.0.1). 0x01C64D20 creates
  the upscale context into FSR state +0x40 (description: `FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE`,
  flags 0x28 depth inverted + auto exposure, +1 HDR, +0x40 dynamic resolution, max render size =
  max upscale size = the output size, chained to the DX12 backend description; no allocation
  callbacks). The upscaler selection 0x01C09E73 calls the FSR dispatch 0x01C665B0 (state =
  renderer +0xD0, the same frame_data as the DLSS functions); it fills
  `FFX_API_DISPATCH_DESC_TYPE_UPSCALE` (jitter from frame_data +0x4D0, render/output sizes from
  +0xBDC..+0xBE8, near/far +0x40/+0x44, vertical FOV from +0x2C) and dispatches on `&state->ctx`
  (call 0x01C66C3D). The history reset is the byte at state +0x26, cleared after the dispatch
  unless frame generation owns it (state +0x24). Jitter comes from the context's jitter queries
  (0x10004/0x10005) in 0x01C0A9B0, indexed by the render counter.
- Fix (`remaster_fsr_per_eye=1`, off by default): the mod redirects the exe's import slots for
  `ffxCreateContext`, `ffxDestroyContext` and `ffxConfigure` (the AMD DLLs are not patched).
  When the game creates an upscale context, the mod creates a twin with the game's own
  description for the right eye; destroy and configure calls on the game's context are repeated
  on the twin. The FSR dispatch 0x01C665B0 is hooked (signature checked): for a right-eye frame
  (eye from the dual-render frame tag) the state's context field holds the twin for the duration
  of the call, so the game's own code dispatches it. Resets follow the per-eye DLSS rules: a new
  or long-interrupted eye restarts (frame index gap > 4), a reset the game asks for on the first
  eye of a pair is repeated on the second (same frame index or the next), and a per-eye frustum
  change restarts both. An untagged dual-render frame runs on the game's context with a reset and
  restarts both eyes afterwards. With the key on, per-eye FSR also enables the per-eye
  motion-vector camera record (`remaster_dlss_per_eye_motion`) and counts as a per-eye history for
  the per-eye frustum gate.
- Nothing depends on the FSR version: the twin is created through the same loader, so it gets the
  provider the game's context gets (FSR 2/3.1 on most GPUs, FSR 4.x where the driver offers it).
  The log names both providers and the twin's VRAM at creation:
  `FSR per-eye: game upscale context ... right-eye twin ... vram=... MB`, then
  `FSR per-eye: first left-eye dispatch` / `first right-eye dispatch`. With
  `runtime_diagnostics=1`, `FSR per-eye dispatch eye= slot= frame_index= reset= calls=` lines.
- Not covered: FSR frame generation (off in VR; disabled by the game under Wine); the jitter
  sequence is still indexed by the render counter, so each eye sees every other sample (as with
  DLSS; `remaster_pair_jitter` changes that). XeSS keeps one history for both eyes.
- Built-in FSR 2 (headless run 2026-10-21 on an RTX 3080, AAMode 5): the loader hooks never fired
  (no `ffxCreateContext`, the RANDC line said `per_eye_fsr=0`). The exe has its own FidelityFX FSR 2
  (shaders `ffx_fsr2_*_pass.hlsl`, render targets `RTN_FSR2_*`), CDPR's "FSR 2 on unsupported GPUs".
  The FSR dispatch 0x01C665B0 starts with `cmp byte [0x04068A8C], 0`; when the byte is set it
  calls 0x01CD4A20 on the object at state +8 with the same frame_data and the render surfaces
  (`CRenderSurfaces`, a `CRenderTarget*` table at +0x30 indexed by the render-target name) and
  returns before any ffx call. The jitter generator 0x01C0A9B0 tests the same byte and then builds
  the FSR 2 phase count and Halton sequence itself.
  - State in the object: +0x10 a counter (`inc; and 0xF` per dispatch) whose low bit picks the
    ping-pong pair, +0x14 the reset byte (read and cleared on entry), +0x3C the constants' frame
    index (0 on reset, +1 per dispatch); +4/+8/+0xC are its constant buffers, refilled every
    dispatch.
  - History: `RTN_FSR2_LockStatus1/2` (0x5A/0x5B, table +0x300/+0x308), `InternalUpscaled1/2`
    (0x5C/0x5D, +0x310/+0x318) and `LumaHistory` (0x5F, +0x328). The other `RTN_FSR2_*` targets
    (prepared input colour, dilated depth/velocity, reconstructed previous depth, depth clip,
    reactive masks, exposure and its mips, SPD counter) are written and read within one dispatch.
  - `CRenderTarget` (0x50 bytes, vtable 0x036EBA80): +8 the GpuApi texture id, +0xC/+0x10 size,
    +0x14 type, +0x18 format; vtable slot 1 (0x01BEF260) releases the texture and clears +8,
    slot 2 (0x01BEF2C0) creates it from the object's description and stores the id at +8.
- Fix for the built-in path (same key): the dispatch hook sees the byte. For the right eye it
  makes five twin render targets once (copies of the game's objects, texture id cleared, slot 2
  creates their own textures; rebuilt when the game recreates a target, released with slot 1)
  and, for the duration of each right-eye dispatch, points the five table entries at the twins
  and gives the object the right eye's counter and frame index; the game's pointers and values
  are restored afterwards. Resets and the per-eye bookkeeping are the loader path's (reset byte
  = object +0x14). Every piece is signature checked at startup (the flag test and call, the FSR 2
  prologue, its reset/parity/table/frame-index/counter code, the vtable slots and the id store);
  on a mismatch only the built-in path stays off. Logs: `FSR per-eye: built-in FSR2 path armed`,
  one `built-in FSR2 twin RTN_FSR2_<name> WxH format F texture T` line per twin, then
  `first left/right-eye dispatch on built-in FSR2 targets`. VRAM: five textures at the output
  size (two RGBA16F upscaled histories, two lock-status and the luma history), about 100 MB at
  2476x2594.
- Status (2026-10-22, 0.1.3): on in the release ini. Built-in FSR 2 path tested headless at 63 mm IPD (both eyes crisp with `remaster_pair_previous_transforms=1`) and tried in the headset on an RTX 3080 (works, large performance cost). The loader path (AMD) is untested.

### This fork: results (2026-10-24)
- AMD Radeon RX 7900 XTX, Windows, SteamVR null driver at 240 Hz, 1872x1572 per eye, strict Stereo.
  Build and CTest 100/100 green (new: `call_site_hook` test, address-table check that per-eye FSR is
  5.01 only).
- Per-eye DLSS: 5.01 does not offer DLSS on AMD (it writes `AAMode=5` back), so DLSS itself is
  kaarele's NVIDIA test. With `temporal_backend=dlss` and FXAA in the game the three DLSS hooks and
  the motion-vector camera builder install with verified signatures; 5.01 calls the DLSS constants
  builder even under FXAA, and the calls alternate per eye (right eye viewport +0x100). Smoke run
  passed.
- Per-eye FSR (`AAMode=5`, `FSR2Quality=2`, `remaster_fsr_per_eye=1`): the FidelityFX loader path,
  untested by kaarele, works on AMD. The game's upscale context reports provider 4.1.2; the
  right-eye twin is created with the same provider (about 177 MB VRAM) and the dispatches alternate
  between the game's context (left) and the twin (right). Compared with the shared FSR history the
  eye images are cleaner (fewer doubled edges on Geralt during a camera turn).
- Pair jitter, pair noise and second-eye motion: all hooks verified; in gameplay every jitter call
  (600 per 5 s window) and every noise read (1200) used the pair index, and about 80 moved render
  proxies per pair were re-validated for the second eye, no overflow. Eye images clean.
- Everything together with `pair_barrier_lag=1`: smoke run passed, no barrier timeouts, both eyes on
  the same tick (`second_entries=0`), FSR per eye on both eyes.
- 4.04 (smoke without OpenXR with all 5.01 keys requested, and with the SteamVR null driver):
  passed; the 5.01 keys stay off; TAAU still installs the motion-vector camera builder at its fixed
  4.04 address and writes the per-eye record (now through the table offset, 0x460 on 4.04).
- Not taken over: kaarele's local-light features. `remaster_pair_previous_transforms` needs his
  collector init detour; only its pair-tagging part is taken over, and its layout check is reduced to
  the frame index it reads.
- Open: headset check (FSR per eye with all three pair switches; sharpness, smear on moving
  characters, flicker); DLSS per eye on NVIDIA by someone who has one; a launcher option for the
  per-eye upscaler on 5.x (the launcher writes `AAMode=1` and `temporal_backend=none` there).

## 2026-10-24: defaults on 5.01

- On 5.01 the following now default to on (other builds unchanged): `[perf] pair_barrier_lag=1`,
  `[engine] remaster_fsr_per_eye=1` (passes through unless the game uses FSR),
  `remaster_pair_jitter=1`, `remaster_pair_noise=1`, `remaster_pair_previous_transforms=1`.
  `temporal_backend` keeps its value (the launcher writes `none` on 5.x).
- Smoke run with these defaults, FXAA, SteamVR null driver: passed, every hook installed, no errors.
  Merge after the headset check of the run-ahead and per-eye upscaler PRs.

## 2026-10-25: headset check of run-ahead and per-eye FSR, merged as 17ba81f

- Headset check with 68a7f33 (#15-#18): Pico 4 over Virtual Desktop (VDXR), 90 Hz, VD Ultra with
  full FOV (launcher AUTO 2880x2880, rendered 2880x2872 per eye), AMD Radeon RX 7900 XTX, Windows,
  diagnostics off, the 5.01 defaults above active.
  - FXAA: no bugs, no per-eye differences on moving characters; GPU-limited at this size
    (not fully smooth at 90 fps), slightly stair-stepped edges.
  - FSR per eye through the launcher switch (`AAMode=5`, `FSR2Quality=2`): clearly smoother
    (subjectively about 90 % smooth), smoother edges, image a little softer; no ghosting between
    the eyes, no smearing on moving characters, no flicker. The launcher wrote the expected keys.
- Linux (Witcher-Linux session, AMD Radeon 890M, GE-Proton, null runtime): smoke runs with the
  defaults (FXAA) and with FSR per eye passed; under Proton the game uses the built-in FSR 2 path
  (five right-eye twin targets), so both FSR paths are exercised.
- Merged #15-#19 into `remaster` (17ba81f). Build and CTest 100/100; smoke run with the SteamVR
  null driver and the defaults passed (gameplay reached, game closed itself).
- Open: per-eye DLSS on NVIDIA (kaarele's test only); a possible sweet spot for this hardware is
  FSR per eye with VD Ultra and a slightly reduced FOV, not measured yet.

## 2026-10-25: characters outside the game camera keep animating, taken over from kaarele/witcher3-remastered-vr

From kaarele's port status log (state `e729bd9`, MIT); our own results follow.

### People outside the game camera's view keep animating (`animated_component_visible`, 5.01)
- Symptom (5.01, in a town): many people stood in a T-pose or frozen (one man's axe moved,
  his arms and body did not); they animated once Geralt got close. Raising the in-game background
  characters setting made it less noticeable.
- Cause: a 4.04 hook that was never ported. Every frame the animated-component visibility update
  (CAnimatedComponent vtable slot 67; 4.04 0x015E1750, 5.01 0x02437970, shared by the mimic,
  moving-agent and background-root components) tests the component's world bounds against the
  game camera's frustum and stores the result at +0xF74. While that byte is set, the update skips
  the skinned attachments: the body keeps its last pose (the bind pose if it was never updated),
  and only plain child transforms such as a held weapon follow. In VR the head looks around
  freely, so the headset shows people that are outside the game camera's frustum. On 4.04
  `animated_component_visible=1` (default) hooks the frustum test (0x0031E050) and, only for the
  call from that update (return 0x015E186C) and only while the HMD view is active, reports the box
  as visible. On 5.01 the installer returned early (4.04-only addresses).
- 5.01: the frustum test is 0x0099B2B0, an AVX rewrite over a structure-of-arrays frustum with
  the same arguments and result (al = 1 when the box is fully outside a plane). Its only caller
  is the same update (call 0x02437A8B, return 0x02437A90, followed by the store to +0xF74). MinHook
  cannot patch the test (VEX instruction at byte 4) and its first 13 bytes are too short for
  prefix_hook (RIP-relative instruction at byte 13), so the mod redirects that one call instead:
  its rel32 now points at a 14-byte absolute jump to the existing detour, allocated within reach
  of the call (`src/call_site_hook.h`). The test itself stays unpatched and is called as the
  original. Checks before the patch: the test's 16 leading bytes, the call bytes (their rel32
  encodes the test), the store after the call, and that the decoded destination is the verified
  test. Any mismatch leaves the game unchanged and logs why.
- Same gates as 4.04: `hmd_freelook`, a valid HMD pose, no menu (needs `menu_state_probe=1`), not
  in cinema mode, and the HMD camera route active within the last 8 Presents.
- Log: `Animated component visibility hooked build=remaster-5.01 call_site=1 ...` at startup and
  `Animated component visibility forced full count=1` the first time a component is forced.
  Census (VRS census log): `PERF anim visibility call_site= tests= culled= forced=` per window
  (`culled` = tests that found the component outside the game camera's frustum, `forced` = those
  reported visible).
- Not covered (both builds): CAsyncAnimTickManager (5.01 tick 0x0265D900, run from
  RenderSceneSetup) culls its registered entities (animated entities, background NPCs) against
  the game camera's frustum on its own and skips their tick outside it. Work freezing in
  `gameplay.ini [Work]` (UseWorkFreezing, 7 m radius for "invisible" actors) may also stop work
  animations. If people outside the game camera's view still stand still with this fix, those
  are the next candidates.
- Status: verified with the null OpenXR runtime (the redirect is installed, `forced` equals `culled`,
  no regressions) and in the headset in a town, together with `UseWorkFreezing=false` in
  `bin/config/r4game/legacy/base/gameplay.ini`: people kept animating; a frozen character was seen
  once, in a cutscene.

### Async animation tick outside the game camera's view (`async_anim_tick_visible`, 5.01, experimental)
- The CAsyncAnimTickManager cull named above. Its tick (0x0265D900) loops over the registered
  entities (CAnimatedEntity, CBgCutsceneEntity, CBgNpc) and tests each cached box against a
  frustum inline (0x0265DA49..0x0265DAC5: n.c + d + |n|.e < 0 on any of 6 lanes = outside). An
  entity outside is neither ticked nor gets its box refreshed, so it stays culled until the game
  camera turns to it. The sync step (0x0265E870) builds that frustum each time from the game
  camera's world-to-clip matrix with FrustumFromMatrix (0x026EE940, call 0x0265E9E4, return
  0x0265E9E9) and copies it to manager+0x40.
- `[engine] async_anim_tick_visible=1` (default 0) redirects that one call (`src/call_site_hook.h`;
  other callers keep the original). After the original builds the frustum, and only while the HMD
  view is active (same gates as `animated_component_visible`), the detour zeroes the plane normals
  and sets a huge plane distance in the structure-of-arrays part the tick reads, so every box
  passes. The tick still sorts its entities by distance to the camera and splits them into bucket
  jobs as before. Checks before the patch: the call bytes and their decoded destination, the copy
  after the call, the builder's entry, and the tick's whole plane test (which pins the plane
  offsets). Any mismatch leaves the game unchanged and logs why.
- Log: `Async animation tick visibility hooked build=remaster-5.01 ...` at startup and
  `Async animation tick frustum opened count=1` the first time. Census: `PERF anim tick frustum
  builds= opened=` per window.
- Status (2026-10-22, 0.1.3): on in the release ini; played in the headset, background people kept moving. Still to measure: CPU cost in a busy town (census presents/s with the key on
  and off) and whether background people beside or behind the game camera keep moving.

### This fork: results (2026-10-25)
- Seen in the headset on 5.01 (Ransacked Village): people at the edge of the view, for example a
  running child, moved through the view without animation.
- Both switches default to on in this fork (`async_anim_tick_visible` defaults to 0 in kaarele's
  code and is on in his release settings). `menu_state_probe` is off by default here, so the menu
  gate never closes; that only matters in menus with a world view and is harmless.
- 5.01 smoke run with the SteamVR null driver and the census: both redirects installed
  (`call_site=1`), about 15,600 culled components per 5 s window, all forced; the async tick
  frustum opened 300 of 300 times. Passed, no errors.
- CPU (SteamVR null driver, 240 Hz, benchmark script, diagnostics off, alternating runs): 11.16 /
  11.16 ms application CPU time per frame with both switches off, 11.01 / 11.14 ms with both on; no
  measurable cost. GPU unchanged.
- 4.04 with the null driver: the existing hook at the fixed 4.04 address, passed, no errors.
- Open: headset check (people at the edge of the view animate; a busy town).

## 2026-11-15: HUD fixes taken over from kaarele/witcher3-remastered-vr

From kaarele's port status log (state `e729bd9`, MIT); our own results follow.

### Filtered HUD sampling (`hud_filtered_sampling`, default on 5.x)
- The projection HUD shader sampled the native HUD texture with one nearest `Load` per target
  pixel; with a shrunk HUD (`hud_size` 0.5) it dropped 3 of 4 texels, which broke glyph strokes
  and made text crawl with the head.
- Now (`[openxr] hud_filtered_sampling=1`, default on 5.x; 4.04 keeps the old sampling unless
  the key is set to 1) the shader averages up to 4x4 bilinear taps
  over the pixel's footprint in premultiplied linear light. Only the headset-projection HUD
  plane uses it; the Cinema panel and the legacy fallback keep the nearest `Load`. 0 restores
  the old sampling.
- Status: kaarele tested it in the headset. This fork: build, CTest and a 5.01 null-driver run
  (`filtered_sampling=1` in the pipeline log); headset (2026-11-15, Pico 4 over Virtual Desktop,
  5.01, `hud_size` 0.85): HUD text clearly sharper and steadier. Open: 4.04 smoke run (default off
  there, so 4.04 is unchanged unless the key is set).

### Black HUD rectangle during fades (`hud_fade_mode`, 5.01)
- Symptom: a black rectangle over about 2/3 of the view for 1-2 s when a cutscene loads, with a
  small see-through area near the middle; after a loading screen a rectangle fades away.
- Cause: 5.01 draws its screen fade (`FadeOut`/`FadeIn`, blackscreens) in the GUI pass 0x01C26A60,
  after the HUD movies and into the same target, the UI texture t1: fill-rect helper 0x01C99780
  called at 0x01C26F1E (and from the standalone fade draw at 0x01C0B948), only while the fade
  amount (fade block +0x48) is above 0. Mode 3 removes t1 from the eye images and shows it as the
  shrunk HUD plane, so the full-screen fade became a HUD-sized rectangle; the see-through area is
  the part of the centre-split hole that the centre square does not cover.
- Fix: a detour on the fill-rect helper (prologue, the amount test and both call sites checked;
  5.01 only, nothing is hooked on 4.04 or unknown builds) drops the fade fill while the VR HUD
  plane owns t1: Mode 3 with the retained HUD route, not in menus (needs `menu_state_probe=1`,
  which the launcher writes), the loading video or a normal/manual (F10) Cinema panel. The HUD
  movies are drawn as before; other callers and other return addresses pass through.
  `[openxr] hud_fade_mode`:
  - `uniform` (default): the fill is dropped, and each whole eye image is blended with the latched fade colour and amount
    in the XR submit, before the HUD plane (so subtitles stay readable). The latch goes stale 3
    Presents after the last fill. Without its XR pipeline it keeps the native fade.
  - `remove`: the fill is dropped without a replacement; the world stays visible during
    blackscreens. Not the default: in the headset the first frames after a camera cut (lighting
    and NPC LOD still switching behind the fade) flash briefly.
  - `native`: the game's draw (the rectangle). Nothing is hooked unless diagnostics are on, where
    the detour only logs.
- Logs: `HUD fade fill hooked` at startup; with diagnostics on, per fade `fade fill
  start|full|partial|gate` lines (`site=gui|object rgba=RRGGBBAA suppressed=0|1 mode=...`), one
  `fade fill end ... calls= suppressed= max_a=` summary, and `fade fill uniform drawn` (first 16)
  in uniform mode; also `HUD_FADE` in the minimal XR log.
- Status: kaarele verified it with the null OpenXR runtime (captures: `remove` shows the world and
  the HUD where `native` shows the rectangle) and played it in the headset. This fork: build and
  CTest; 5.01 null-driver runs (2026-11-15): hook installed, the load fade-in suppressed (`remove`)
  and drawn over the eye images (`uniform`; the test captures are taken before that draw, so they
  cannot show it). Headset (Pico 4/VD, 5.01): `remove` removes the rectangle but shows a short flash
  at the start of cutscenes, hence `uniform` as the default; with `uniform` the fades
  darken the whole view and the flash is gone (headset, same day). 4.04 smoke run (same day):
  passed, no hook (the 4.04 addresses are 0), `filtered_sampling=0`.

## 2026-11-15: fixes from the 5.01 playthrough, released as v0.9.8v2-remastered.4

All found while playing 5.01 in the headset (Pico 4 over Virtual Desktop, 90 Hz, AMD RX 7900 XTX,
FSR per eye) and merged into `remaster`; release v0.9.8v2-remastered.4 is tagged on `d6d5719`.

- **Subtitles with the controller-locked HUD** (#24): the lock now also applies to the Full VR
  cutscene route. Headset: subtitles and dialogue choices stay in the recentered direction.
- **HUD port from kaarele** (#25): filtered HUD sampling and the fade fill (see the section above).
- **Launcher anti-aliasing choice** (#26): FXAA / FSR per eye / DLSS per eye on 5.x. Launcher tests
  only here (no NVIDIA GPU); DLSS per eye confirmed on an RTX 5090 by the reporter of #23. Visual
  check of the combo box on 5.01 and 4.04 (disabled there).
- **Camera cut history reset** (#27): a new reset log (`[debug] history_event_log=1`) showed that
  5.01 never sets the FSR reset byte (`game=0` throughout). Both eye histories are now reset at
  every Full VR camera change. Headset: the flash at camera cuts in dialogues is gone.
- **`native_stereo` ignored on 5.01** (#28): with `native_stereo=1` (written by the launcher's
  start-up normalization) the left eye intermittently showed the right eye's image in Full VR
  dialogues. Blind headset runs with a saved dialogue test state and the user's recorded inputs:
  glitch in 4 of 4 runs with `native_stereo=1` (FXAA and FSR alike), 0 of 3 with 0. The DLL now
  ignores it and the F2 toggle on 5.01; the launcher keeps it at 0 on 5.x.
- **World-locked startup panel** (#29): the main menu and the loading screen after Continue were
  deliberately in VIEW space. On 5.01 they are anchored in LOCAL space (re-anchored after 0.5 m of
  head movement). Headset: they stay in place. 4.04 unchanged.
- **One eye on the menu panel** (#30): behind the system menu the backbuffer alternated between the
  eyes from Present to Present (these Presents carry no eye tag; a first variant waiting for a
  left-eye tag froze the panel without the menu). Every second backbuffer is held and written back
  over the others. Headset: no double image; the scene behind the menu still has no AA and runs at
  half rate. D3D12 debug layer: no errors.

Install test from the release zip (null driver): 5.01 passed with all new features active; 4.04
passed (balcony save), launcher keeps `native_stereo=1` there and sets the next-gen script variant.
Open: a 4.04 headset check of #30 (the menu panel change is not limited to 5.01); 5.1c support.

## 2026-11-16: menu mono camera, taken over from kaarele/witcher3-remastered-vr

- Cause of the double image behind the system menu (#30 only hid it): fullscreen menus are single
  view (the duplicate factory is off, `g_engine_factory_eye` stays -1), but the stereo offset and
  the native projection shift fell back to the Present-parity eye and moved the one view by +/- half
  the IPD every Present.
- `[FIX:MENU-MONO-CAMERA]` (kaarele): no per-eye camera edits while a menu is open and the view has
  no eye; Streamline/DLSS keeps untagged menu frames on eye 0 (menu state latched per Present).
  FSR part (this fork): untagged FSR dispatches behind a menu alternated with eye-0 dispatches on
  the same game context and reset it every frame (no AA behind the menu); they now count as eye 0.
  The #30 hold (every second backbuffer) is removed.
- Null driver, system menu with ten captures: before, captures shifted by 1-2 px of 384 against
  each other (half IPD on a distant landscape); after, no shift. FSR resets during the menu: one per
  frame before, none after (eye 1 restarts once when the menu closes). D3D12 debug layer: no errors.
- Headset check 2026-11-18 (see below): passed.

## 2026-11-16: sun shadows once per eye pair, taken over from kaarele/witcher3-remastered-vr

- `[FEATURE:REMASTER-SHADOW-PAIR-REUSE]` (kaarele, 7 parts): on 5.01 both renders of a pair run
  the whole sun-shadow job; the second render now skips the cascade fit/caster cull and the cascade
  depth passes and samples the first render's map with its cascade constants. Every hook checks the
  game's code bytes first; a hash of the cascade set before the skip and a fail-safe
  (`shadow_cascade_authority_policy.h`, with kaarele's unit test) turn it off after mismatches.
  `[perf] shadow_profile=1` (with the VRS census log) times the stages per eye.
- Null driver (latest save, horse on a hill, 2292x1884, FSR per eye): 185 of 186 pairs reused, no
  fallback except menu/untagged frames (`gate`, `no_tag`); shadow work per pair: right eye
  (seed) ~3.6 ms in the shadow passes, left eye ~0.1 ms. Shadows match between the eye images;
  mean brightness of the eyes equal. D3D12 debug layer: no errors.
- Headset check 2026-11-18 (see below): passed.

## 2026-11-18: headset check of the menu mono camera and the shadow pair reuse

Build `test/night-e-a` (code identical to `remaster` 2ed9d1f + ee787ea), 5.01, Pico 4 over Virtual
Desktop (VDXR), FSR per eye, the user's playthrough save.
- System menu: no double image, stable over repeated opening and closing, no flash. The scene behind
  the menu is anti-aliased, though slightly less smooth and with a little shimmer compared with
  gameplay; accepted, no further work planned. Game menu (START) normal.
- Sun shadows identical in both eyes, no shimmer at cascade borders, image quality good. No
  noticeable performance change on an RX 7900 XTX (already smooth before).
- `history_event_log`: about 30 single FSR resets in six minutes after an eye gap (menu open/close),
  no per-frame resets behind the menu.
- Open: 4.04 headset check of the menu changes (#30/#31 apply to 4.04 too).

## 2026-11-18: release v0.9.8v2-remastered.5

Tag on 4f6f777 (#31 menu mono camera, #32 shadow pair reuse, #33 DLSS HUD join). Install test from the
release zip with the null driver: 5.01 Continue passed (stereo, controller-locked HUD plane active,
shadow pairs reused 468 of 468); 4.04 balcony save passed (stereo). The 4.04 smoke script that picks
the fourth load-list entry fails once newer 5.x saves are in the shared folder; run it with only the
4.04 test save in `gamesaves`.

## 2026-11-22: controller-locked HUD with FSR/FXAA on NVIDIA (#23)

- The reporter's logs (NVIDIA, SteamVR) with the 2026-11-21 test build (`steady_icons=0`,
  `remaster_submitted_hud_join=1`, `remaster_skip_zero_size_swapchain=1`): HUD locked in both FSR and
  FXAA. HUD composites 683 (FSR) / 959 (FXAA) with as many retired slots; the runs of 2026-11-19 with
  `steady_icons=1` had none. No 0x0 swapchain this time (it appeared in both runs of 2026-11-19, once
  before and once after the game's swapchain), so the skip switch is untested.
- `remaster` 0ff2be0 (topology logging, skip switch default off) and 30088d5: the submitted HUD join is
  on by default on 5.01 and `steady_icons` is ignored while it is on.
- Null driver, AMD, FSR per eye, `steady_icons=1` in the INI (run R6S2): override logged, stereo
  active, 464 HUD composites (release .5 install test: 467).
- ac32c85: `smoke-test.ps1` refuses to start when the SteamVR null driver is off and fails runs that
  stayed flat (the first run of the day passed while SteamVR had no HMD).
- Headset check on AMD with the join on by default: passed (see the release entry below).

## 2026-11-22: release v0.9.8v2-remastered.6

Tag on ff92767 (#23 HUD join by default on 5.01, steady_icons ignored there; swapchain topology
logging; null driver check in the smoke test). Install test from the release zip with the null driver:
5.01 Continue passed (stereo, 482 HUD composites). 4.04 not run (no 4.04 code changed).
Headset check (Pico 4 over Virtual Desktop, AMD, FSR per eye, the user's playthrough): HUD stays
locked, everything else as in .5.

## 2026-12-08: game version 5.01c (#34)

5.01c (PC hotfix, `witcher3.exe` 5.0.0.1090142) gets its own build identity
(`Build::Remaster501c`) and a second Remaster column in `src/engine_addresses.h`; every 5.01
address, value, signature and code-site probe has a 5.01c counterpart (39153ff, prepared by
9c6f8f7 and 90e60dd). The addresses were mapped by whole-function matching with relocations masked
and each changed function diffed by hand; the differences are relocations, shifted TLS and jump-table
offsets, nothing in the hooked logic. `w3vr_address_check <witcher3.exe>` (new tool target) runs
every code check of the identified build against an exe on disk: 76/76 on 5.01 and on 5.01c.

Headless runs with the SteamVR null driver and the same DLL (39153ff), Continue script:
5.01c passed (stereo, 14/14 captures, gameplay reached), 5.01 regression passed. Both logs show the
same verified functions and installed hooks. The shader inventories of both runs are identical
(328 hashes), so 5.01c shares the 5.01 fingerprints. Launcher: edition detection reads the exe's
major version, so 5.01c counts as Remastered without changes. 4.04 not run (only the Remaster
build checks changed from `== Remaster501` to `is_remaster()`).

Open: headset check on 5.01c; 5.02.

## 2026-12-08: game version 5.02 (#34)

5.02 (`witcher3.exe` 5.0.0.1145604) is a real port, not a hotfix. 5f7dc36 first moves the
Remaster layout offsets that were literals in `dxgi_proxy.cpp` (view basis, projection and
temporal matrix, frame_data counters, mip-bias fields, FSR2 history targets, the sun-shadow layout)
into the value table; 5.01 null-HMD run unchanged. 82a42dd adds `Build::Remaster502` and the third
column. Functions were mapped by whole-exe function matching and instruction alignment; layout
values from the displacements of the matched instructions:

- views grew from 0x5E0 to 0x660 bytes; [0x200, 0x4D0) moved down by 0x40 (basis, projection,
  temporal matrix, centre block), [0x4E0, ...) by 0x50 (temporal camera record);
- frame_data fields from 0xBE0 on moved by +0x100 (input extent, counters, mip bias), the shadow
  block by +0x290, the sun by +0x280, the ray reconstruction flag to 0xF9D4;
- DLSS state fields +0x10; the FSR2 render-target table one entry later; shadow set entries
  0x1360 bytes;
- ViewRebuild and RenderSceneSetup are the same code with other register allocation and a larger
  stack frame (scene descriptor read up to about +0xF9B4).

Three code checks were first documented gaps (`kKnownGaps`, closed below), the code that needs
them stayed off on 5.02:
TemporalCameraBuild (rewritten into a field copy; DLSS per eye runs without per-eye temporal camera
records), the screen-shadow noise read (counter loaded through rsi; GTAO noise is still paired) and
the Streamline Wine gate (rebuilt). Address check: 77/77 on 5.01 and 5.01c, 74/74 on 5.02.

5.02 recompiled almost every shader (64 of 328 hashes unchanged). fcdc18d adds 5.02 hashes for the
ten fingerprints that have a structural match (terrain, distant trees, near fronds, HUD composite);
real smoke and the aim probe stay unknown.

Headless null-HMD runs on 5.02 (Continue script): V5 (address column only) reached gameplay in
stereo with hooks as on 5.01 apart from the gaps; shader census 0/29, bytecode dumped and matched.
V6 (both commits) passed: 14/14 captures, stereo, census 10/29 as on 5.01, sun-shadow pair reuse
and pair jitter active. GameInput works on 5.02 (the flat run with release .6 had no GameInput hook
only because the build was unknown).

Gaps closed afterwards:

- ff0b915: the temporal camera record. 5.02's leaf at 0x022D8610 (record, time, view) copies a
  rebuilt view into a 0x180-byte record at view+0x4E0; the view rebuild still reads its valid
  byte and previous-frame matrices. The mod installs the eye's previous record before the rebuild
  (or clears the valid byte for a new lineage) and copies the rebuilt view into the eye's slot
  afterwards. The leaf starts with a VEX instruction MinHook cannot relocate (V7 failed on it), so
  the frame time comes from its four redirected direct calls.
- 692cfae: the screen-shadow noise read through rsi (6-byte load); the stub takes the base
  register.
- e6fa831: 5.02 has no Wine gate in front of Streamline (the new cached Wine test at 0x02811AA0 is
  read where a setting is compared with 12 or 13, presumably the Steam Deck presets); the log
  says `bypass=not_needed`. The only remaining known gap.

Address check after the gaps: 77/77 on 5.01 and 5.01c, 80/80 on 5.02 (with the four call sites).
V8 (5.02, null HMD, FSR per eye) passed: four snapshot calls redirected, per-eye temporal history
active for both eyes, GTAO and screen-shadow noise paired, clean eye images. V9 (5.01 regression,
same DLL) passed with the record builder hooked as before.

Open: headset check on 5.02 (HUD lock, cinema, FSR/DLSS per eye, shadows), 4.04 regression run,
mod script check on 5.02, launcher settings on 5.02 (new keys `SharpenStrength`,
`HdrPerformanceModeEnabled`, `RenderSettingsVersion` and others).

## 2026-12-13/14: FSR per eye shimmer fix on 5.02 (#35, #36)

- Headset check of v0.9.8v2-remastered.7 on 5.02 showed noticeable grass/horizon shimmering and
  eye mismatch with FSR per eye, while 5.01 looked steady.
- `4c15b25`: FSR per eye now reads the frame index from the build-specific offset (`0xD44` on 5.02,
  `0xC44` on 5.01/5.01c) instead of a hardcoded 5.01 offset.
- `521aaa6`: 5.02 introduced six additional un-paired reads of `FrameData+0xD40` (`RenderCounter`)
  not present in 5.01 (second screen-shadow noise pass, epilogue noise, quarter-res noise, and
  three HairWorks noise reads). Because the two eyes of a stereo pair saw different noise counter
  values, per-eye FSR temporal accumulation shimmered and diverged between eyes. All six sites are
  now patched through the generalized `install_frame_noise_read_stub` (`rsi`, `rdi`, `r13`, `r14`).
- Address check: 86/86 on 5.02, 77/77 on 5.01 and 5.01c (`0 failed`). Unit tests (`ctest`):
  100/100 passed.
- Headless verification:
  - SteamVR null driver: 5.01 regression (`extra=0/0`, 12/12 captures) and 5.02 (`extra=6/6`,
    12/12 captures); still-scene inter-frame diff in the lower half dropped from `0.00405/0.00500`
    to `0.00167/0.00169`.
  - Standalone `openxr-null-runtime` (asymmetric VDXR-like FOV, micro-motion yaw sweep): horizon
    band inter-frame diff dropped by 47%/56% (`0.00193/0.00238` -> `0.00102/0.00104`, symmetric
    between eyes) and distant forest diff dropped by 26%/27%.
- Headset verification (2026-12-14, 5.02, Pico 4 over Virtual Desktop): shimmering is gone in both
  FSR Native AA (`FSR2Quality=1`) and FSR Quality (`FSR2Quality=2`).

## 2026-12-14: Mounted save load desync fix (#37)

- Loading a save made while mounted on Roach spawned Geralt on foot instead of mounted, caused
  whistling for Roach to snap Geralt straight onto the horse, and broke downstream cutscenes (such
  as the White Orchard bridge/Bram dialogue, where gameplay horse controls stayed active) whenever
  a save was made in that desynchronized state.
- Isolated via pure-vanilla vs. per-mod runs on 5.01 (using an unmodded mounted 5.01 save):
  pure vanilla, `modWitcher3VRHUDEditor` alone, and `modWitcher3VRFirstPerson` alone all load
  mounted; `modWitcher3VRStateBridge` alone triggers the bug via `W3VR_PublishStateBridgeChange`
  writing `camera.fov += 4224.0f` during save load.
- Fix: gate `W3VR_PublishStateBridgeChange` on `player.w3vr_fp_native_first_person_active`, keeping
  `CCustomCamera.fov` untouched during save restore and throughout third-person play.
- Verified on 5.01 and 5.02 with a mounted bridge save (loads mounted on Roach on both builds) and
  on 5.02 through the Bram dialogue cutscene (clean dialogue, no horse HUD or riding through scene).

## 2026-12-19/20: Spectator view, VR presets, cinema transition (#38, #39), release .10

- #38 (desktop spectator view, complete 5.x VR graphics presets, new defaults, launcher loading
  view) and #39 (black transition between the 3D Cinema panel and the VR view, spectator fades
  with it) merged on `remaster` (9c886b1).
- Headset checks on 5.02 (AMD GPU, Pico 4 over Virtual Desktop) by the maintainer: spectator view,
  HUD modes, preset VR High, consecutive cutscenes, cutscene entry and exit, monitor view.
- Headset-free on 5.02 (openxr-null-runtime): spectator view costs no measurable frame rate
  (84.2 vs 84.1 pairs/s); D3D12 debug layer shows no new message from the spectator view (the
  existing OpenXR swapchain barrier message ID 527 appears with and without it); dialogue runs
  show the transition black and clear at every switch.
- 4.04: smoke runs with the spectator view (#38) and from the release .10 zip.
- Open: 5.01c in a headset; 4.04 in a headset with the new defaults.

## 2026-12-22: First person on 5.x

- Problem (Discord report on release .9): in first person on 5.x the camera sat to the left of the
  head and Geralt's head stayed visible. Cause: the first-person head channel (script natives
  `GetHeadBoneIndex` / `GetBoneWorldPositionByIndex`, hooked by the DLL) and `TransformToEuler` had
  hardcoded 4.04 addresses and stayed off on 5.x, so first person fell back to the static
  third-person offsets; head hiding, strafe, the state bridge (sprint/horse/boat/combat offsets),
  headset aiming and the combat lock all hang off that channel.
- Fix: the three functions are in `src/engine_addresses.h` for 5.01, 5.01c and 5.02 (whole script
  native and prologues identical on all three; checked with `w3vr_address_check`). The script VM
  layout (stack cursor at +0x30) and the player layout (root position +0xA0, transform +0x70) are
  unchanged: head 1.70 m above the root at the same XY, yaw from the transform equals the camera
  yaw.
- Gamepad head follow (snap turn + HMD body follow) on 5.x: the stick transform is shared between
  the XInput hook and GameInput `GetGamepadState`; outside test mode the GameInput reading getters
  are hooked only when the option is on.
- Headless runs (openxr-null-runtime, first person forced with `engine.camera_mode=2`), records in
  the local run folders FP1 to FP10:
  - 5.02 before the fix: camera on the static path, no head pose.
  - 5.02 after: head pose published and applied, head hidden (looking down shows hands, body and
    the neck opening, the same as on 4.04), state bridge `foot_idle/walk/sprint`,
    `horse_idle/trot`; strafe keeps the camera yaw while moving sideways; crossbow aim (hold RB):
    Geralt's arm follows a 25 degree head turn; snap turn 45 degrees each way and body follow +40
    degrees with walking in the new direction.
  - 5.01 and 5.01c: hooks verified, head pose published, view correct.
  - 4.04: hooks at the original addresses, head pose published (regression run).
- Not covered headless: combat (target lock), boats, the dialogue-on-horseback scene switch in a
  headset, comfort. 5.02 has no AimProbe crosshair fingerprint, so the shader-based aim direction
  override stays off there (new diagnostic: `[debug] first_person_aim_diagnostics=1` logs every
  shader pair of a 6x1 draw once).
- Review follow-up: GameInput has no user index and the game queries readings per device, so the
  snap-turn state machine now latches one device (the device of the last reading query on the
  thread; other devices are ignored for snap turn, as other XInput user indices are). The reading
  diagnostics (GetInputKind, GetDevice, query log) are installed only in test mode. Run FP11
  (5.02, same script as the snap/follow run): passed, snap and body follow identical to before.

## 2026-12-23: First person on 5.x, headset check

- Headset check by the maintainer on 5.02 (Pico 4 over Virtual Desktop, AMD GPU), test build
  combining first person (28c45b0, toggle on F4 through a DS4Windows touchpad swipe) and the
  recentered cinema heading: first person works well, switching on and off at any time is
  smooth, combat and horseback are playable, switching into and out of cutscenes works, indoor
  areas cause no camera jumps, and the right stick turns only left and right (pitch comes from the
  headset only). The crossbow is usable but not precise (crosshair aim correction not ported to
  5.x). At a gallop the camera briefly dips into Roach's neck now and then (open, minor).
- Result: first person on 5.x counts as supported and tested (5.02 in a headset; 5.01 and 5.01c
  headless). Boats were not part of the headset check.
- Both sessions ended through the game menu with the known 5.02 exit crash
  (`c0000409` in `witcher3.exe`), seen at almost every exit since 2026-12-13 with every DLL.

## 2026-12-31: Custom FSR internal render scale on 5.x

- Motivation: on 5.02 with FSR per eye, the gap between FSR Quality (67% internal scale, 130.4 fps /
  7.67 ms per eye pair in headless 2140x1760 benchmarks on an AMD Radeon RX 7900 XTX) and FSR Native
  AA (100%, 99.8 fps / 10.02 ms per eye pair) is large. Lowering `[openxr] resolution_scale` scales
  the OpenXR swapchain and causes double resampling in streaming runtimes, whereas overriding FSR's
  internal render scale keeps the OpenXR swapchain and HUD at 100% native resolution.
- Mechanism: hooks `ffxQuery` in the exe's import table (`amd_fidelityfx_loader_dx12.dll`) alongside
  the existing per-eye FSR IAT hooks. When `[engine] remaster_fsr_render_scale` is in `[0.50, 1.00]`
  (default `0.0` = disabled, keeps the game's FSR preset), the hook overrides:
  - `FFX_API_QUERY_DESC_TYPE_UPSCALE_GETUPSCALERATIOFROMQUALITYMODE` (`0x00010002`) with `1 / scale`,
  - `FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE` (`0x00010003`) with even
    pixel dimensions clamped to `[64, display]` (`remaster_fsr_render_scale_policy.h`).
- Scope: applies to the FidelityFX loader / FSR 3.1+ path (`amd_fidelityfx_loader_dx12.dll`, e.g.
  AMD GPUs on Windows). On GPUs that use the game's built-in FSR 2 path, the game skips `ffxQuery`
  and keeps the in-game FSR quality preset.
- Launcher: adds an `FSR Scale (5.x)` dropdown (`Game preset`, `100% (Native AA)` down to `55%` in 5%
  steps), enabled only on 5.x in Stereo with FSR per eye selected.
- Verification:
  - Unit tests (`ctest`): 103/103 passed (including new `remaster_fsr_render_scale_policy_tests` and
    launcher config round-trip tests).
  - Headless 5.02 (`openxr-null-runtime`, 2140x1760 per eye, 100% swapchain, RX 7900 XTX):
    - `FS1` (`0.85`, diagnostics + visual capture): PASSED; `ffxQuery(0x10003)` intercepted 1712/1712
      times (`render=1426x1173 -> 1820x1496`), crisp eye images.
    - `FS2` (`0.85`, unpaced benchmark): 117.1 fps (8.54 ms/pair, +17.3% / -1.48 ms vs Native AA).
    - `FS3` (`0.90`, unpaced benchmark): 111.7 fps (8.95 ms/pair, +11.9% / -1.07 ms vs Native AA).
  - Headset verification (2026-12-31, 5.02, Pico 4 over Virtual Desktop High `2140x1760`, RX 7900 XTX):
    - Outdoor route (forest/meadows -> water -> multi-NPC combat at an abandoned site): 100% Native
      AA ran 86–89 fps outdoors and dipped to 74.2 fps in combat (noticeable stutter); 90% held
      89.8 fps outdoors and ~83.2 fps in combat; 85% held 89.8 fps outdoors and ~86.0 fps in combat
      (min 83.9 fps) with barely any visual difference vs 90% (sweet spot); 80% gained only ~1 fps
      further (~87.1 fps) while looking noticeably softer. At 72 Hz, 100% Native AA stayed locked at
      71.8–71.9 fps throughout including combat.
    - Crow's Perch town walk (90 Hz, 85%): median 77.8 fps (mostly 70–85 fps, min 68.2 fps); heavy
      mixed load (~2100 draws/eye, ~30k animated components, +1 ms CPU stage waits + 6.0–7.35 ms/eye
      GPU wait), much smoother than 100% Native AA.
- Open: 5.01 and 4.04 headless regression runs.

## 2026-12-31: Dynamic FSR (VR-DRS) on 5.x

- The game has its own dynamic resolution (`[Rendering/DRS]`, off by default): about 57 sizes from 50%
  to 100% per dimension, all created in advance, one picked per engine render, so per eye. A run with
  it switched on in the settings and a fixed level (5.02, null runtime) created the FSR contexts of
  both eyes with flags `0x68` (dynamic resolution), kept the shadow pair reuse (1176/1176) and had no
  refused OpenXR frame.
- `[engine] remaster_fsr_render_scale_min` above 0 and below `_max` turns the mod's control on. It
  hooks `UpdateDrs` (addresses for 5.01, 5.01c and 5.02, each global decoded from code that is checked
  at startup; 4.04 has none and is unchanged), switches the setting on before every frame builder
  call (the FSR context takes its flags from it) and leaves the fixed `ffxQuery` scale out.
- Both eyes of a pair get the same level: the first eye latches the scale. The minimum-size render
  after a cut or settings change (mode 1) and the level restore after a menu (mode 3, saved level)
  become normal renders, also outside eye pairs. Different levels within a pair are counted and logged.
- 5.02 sets a history-reset flag (bit 2 at surfaces+0x398) only when the level changed, and the pass
  clears it after the first eye; the mod sets it again for the second eye. 5.01 and 5.01c set it on
  every render, so nothing is needed there.
- Controller (`src/remaster_drs_policy.h`, independent of the upscaler): 5% steps; down after 3 pairs
  above 86% of the display period or two steps after 2 pairs above 100%; up after 2 s below 74%. A
  rise that has to be taken back within 10 s doubles that wait (up to 16 s). The period is the
  shortest stable one OpenXR reported in the session (90 Hz if unknown), so a period doubled by
  motion smoothing does not count as headroom; after switching the headset to a lower refresh rate
  the shorter period stays until the next start. The range is limited to the engine's minimum size
  once that is known (it rises for small outputs), so no step is without effect.
- GPU time per pair: timestamps around every submission to the render queue, added up without the gaps
  between them, so waiting for the compositor or a frame cap does not count. The engine presents once
  per eye, so a timing window ends at the Present after the pair's second eye and holds the composite
  of the previous pair plus both eyes. Windows without whole pairs of one scale (second eye missing,
  scale changed) give no sample and are counted as `discarded` in the status line. Without timestamps
  the scale stays at its maximum.
- The timer covers the submissions to the render queue only. Not measured: other queues and the time
  the render queue waits for async compute (counts as idle), ReShade's immediate list and the desktop
  spectator copy. The 14% between the drop threshold (86%) and the full period is the reserve for
  them; whether it is enough has to be checked against real frame times.
- The built-in FSR 2 path keeps the game preset: its right-eye history targets were not checked
  against a changing size.
- Logging (`Dynamic FSR:` lines) with `logging_enabled=1`, `history_event_log=1` or the `[vrs]` census
  log. `[debug] remaster_drs_test_step_pairs=N` changes the scale every N pairs for headless tests.
- The game may save the switched-on setting; the launcher sets `[Rendering/DRS] Enable` back to false
  unless dynamic FSR is selected with FSR per eye in Stereo. "Configure Settings for VR" and the Linux
  tool write false as well.
- Verified:
  - Build, 104/104 CTest, address check with 0 failures on 5.01 (90/90), 5.01c (90/90) and 5.02
    (100/100).
  - Headless 5.02 (`openxr-null-runtime`, RX 7900 XTX):
    - `DRS1` (`2140x1760`, `0.65-1.00`, `remaster_drs_test_step_pairs=60`): PASSED; `UpdateDrs`
      verified (`0x1EB2DF0`), both FSR contexts created with `flags=0x68`, stepped live through 26+
      changes (`2140x1760` down to `1372x1128` and back), `samples=1197`, `discarded=1`,
      `eye_mismatches=0`, shadow pair reuse 1330/1330, 0 refused OpenXR frames.
    - `DRS2` (`2676x2200`, `0.65-1.00`, real GPU-timestamp controller under load): PASSED; timer
      measured `14.47 ms/pair` at 100% (consistent with earlier `14.85 ms/pair` unpaced benchmark)
      and stepped down smoothly `1.00 -> 0.90 -> 0.80 -> 0.70 -> 0.65` within 24 pairs (`0.4 s`),
      settling at `10.15 ms` avg (`91%` of `11.11 ms`), `samples=1198`, `discarded=1`,
      `eye_mismatches=0`, shadow pair reuse 1930/1931, 0 refused OpenXR frames.
- Open: headset session (visible steps, flicker, controller under Virtual Desktop pacing); menus,
  loading, cutscenes and D3D12 debug layer; 5.01/5.01c and 4.04 headless regression runs.

## 2027-01-02: VR Ultra GPU budget on 5.02 (headless, branch `perf/ultra-vr`)
- Setup: 5.02, AMD RX 7900 XTX, openxr-null-runtime unpaced at the headset's size and FOV
  (`2060x1724` per eye, Virtual Desktop High with a slightly reduced FOV), FSR per eye at 100%,
  diagnostics off, the same outdoor save (Continue), 90 s of gameplay with camera turns. Frames/s
  from the null runtime's log, median of the gameplay windows; repeat runs agree within 0.4 fps.
- Headset reference (HS10, VR Ultra + dynamic FSR 65-100%): smooth, but the scale stayed at 65%.
- VR Ultra base: 78.1 fps (12.80 ms per eye pair); 90 Hz needs 11.11 ms.
- One option group at the High level each, rest Ultra (fps): shadows 80.7 (shadow map 3072 ->
  2048 is all of it; distance scale alone nothing), foliage distance 79.1, grass density 78.7,
  GTAO quality 83.7, LOD/terrain/water 78.6, textures 79.3; everything High 89.2.
- Best trade: Ultra with `GTAOQuality=2` and `CascadeShadowmapSize=2048`: 85.3 fps (11.72 ms),
  +9%, keeps Ultra textures, foliage, grass, LOD and shadow distance.
- VRS upper bound (`[vrs] mode=3`, uniform 2x2 on G-buffer, decal and scene HDR everywhere):
  81.7 vs 77.9 fps (-0.6 ms per pair). Fixed foveated rendering would shade only the periphery
  coarsely, so it could save about half of that: not worth the build for this GPU.
- GPU pass profile (`[perf] gpu_pass_profile`, new, measurement only) at VR Ultra, per eye:
  compute 2.55 ms, post 1.24, G-buffer 0.79, UI/stencil passes 0.41, scene HDR 0.33, scene depth
  0.07; sun shadows 0.62 ms once per pair (shadow pair reuse works). Top shaders per eye: GTAO
  (compute, 0.57 ms), sun-shadow resolve with 39 PCF taps (pixel, 0.54), the FSR 4 ML upscaler
  passes (0.37 + 0.17), tiled lighting (compute, 0.37); the rest is spread over about 130
  shaders below 0.25 ms each.
- Gaps: stamped passes cover 11.5 of 12.8 ms per pair. Submission brackets attribute the rest:
  about 0.58 ms of unstamped engine work (copies, clears and barriers before or between binds),
  0.36 ms for the mod's OpenXR composition per pair (scene copy, HUD blend, spectator, fade),
  0.15 ms in two smaller mod submissions, and only about 0.2 ms of real GPU idle. The CPU is not
  the limit (pair barrier waits 0.001 ms per Present).
- Conclusion: on this GPU the gap to 90 Hz at VR Ultra is settings-bound; no duplicated per-eye
  work of significant size is left (shadows are already shared). Candidates not done: sharing
  view-independent compute between the eyes (many small passes, needs per-pass engine analysis),
  trimming the mod's per-pair composition (at most 0.1-0.2 ms).
- Open: headset check of Ultra with GTAO High and shadow map 2048 plus dynamic FSR 75-100%.
