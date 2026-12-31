#pragma once

#include <cstddef>
#include <cstdint>

#include "game_build.h"

// Per-build addresses of engine-internal functions. The Next-Gen 4.04 values are
// the ones this project was written against. Other builds get an address only
// once it has been located and checked; an address of 0 means "unknown on this
// build", and the hook that needs it stays disabled. Entries for builds other
// than 4.04 also carry the expected leading bytes, verified at runtime before
// the hook is placed, so a wrong address fails closed instead of patching
// unrelated code.
namespace w3vr::engine_addresses {

enum class Function : size_t {
    IsAnyMenu,                    // native theGame.IsAnyMenu (GUI manager)
    IsLoadingScreenVideoPlaying,  // native theGame.IsLoadingScreenVideoPlaying
    ActorIsInGameplayScene,       // native CActor.IsInGameplayScene (+0x2F3)
    ActorIsInNonGameplayCutscene, // native CActor.IsInNonGameplayCutscene (+0x2F2)
    GameIsPlayingNonGameplayScene,  // native theGame.IsCurrentlyPlayingNonGameplayScene
    FrameDataFactory,  // builds a frame (render_context, render_settings, scene_descriptor)
    SceneEnqueue,      // queues a frame as CRenderCommand_RenderScene (render_context, frame)
    TopmostCameraObject,  // native CCameraDirector.GetTopmostCameraObject
    ViewRebuild,       // rebuilds a view's matrices from its inputs (float* view)
    GameplayEntry,     // render-thread gameplay frame task; calls the frame builder
    RenderSceneSetup,  // per-tick scene setup; calls the frame factory
    FrameBuilder,      // render-thread frame build (render_context, frame, extra)
    CameraEnableManualControl,  // native CCustomCamera.EnableManualControl
    CameraDirection,   // native CCameraDirector.GetCameraDirection (first of two copies)
    ViewportResolution,  // (fullscreen, resolution setting, int* width, int* height)
    CameraLightPlacement,  // places one camera light from the render camera (pos + yaw)
    RenderFenceWait,       // CRenderFence wait, vtable +0x18 (fence): blocks until it is signalled
    ParallelFlushCommands, // ParallelRenderCommands::FlushCommands (commands): staged batches -> ready, apply
    DlssConstantsBuilder,  // fills Streamline constants + tags (state, frame_data, reset)
    DlssInputPrepare,      // tags the DLSS inputs (state, frame_data, params)
    DlssSrApply,           // sets DLSS options and evaluates SR (state, frame_data, params, pass, ...)
    TemporalCameraBuild,   // builds a view's temporal camera record (motion-vector camera)
    DlssMipBias,           // (frame_data, _, float* bias): texture LOD bias for the frame's samplers
    FsrUpscaleDispatch,    // FSR upscale dispatch (state, frame_data, params, index, ...)
    FrustumAabbTest,       // (frustum, world box {min, max}): 1 = box fully outside the frustum
    GuiFillRect,           // 2D colour quad into the GUI target (_, x, y, w, h, const uint8_t rgba[4])
    ActorGetHeadBoneIndex,  // native CActor.GetHeadBoneIndex (this, stack, int32_t* result)
    EntityGetBoneWorldMatrix,  // native GetBoneWorldPositionByIndex (this, stack, float* result)
    TransformToEuler,      // (const float* transform, float* euler): rotation of a 4x4 transform
    UpdateDrs,             // bool (mode, fence): picks the dynamic-resolution level of one render
    Count,
};

struct Signature {
    const uint8_t* bytes;
    size_t size;
};

template <size_t N>
constexpr Signature sig(const uint8_t (&bytes)[N]) {
    return Signature{bytes, N};
}

// Remaster (5.x) builds with their own column of addresses and code bytes, in
// column order. A value of 0 (or an empty signature) in a column means
// "unknown on that build": the code that needs it stays off there.
inline constexpr game_build::Build kRemasterColumnBuilds[] = {
    game_build::Build::Remaster501,
    game_build::Build::Remaster501c,
    game_build::Build::Remaster502,
};
inline constexpr size_t kRemasterColumns =
    sizeof(kRemasterColumnBuilds) / sizeof(kRemasterColumnBuilds[0]);

// Column of |build|, or kRemasterColumns when it has none.
constexpr size_t remaster_column(game_build::Build build) {
    for (size_t i = 0; i < kRemasterColumns; ++i) {
        if (kRemasterColumnBuilds[i] == build) {
            return i;
        }
    }
    return kRemasterColumns;
}

// One value per Remaster column.
template <typename T>
struct PerRemaster {
    T column[kRemasterColumns];
};

// The value of |build|'s column, or T{} (0, empty) for builds without one.
template <typename T>
constexpr T at(game_build::Build build, const PerRemaster<T>& values) {
    const size_t column = remaster_column(build);
    return column < kRemasterColumns ? values.column[column] : T{};
}

struct Entry {
    const char* name;
    uintptr_t next_gen_404;
    PerRemaster<uintptr_t> remaster;
    PerRemaster<Signature> remaster_signature;
};

// Whole function: forwards to a GUI-manager virtual (+0x1E0) and stores the
// bool result. Identical in 4.04 and 5.01.
inline constexpr uint8_t kIsAnyMenuBytes[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0xFF, 0x42, 0x30, 0x49, 0x8B,
    0xD8, 0x48, 0x8B, 0x01, 0xFF, 0x90, 0xE0, 0x01, 0x00, 0x00, 0x48, 0x85,
    0xDB, 0x74, 0x02, 0x88, 0x03, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3};

// Whole function: game +0x198 loading screen, its +0x38 player, player vtable
// +0x18 state, active unless the state is 2. Identical in 4.04 and 5.01.
inline constexpr uint8_t kIsLoadingScreenVideoPlayingBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0xFF,
    0x42, 0x30, 0x49, 0x8B, 0xF8, 0x48, 0x8B, 0x99, 0x98, 0x01, 0x00, 0x00,
    0x48, 0x85, 0xDB, 0x74, 0x30, 0x48, 0x8B, 0x4B, 0x38, 0x48, 0x85, 0xC9,
    0x74, 0x1D, 0x48, 0x8B, 0x01, 0xFF, 0x50, 0x18, 0x83, 0xF8, 0x02, 0x75};

// Script-native bool getters: bump the stack code pointer, store one byte
// flag of the object if a result is requested, return.
inline constexpr uint8_t kActorIsInGameplaySceneBytes[] = {
    0x48, 0xFF, 0x42, 0x30, 0x4D, 0x85, 0xC0, 0x74, 0x0A, 0x0F, 0xB6, 0x81,
    0xF3, 0x02, 0x00, 0x00, 0x41, 0x88, 0x00, 0xC3};
inline constexpr uint8_t kActorIsInNonGameplayCutsceneBytes[] = {
    0x48, 0xFF, 0x42, 0x30, 0x4D, 0x85, 0xC0, 0x74, 0x0A, 0x0F, 0xB6, 0x81,
    0xF2, 0x02, 0x00, 0x00, 0x41, 0x88, 0x00, 0xC3};
inline constexpr uint8_t kGameIsPlayingNonGameplaySceneBytes[] = {
    0x48, 0xFF, 0x42, 0x30, 0x4D, 0x85, 0xC0, 0x74, 0x0A, 0x0F, 0xB6, 0x81,
    0x1F, 0x01, 0x00, 0x00, 0x41, 0x88, 0x00, 0xC3};

// Large functions differ between the builds (5.01 is an AVX build); their 5.01
// entries carry the 5.01 prologue, which is unique in the 5.01 exe. The match
// itself comes from the call graph: render-scene setup calls the factory, the
// factory calls the view rebuild, and the enqueue is the only other function
// that builds a CRenderCommand_RenderScene with the same logic.
inline constexpr uint8_t kFrameDataFactory501Bytes[] = {
    0x48, 0x89, 0x54, 0x24, 0x10, 0x55, 0x53, 0x57, 0x48, 0x8D, 0xAC, 0x24,
    0xA0, 0x6C, 0xFF, 0xFF};
inline constexpr uint8_t kFrameDataFactory502Bytes[] = {
    0x48, 0x89, 0x54, 0x24, 0x10, 0x55, 0x53, 0x56, 0x48, 0x8D, 0xAC, 0x24,
    0xA0, 0x6B, 0xFF, 0xFF};
// The 4-byte RIP displacement after these bytes loads RenderSchedulerGlobal.
inline constexpr uint8_t kSceneEnqueue501Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0x05, 0x4F, 0xCF, 0x79};
inline constexpr uint8_t kSceneEnqueue501cBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0x05, 0x8F, 0xC8, 0x79};
inline constexpr uint8_t kSceneEnqueue502Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0x05, 0xCF, 0xF0, 0x80};

inline constexpr uint8_t kTopmostCameraObject501Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0xFF,
    0x42, 0x30, 0x45, 0x33};

inline constexpr uint8_t kViewRebuild501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x48, 0x8D, 0xA8, 0x08, 0xFB,
    0xFF, 0xFF, 0x48, 0x81};
// 5.02: same code with other register allocation; 28 bytes because the
// shorter prologue is common.
inline constexpr uint8_t kViewRebuild502Bytes[] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48,
    0x89, 0x78, 0x18, 0x4C, 0x89, 0x70, 0x20, 0x55, 0x48, 0x8D, 0xA8, 0x88,
    0xFB, 0xFF, 0xFF, 0x48};

inline constexpr uint8_t kGameplayEntry501Bytes[] = {
    0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x15, 0x7B, 0xBA, 0xB4,
    0x03, 0x48, 0x8B, 0xF9};
inline constexpr uint8_t kGameplayEntry501cBytes[] = {
    0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x15, 0xAB, 0x9F, 0xB4,
    0x03, 0x48, 0x8B, 0xF9};
inline constexpr uint8_t kGameplayEntry502Bytes[] = {
    0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x15, 0x03, 0xB2, 0xBB,
    0x03, 0x48, 0x8B, 0xF9};
inline constexpr uint8_t kRenderSceneSetup501Bytes[] = {
    0x40, 0x55, 0x57, 0x48, 0x8D, 0xAC, 0x24, 0x98, 0x08, 0xFF, 0xFF, 0xB8,
    0x68, 0xF8, 0x00, 0x00};
// 5.02: rebuilt with a 0x1F530-byte frame (scene descriptor at rbp+0xFA60).
inline constexpr uint8_t kRenderSceneSetup502Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89,
    0x7C, 0x24, 0x18, 0x55, 0x41, 0x56, 0x41, 0x57, 0xB8, 0x30, 0xF5, 0x01};

// Called from the gameplay entry (return 0x01D0C5E1 on 5.01); passes
// frame+0x10 and the input extent at +0xBEC to the temporal writer.
inline constexpr uint8_t kFrameBuilder501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x50, 0x10, 0x55, 0x53, 0x56, 0x41, 0x54,
    0x41, 0x55, 0x41, 0x56};

// Registered script native; 24 bytes because the first 16 occur 109 times.
inline constexpr uint8_t kCameraEnableManualControl501Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0x42, 0x30, 0x4C, 0x8D, 0x0D, 0x5B, 0x82, 0xC6, 0x03, 0x48, 0x8B, 0xD9};
inline constexpr uint8_t kCameraEnableManualControl501cBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0x42, 0x30, 0x4C, 0x8D, 0x0D, 0x3B, 0x68, 0xC6, 0x03, 0x48, 0x8B, 0xD9};
inline constexpr uint8_t kCameraEnableManualControl502Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0x42, 0x30, 0x4C, 0x8D, 0x0D, 0x3B, 0x5E, 0xCD, 0x03, 0x48, 0x8B, 0xD9};

// Leaf function: inc [rdx+0x30]; vmovss xmm0/1/2, [rcx+0x790/0x794/0x798].
// The signature is exactly the 20-byte prefix the 5.01 prefix hook relocates
// (whole, position-independent instructions; the only branch targets ret).
inline constexpr uint8_t kCameraDirection501Bytes[] = {
    0x48, 0xFF, 0x42, 0x30, 0xC5, 0xFA, 0x10, 0x81, 0x90, 0x07, 0x00, 0x00,
    0xC5, 0xFA, 0x10, 0x89, 0x94, 0x07, 0x00, 0x00};
// 5.02: the camera director fields moved to +0x8E0 (same four getters in the
// same order: +0x8E0, +0x8F0, +0x8D0, +0x8E0).
inline constexpr uint8_t kCameraDirection502Bytes[] = {
    0x48, 0xFF, 0x42, 0x30, 0xC5, 0xFA, 0x10, 0x81, 0xE0, 0x08, 0x00, 0x00,
    0xC5, 0xFA, 0x10, 0x89, 0xE4, 0x08, 0x00, 0x00};

// Same signature and logic as 4.04 (desktop size from DXGI, then the "WxH"
// setting); 5.01 moved the DXGI part into a helper (0x0228E230).
inline constexpr uint8_t kViewportResolution501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x88, 0x48, 0x08, 0x57, 0x48, 0x81, 0xEC, 0xB0, 0x00,
    0x00, 0x00, 0x48, 0x89};

// (light out, render camera, light params, setup, colour, ...): rotates the
// light offset by the camera's yaw (camera[6]) only and adds camera[0..2].
// Only caller: the frame light list (the one reading DisableAllCameraLights).
inline constexpr uint8_t kCameraLightPlacement501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x70, 0x10, 0x4C, 0x89, 0x60, 0x18, 0x55,
    0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xA8, 0xF8, 0xFE, 0xFF, 0xFF, 0x48};

// [FIX:PAIR-ENQUEUE-AFTER-FENCE 1/11] REDengine's per-tick throttle and the
// batched skinning/relink queue (5.01 only).
// CRenderFence wait, slot +0x18 of the CRenderFence vtable (0x037AE648):
// WaitForSingleObject on fence+0x10 in 100 ms steps, pumping messages on the
// main thread between them. Its first 18 bytes are unique in the exe.
inline constexpr uint8_t kRenderFenceWait501Bytes[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x60, 0x48, 0x8B, 0xD9, 0xBA, 0x64, 0x00,
    0x00, 0x00, 0x48, 0x8B, 0x49, 0x10};
// ParallelRenderCommands::FlushCommands (named by the RTTI of its
// FunctionTask lambda); only caller the frame builder (return 0x01C1A6F4).
// 29 bytes because the first 24 (a common prologue) occur 186 times in the
// 5.01 .text; the 29 are unique.
inline constexpr uint8_t kParallelFlushCommands501Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89,
    0x7C, 0x24, 0x18, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
    0xB8, 0xA0, 0xF6, 0x01, 0x00};
// RenderSceneSetup call sites, each ending at its return address: the frame
// factory call (call rel32 to FrameDataFactory) and the per-tick fence wait
// (mov rcx,[rdi+0x1D0]; vmovaps xmm6,xmm0; mov rax,[rcx]; call [rax+0x18]).
inline constexpr uint8_t kRenderSceneFactoryCall501Bytes[] = {
    0xE8, 0x9E, 0x2E, 0x04, 0x00};
inline constexpr uint8_t kRenderSceneFactoryCall501cBytes[] = {
    0xE8, 0x80, 0x2E, 0x04, 0x00};
inline constexpr uint8_t kRenderSceneFactoryCall502Bytes[] = {
    0xE8, 0x91, 0xFB, 0x03, 0x00};
inline constexpr PerRemaster<Signature> kRenderSceneFactoryCallBytes{
    {sig(kRenderSceneFactoryCall501Bytes), sig(kRenderSceneFactoryCall501cBytes),
        sig(kRenderSceneFactoryCall502Bytes)}};
inline constexpr uint8_t kRenderSceneFenceWaitCall501Bytes[] = {
    0x48, 0x8B, 0x8F, 0xD0, 0x01, 0x00, 0x00, 0xC5, 0xF8, 0x28, 0xF0, 0x48,
    0x8B, 0x01, 0xFF, 0x50, 0x18};
inline constexpr PerRemaster<Signature> kRenderSceneFenceWaitCallBytes{
    {sig(kRenderSceneFenceWaitCall501Bytes), sig(kRenderSceneFenceWaitCall501Bytes),
        sig(kRenderSceneFenceWaitCall501Bytes)}};

// DLSS SR on 5.01 (Streamline 2). Leading bytes, unique in the exe at these lengths.
inline constexpr uint8_t kDlssConstantsBuilder501Bytes[] = {
    0x44, 0x88, 0x44, 0x24, 0x18, 0x55, 0x53, 0x41, 0x56, 0x48, 0x8D, 0xAC,
    0x24, 0xA0, 0xC2, 0xFF, 0xFF, 0xB8, 0x60, 0x3E, 0x00, 0x00, 0xE8, 0x55};
inline constexpr uint8_t kDlssConstantsBuilder501cBytes[] = {
    0x44, 0x88, 0x44, 0x24, 0x18, 0x55, 0x53, 0x41, 0x56, 0x48, 0x8D, 0xAC,
    0x24, 0xA0, 0xC2, 0xFF, 0xFF, 0xB8, 0x60, 0x3E, 0x00, 0x00, 0xE8, 0x75};
inline constexpr uint8_t kDlssConstantsBuilder502Bytes[] = {
    0x44, 0x88, 0x44, 0x24, 0x18, 0x55, 0x56, 0x57, 0x48, 0x8D, 0xAC, 0x24,
    0x80, 0xC8, 0xFF, 0xFF, 0xB8, 0x80, 0x38, 0x00, 0x00, 0xE8, 0xE6, 0x94};
inline constexpr uint8_t kDlssInputPrepare501Bytes[] = {
    0x40, 0x55, 0x56, 0x41, 0x56, 0x48, 0x8D, 0x6C, 0x24, 0xB9, 0x48, 0x81,
    0xEC, 0xF0, 0x00, 0x00, 0x00, 0x48, 0x83, 0x3A, 0x00, 0x48, 0x8B, 0xF2};
inline constexpr uint8_t kDlssSrApply501Bytes[] = {
    0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D,
    0x6C, 0x24, 0xA0, 0x48, 0x81, 0xEC, 0x60, 0x01, 0x00, 0x00, 0x80, 0x79};
// Same code as 4.04 0x015FE010 apart from the AVX encoding; its 0x4E-byte
// wrapper (5.01 0x02291BB0, 4.04 0x015FFA40) matches instruction for instruction.
inline constexpr uint8_t kTemporalCameraBuild501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48,
    0x89, 0x78, 0x18, 0x55, 0x48, 0x8D, 0xA8, 0x18, 0xFF, 0xFF, 0xFF, 0x48,
    0x81, 0xEC, 0xE0, 0x01, 0x00, 0x00, 0xC5, 0xFC};
// 5.02 replaced the builder by a leaf (record, time, view) that copies a
// rebuilt view into its 0x180-byte record: vmovss [rcx+4],xmm1; mov byte ptr
// [rcx],1; then position and rotation from [r8], [r8+4], [r8+8]. Called after
// the view rebuild (0x02392462: record at object+0x750, view at object+0xE0).
inline constexpr uint8_t kTemporalCameraSnapshot502Bytes[] = {
    0xC5, 0xFA, 0x11, 0x49, 0x04, 0xC6, 0x01, 0x01, 0x41, 0x8B, 0x00, 0x89,
    0x41, 0x10, 0x41, 0x8B, 0x40, 0x04, 0x89, 0x41, 0x14, 0x41, 0x8B, 0x40,
    0x08, 0x89, 0x41, 0x18};
// Its direct calls, which the mod redirects to read the engine's frame time
// (the leaf starts with a VEX instruction a prologue hook cannot relocate).
// The fifth caller (0x024BBF1B) tail-jumps and is left alone.
inline constexpr uint8_t kTemporalCameraSnapshotCall502aBytes[] = {
    0xE8, 0x3B, 0x29, 0x27, 0x00};
inline constexpr uint8_t kTemporalCameraSnapshotCall502bBytes[] = {
    0xE8, 0xA9, 0x61, 0xF4, 0xFF};
inline constexpr uint8_t kTemporalCameraSnapshotCall502cBytes[] = {
    0xE8, 0x31, 0x60, 0xF4, 0xFF};
inline constexpr uint8_t kTemporalCameraSnapshotCall502dBytes[] = {
    0xE8, 0xF9, 0xC8, 0xDD, 0xFF};
// [FEATURE:REMASTER-DLSS-IMAGE 1/5] 5.01 texture LOD bias, called by the frame
// builder (0x141C1AC02) and two other passes. Unless frame_data+0xBEC is set,
// AA modes 3-8 get clamp(log2(render_h / output_h) - 1, -3, 0) plus the
// TextureMipBias setting (render_h at frame_data+0xBE0, output_h at +0xBE8),
// other modes TextureMipBias alone. push rbx; sub rsp,0x30; cmp byte ptr
// [rcx+0xBEC],0; mov rbx,r8; mov r8,rcx; jne: unique in the 5.01 exe.
inline constexpr uint8_t kDlssMipBias501Bytes[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x80, 0xB9, 0xEC, 0x0B, 0x00, 0x00,
    0x00, 0x49, 0x8B, 0xD8, 0x4C, 0x8B, 0xC1, 0x0F, 0x85, 0x84, 0x00, 0x00,
    0x00};
// 5.02: the same with cmp byte ptr [rcx+0xCEC],0 (frame_data moved by +0x100).
inline constexpr uint8_t kDlssMipBias502Bytes[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x80, 0xB9, 0xEC, 0x0C, 0x00, 0x00,
    0x00, 0x49, 0x8B, 0xD8, 0x4C, 0x8B, 0xC1, 0x0F, 0x85, 0x84, 0x00, 0x00,
    0x00};

// [FIX:REMASTER-PAIR-JITTER 1/6] 5.01 only. The frame builder (FrameBuilder)
// asks the temporal jitter generator (0x01C0A9B0: (context, float2* out,
// mode, frame_data, index); Halton(3,2) of index + 1, or the FidelityFX
// jitter query for FSR) twice per render: the current jitter with the render
// counter (render context +0x7F0, +1 per engine render) and the previous one
// with counter - 1. In strict Stereo every eye render advances the counter,
// so each eye's own history only ever sees every other Halton sample (half
// the pixel in y) and the two eyes jitter differently. Generator entry:
// mov [rsp+8],rcx; push rbx; push rdi; push r14; sub rsp,0x70; xor ebx,ebx;
// lea r14,[rdx+4]. 5.02 keeps the arguments and the calls (counter at render
// context +0x810) but allocates other registers: push rbx; push rbp; push rsi;
// xor ebp,ebp; lea rsi,[rdx+4].
inline constexpr PerRemaster<uintptr_t> kTemporalJitterGeneratorRva{
    {0x01C0A9B0, 0x01C0A570, 0x01C13700}};
inline constexpr uint8_t kTemporalJitterGenerator501Bytes[] = {
    0x48, 0x89, 0x4C, 0x24, 0x08, 0x53, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC,
    0x70, 0x33, 0xDB, 0x4C, 0x8D, 0x72, 0x04};
inline constexpr uint8_t kTemporalJitterGenerator502Bytes[] = {
    0x48, 0x89, 0x4C, 0x24, 0x08, 0x53, 0x55, 0x56, 0x48, 0x83, 0xEC, 0x70,
    0x33, 0xED, 0x48, 0x8D, 0x72, 0x04};
inline constexpr PerRemaster<Signature> kTemporalJitterGeneratorBytes{
    {sig(kTemporalJitterGenerator501Bytes), sig(kTemporalJitterGenerator501Bytes),
        sig(kTemporalJitterGenerator502Bytes)}};
// The current-jitter call, from its counter load: mov eax,[rsi+0x7F0];
// lea rdx,[rsp+0x50]; mov r9,r14; mov [rsp+0x20],eax; call rel32.
inline constexpr PerRemaster<uintptr_t> kTemporalJitterCurrentSiteRva{
    {0x01C1B754, 0x01C1B304, 0x01C24257}};
inline constexpr PerRemaster<uintptr_t> kTemporalJitterCurrentCallRva{
    {0x01C1B766, 0x01C1B316, 0x01C24269}};
inline constexpr uint8_t kTemporalJitterCurrentSite501Bytes[] = {
    0x8B, 0x86, 0xF0, 0x07, 0x00, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x50, 0x4D,
    0x8B, 0xCE, 0x89, 0x44, 0x24, 0x20, 0xE8, 0x45, 0xF2, 0xFE, 0xFF};
inline constexpr uint8_t kTemporalJitterCurrentSite501cBytes[] = {
    0x8B, 0x86, 0xF0, 0x07, 0x00, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x50, 0x4D,
    0x8B, 0xCE, 0x89, 0x44, 0x24, 0x20, 0xE8, 0x55, 0xF2, 0xFE, 0xFF};
inline constexpr uint8_t kTemporalJitterCurrentSite502Bytes[] = {
    0x8B, 0x86, 0x10, 0x08, 0x00, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x50, 0x4D,
    0x8B, 0xCE, 0x89, 0x44, 0x24, 0x20, 0xE8, 0x92, 0xF4, 0xFE, 0xFF};
inline constexpr PerRemaster<Signature> kTemporalJitterCurrentSiteBytes{
    {sig(kTemporalJitterCurrentSite501Bytes), sig(kTemporalJitterCurrentSite501cBytes),
        sig(kTemporalJitterCurrentSite502Bytes)}};
// The previous-jitter call: mov eax,[rsi+0x7F0]; mov r9,r14; dec eax;
// mov [rsp+0x20],eax; mov r8d,[r8+0x74]; call rel32.
inline constexpr PerRemaster<uintptr_t> kTemporalJitterPreviousSiteRva{
    {0x01C1B773, 0x01C1B323, 0x01C24277}};
inline constexpr PerRemaster<uintptr_t> kTemporalJitterPreviousCallRva{
    {0x01C1B786, 0x01C1B336, 0x01C2428A}};
inline constexpr uint8_t kTemporalJitterPreviousSite501Bytes[] = {
    0x8B, 0x86, 0xF0, 0x07, 0x00, 0x00, 0x4D, 0x8B, 0xCE, 0xFF, 0xC8, 0x89,
    0x44, 0x24, 0x20, 0x45, 0x8B, 0x40, 0x74, 0xE8, 0x25, 0xF2, 0xFE, 0xFF};
inline constexpr uint8_t kTemporalJitterPreviousSite501cBytes[] = {
    0x8B, 0x86, 0xF0, 0x07, 0x00, 0x00, 0x4D, 0x8B, 0xCE, 0xFF, 0xC8, 0x89,
    0x44, 0x24, 0x20, 0x45, 0x8B, 0x40, 0x74, 0xE8, 0x35, 0xF2, 0xFE, 0xFF};
inline constexpr uint8_t kTemporalJitterPreviousSite502Bytes[] = {
    0x8B, 0x86, 0x10, 0x08, 0x00, 0x00, 0x4D, 0x8B, 0xCE, 0xFF, 0xC8, 0x89,
    0x44, 0x24, 0x20, 0x45, 0x8B, 0x40, 0x74, 0xE8, 0x71, 0xF4, 0xFE, 0xFF};
inline constexpr PerRemaster<Signature> kTemporalJitterPreviousSiteBytes{
    {sig(kTemporalJitterPreviousSite501Bytes), sig(kTemporalJitterPreviousSite501cBytes),
        sig(kTemporalJitterPreviousSite502Bytes)}};

// [FIX:REMASTER-PAIR-NOISE 1/4] 5.01 only. The builder copies the render
// counter to frame_data +0xC40. GTAO (0x01D19810) uses it & 63 as its noise
// index and the screen-space shadow pass (0x01C6CC20) passes it to its
// constants, so both noise patterns differ per eye and each eye's GTAO
// history sees only every other index. Each site is one 7-byte load from
// r14 = frame_data, which the mod replaces with a call into a stub.
// GTAO: mov ecx,[r14+0xBE0]; mov edx,[r14+0xC40] (site); mov [rip+..],eax.
inline constexpr PerRemaster<uintptr_t> kGtaoNoiseReadContextRva{
    {0x01D1A0A6, 0x01D19B46, 0x01D25476}};
inline constexpr PerRemaster<uintptr_t> kGtaoNoiseReadRva{
    {0x01D1A0AD, 0x01D19B4D, 0x01D2547D}};
inline constexpr uint8_t kGtaoNoiseReadContext501Bytes[] = {
    0x41, 0x8B, 0x8E, 0xE0, 0x0B, 0x00, 0x00, 0x41, 0x8B, 0x96, 0x40, 0x0C,
    0x00, 0x00, 0x89, 0x05};
// 5.02: frame_data +0xCE0 / +0xD40.
inline constexpr uint8_t kGtaoNoiseReadContext502Bytes[] = {
    0x41, 0x8B, 0x8E, 0xE0, 0x0C, 0x00, 0x00, 0x41, 0x8B, 0x96, 0x40, 0x0D,
    0x00, 0x00, 0x89, 0x05};
inline constexpr PerRemaster<Signature> kGtaoNoiseReadContextBytes{
    {sig(kGtaoNoiseReadContext501Bytes), sig(kGtaoNoiseReadContext501Bytes),
        sig(kGtaoNoiseReadContext502Bytes)}};
// Screen shadows: jne +0x0C; mov eax,[r14+0xC40] (site); mov [rbp-0x60],eax;
// jmp +3. 5.02 loads it through rsi = frame_data: jne +0x0B; mov eax,
// [rsi+0xD40] (6 bytes, no REX); mov [rbp-0x60],eax; jmp +3.
inline constexpr PerRemaster<uintptr_t> kScreenShadowNoiseReadContextRva{
    {0x01C6D1A8, 0x01C6CD48, 0x01C777B1}};
inline constexpr PerRemaster<uintptr_t> kScreenShadowNoiseReadRva{
    {0x01C6D1AA, 0x01C6CD4A, 0x01C777B3}};
inline constexpr uint8_t kScreenShadowNoiseReadContext501Bytes[] = {
    0x75, 0x0C, 0x41, 0x8B, 0x86, 0x40, 0x0C, 0x00, 0x00, 0x89, 0x45, 0xA0,
    0xEB, 0x03};
inline constexpr uint8_t kScreenShadowNoiseReadContext502Bytes[] = {
    0x75, 0x0B, 0x8B, 0x86, 0x40, 0x0D, 0x00, 0x00, 0x89, 0x45, 0xA0, 0xEB,
    0x03};
inline constexpr PerRemaster<Signature> kScreenShadowNoiseReadContextBytes{
    {sig(kScreenShadowNoiseReadContext501Bytes), sig(kScreenShadowNoiseReadContext501Bytes),
        sig(kScreenShadowNoiseReadContext502Bytes)}};
// Base register (x86 number) of a frame-data noise load: rsi (6), rdi (7),
// r13 (13) or r14 (14). The GTAO load always uses r14.
inline constexpr uint8_t kFrameNoiseBaseRsi = 6;
inline constexpr uint8_t kFrameNoiseBaseRdi = 7;
inline constexpr uint8_t kFrameNoiseBaseR13 = 13;
inline constexpr uint8_t kFrameNoiseBaseR14 = 14;
inline constexpr PerRemaster<uint8_t> kScreenShadowNoiseReadBase{
    {kFrameNoiseBaseR14, kFrameNoiseBaseR14, kFrameNoiseBaseRsi}};
// Longest replaced load: mov reg,[r13|r14+disp32] (7 bytes; rsi|rdi 6).
inline constexpr size_t kFrameNoiseReadBytes = 7;

// Additional Remaster FrameData+RenderCounter reads outside the GTAO and
// primary ScreenShadow sites (all 5.02-only).
struct FrameNoiseReadSite {
    const char* name;
    uintptr_t context_rva;
    Signature context;
    uintptr_t read_rva;
    uint8_t base_register;
    bool destination_edx;
};

struct FrameNoiseReadSites {
    const FrameNoiseReadSite* sites;
    size_t count;
};

// Second ScreenShadows CB read ([rsi+0xD40] -> [rbp-0x50]), unconditional.
inline constexpr uint8_t kScreenShadowNoise2Context502Bytes[] = {
    0x44, 0x89, 0x65, 0x9C, 0x8B, 0x86, 0x40, 0x0D, 0x00, 0x00, 0x89, 0x45,
    0xB0};
// RenderNormalEpilogueTaskBatch ([rdi+0xD40] -> edx -> [rsp+0x58]).
inline constexpr uint8_t kEpilogueNoiseContext502Bytes[] = {
    0x89, 0x55, 0x94, 0x89, 0x55, 0xE4, 0x8B, 0x97, 0x40, 0x0D, 0x00, 0x00,
    0x89, 0x54, 0x24, 0x58};
// Quarter-res ping-pong pass shader constant ([r13+0xD40] -> eax).
inline constexpr uint8_t kQuarterResNoiseContext502Bytes[] = {
    0x42, 0x8B, 0x8C, 0x01, 0x74, 0xE0, 0x07, 0x00, 0x41, 0x8B, 0x85, 0x40,
    0x0D, 0x00, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x30};
// HairWorks TAA/FSR/DLSS counter reads ([r13+0xD40] -> eax).
inline constexpr uint8_t kHairWorksNoise1Context502Bytes[] = {
    0x49, 0x3B, 0xC4, 0x75, 0x1D, 0x41, 0x8B, 0x85, 0x40, 0x0D, 0x00, 0x00,
    0x41, 0x39, 0x87, 0xB0, 0x01, 0x00, 0x00};
inline constexpr uint8_t kHairWorksNoise2Context502Bytes[] = {
    0x88, 0x45, 0x81, 0x41, 0x8B, 0x85, 0x40, 0x0D, 0x00, 0x00, 0x89, 0x44,
    0x24, 0x7C};
inline constexpr uint8_t kHairWorksNoise3Context502Bytes[] = {
    0x85, 0xC0, 0x78, 0x15, 0x41, 0x8B, 0x85, 0x40, 0x0D, 0x00, 0x00, 0x4D,
    0x89, 0xA7, 0xA8, 0x01, 0x00, 0x00};

inline constexpr FrameNoiseReadSite kExtraFrameNoiseReads502[] = {
    {"ScreenShadowNoiseRead2", 0x01C77643,
        sig(kScreenShadowNoise2Context502Bytes), 0x01C77647, kFrameNoiseBaseRsi,
        false},
    {"EpilogueNoiseRead", 0x01C17518, sig(kEpilogueNoiseContext502Bytes),
        0x01C1751E, kFrameNoiseBaseRdi, true},
    {"QuarterResNoiseRead", 0x01CD095B, sig(kQuarterResNoiseContext502Bytes),
        0x01CD0963, kFrameNoiseBaseR13, false},
    {"HairWorksNoiseRead1", 0x01D03BFE, sig(kHairWorksNoise1Context502Bytes),
        0x01D03C03, kFrameNoiseBaseR13, false},
    {"HairWorksNoiseRead2", 0x01D048E1, sig(kHairWorksNoise2Context502Bytes),
        0x01D048E4, kFrameNoiseBaseR13, false},
    {"HairWorksNoiseRead3", 0x01D049C8, sig(kHairWorksNoise3Context502Bytes),
        0x01D049CC, kFrameNoiseBaseR13, false},
};

inline constexpr PerRemaster<FrameNoiseReadSites> kExtraFrameNoiseReads{
    {FrameNoiseReadSites{}, FrameNoiseReadSites{},
        FrameNoiseReadSites{kExtraFrameNoiseReads502,
            sizeof(kExtraFrameNoiseReads502) /
                sizeof(kExtraFrameNoiseReads502[0])}}};

// [FEATURE:REMASTER-FSR-PER-EYE 1/7] 5.01 FSR upscale dispatch, the only
// caller of ffxDispatch with FFX_API_DISPATCH_DESC_TYPE_UPSCALE (0x01C66C3D).
// The upscaler selection (0x01C09F57) passes the FSR state (renderer +0xD0)
// and the same frame_data as the DLSS functions. It dispatches on the
// ffxContext at state +0x40 (created by 0x01C64D20, one per game) and takes
// the history reset from the byte at state +0x26, which it clears afterwards
// unless frame generation owns it (state +0x24). Leading bytes up to the
// RIP-relative compare, unique in the exe.
inline constexpr uint8_t kFsrUpscaleDispatch501Bytes[] = {
    0x40, 0x55, 0x53, 0x57, 0x41, 0x56, 0x48, 0x8D, 0xAC, 0x24, 0x68, 0xFE,
    0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x98, 0x02, 0x00, 0x00, 0x80, 0x3D};
// 5.02: push rsi as well (the ffxContext is still lea rcx,[rbx+0x40]).
inline constexpr uint8_t kFsrUpscaleDispatch502Bytes[] = {
    0x40, 0x55, 0x53, 0x56, 0x57, 0x48, 0x8D, 0xAC, 0x24, 0x68, 0xFE, 0xFF,
    0xFF, 0x48, 0x81, 0xEC, 0x98, 0x02, 0x00, 0x00, 0x80, 0x3D};
// [FEATURE:REMASTER-FSR2-PER-EYE 1/4] The built-in FSR 2 (GPUs the FidelityFX
// loader does not serve with FSR 4, e.g. NVIDIA, Intel, RX 6000): the upscale
// dispatch above starts with cmp byte [flag], 0 (disp32 right after these
// bytes); with the flag set it calls the exe's own FSR 2 (0x01CD4A20) on the
// object at state +8 with the same frame_data and the render surfaces
// (CRenderSurfaces; CRenderTarget* table at +0x30, indexed by the
// render-target name) and returns. That FSR 2 keeps its per-frame state in the
// object: +0x10 a counter whose low bit picks the ping-pong history pair,
// +0x14 the reset byte (read and cleared on entry), +0x3C the constants'
// frame index (0 after a reset, +1 per dispatch). Its history lives in five
// engine render targets: RTN_FSR2_LockStatus1/2 (0x5A/0x5B),
// RTN_FSR2_InternalUpscaled1/2 (0x5C/0x5D) and RTN_FSR2_LumaHistory (0x5F);
// the other RTN_FSR2_* targets are written and read within one dispatch.
// Bytes at FsrBuiltinBranch: je over it; mov eax,[rbp+0x1E0];
// mov rcx,[rcx+8]; mov [rsp+0x20],eax; call rel32 (-> Fsr2BuiltinDispatch).
// Between the flag's disp32 and the branch: the compare's 0, then the argument
// moves (5.01 mov rdi,r8; mov r14,rdx; mov rbx,rcx; 5.02 mov rsi,r8;
// mov rdi,rdx; mov rbx,rcx).
inline constexpr uint8_t kFsrAfterFlagTest501Bytes[] = {
    0x00, 0x49, 0x8B, 0xF8, 0x4C, 0x8B, 0xF2, 0x48, 0x8B, 0xD9};
inline constexpr uint8_t kFsrAfterFlagTest502Bytes[] = {
    0x00, 0x49, 0x8B, 0xF0, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xD9};
inline constexpr PerRemaster<Signature> kFsrAfterFlagTestBytes{
    {sig(kFsrAfterFlagTest501Bytes), sig(kFsrAfterFlagTest501Bytes),
        sig(kFsrAfterFlagTest502Bytes)}};
inline constexpr uint8_t kFsrBuiltinBranch501Bytes[] = {
    0x74, 0x20, 0x8B, 0x85, 0xE0, 0x01, 0x00, 0x00, 0x48, 0x8B, 0x49, 0x08,
    0x89, 0x44, 0x24, 0x20, 0xE8};
inline constexpr uint8_t kFsrBuiltinBranch502Bytes[] = {
    0x74, 0x1F, 0x8B, 0x85, 0xE0, 0x01, 0x00, 0x00, 0x48, 0x8B, 0x49, 0x08,
    0x89, 0x44, 0x24, 0x20, 0xE8};
inline constexpr PerRemaster<Signature> kFsrBuiltinBranchBytes{
    {sig(kFsrBuiltinBranch501Bytes), sig(kFsrBuiltinBranch501Bytes),
        sig(kFsrBuiltinBranch502Bytes)}};
inline constexpr uint8_t kFsr2BuiltinDispatch501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41,
    0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0x88};
inline constexpr PerRemaster<Signature> kFsr2BuiltinDispatchBytes{
    {sig(kFsr2BuiltinDispatch501Bytes), sig(kFsr2BuiltinDispatch501Bytes),
        sig(kFsr2BuiltinDispatch501Bytes)}};
// movzx eax,byte [rcx+0x14] ... mov r15,rcx; mov byte [rcx+0x14],0
inline constexpr uint8_t kFsr2DispatchReset501Bytes[] = {
    0x0F, 0xB6, 0x41, 0x14, 0x33, 0xDB, 0x88, 0x85, 0xD8, 0x00, 0x00, 0x00,
    0x48, 0x8B, 0xFA, 0x49, 0x63, 0xC1, 0x4C, 0x8B, 0xF9, 0xC6, 0x41, 0x14,
    0x00};
inline constexpr PerRemaster<Signature> kFsr2DispatchResetBytes{
    {sig(kFsr2DispatchReset501Bytes), sig(kFsr2DispatchReset501Bytes),
        sig(kFsr2DispatchReset501Bytes)}};
// mov eax,[r15+0x10]; and eax,1; ...; mov r9,[r8+rcx*8+0x300] (LockStatus).
// 5.02: the target table is one entry later (+0x308, +0x318, +0x330).
inline constexpr uint8_t kFsr2DispatchParity501Bytes[] = {
    0x41, 0x8B, 0x47, 0x10, 0x83, 0xE0, 0x01, 0x89, 0x55, 0x80, 0x8B, 0xC8,
    0x83, 0xF0, 0x01, 0x4D, 0x8B, 0x8C, 0xC8, 0x00, 0x03, 0x00, 0x00};
inline constexpr uint8_t kFsr2DispatchParity502Bytes[] = {
    0x41, 0x8B, 0x47, 0x10, 0x83, 0xE0, 0x01, 0x89, 0x55, 0x90, 0x8B, 0xC8,
    0x83, 0xF0, 0x01, 0x4D, 0x8B, 0x8C, 0xC8, 0x08, 0x03, 0x00, 0x00};
inline constexpr PerRemaster<Signature> kFsr2DispatchParityBytes{
    {sig(kFsr2DispatchParity501Bytes), sig(kFsr2DispatchParity501Bytes),
        sig(kFsr2DispatchParity502Bytes)}};
// mov rax,[r8+rcx*8+0x310] (InternalUpscaled)
inline constexpr uint8_t kFsr2DispatchUpscaled501Bytes[] = {
    0x49, 0x8B, 0x84, 0xC8, 0x10, 0x03, 0x00, 0x00};
inline constexpr uint8_t kFsr2DispatchUpscaled502Bytes[] = {
    0x49, 0x8B, 0x84, 0xC8, 0x18, 0x03, 0x00, 0x00};
inline constexpr PerRemaster<Signature> kFsr2DispatchUpscaledBytes{
    {sig(kFsr2DispatchUpscaled501Bytes), sig(kFsr2DispatchUpscaled501Bytes),
        sig(kFsr2DispatchUpscaled502Bytes)}};
// mov rax,[r8+0x328] (LumaHistory)
inline constexpr uint8_t kFsr2DispatchLuma501Bytes[] = {
    0x49, 0x8B, 0x80, 0x28, 0x03, 0x00, 0x00};
inline constexpr uint8_t kFsr2DispatchLuma502Bytes[] = {
    0x49, 0x8B, 0x80, 0x30, 0x03, 0x00, 0x00};
inline constexpr PerRemaster<Signature> kFsr2DispatchLumaBytes{
    {sig(kFsr2DispatchLuma501Bytes), sig(kFsr2DispatchLuma501Bytes),
        sig(kFsr2DispatchLuma502Bytes)}};
// test r8b,r8b; je; mov [r15+0x3C],ebx; jmp; inc dword [r15+0x3C]
inline constexpr uint8_t kFsr2DispatchFrameIndex501Bytes[] = {
    0x45, 0x84, 0xC0, 0x74, 0x06, 0x41, 0x89, 0x5F, 0x3C, 0xEB, 0x04, 0x41,
    0xFF, 0x47, 0x3C};
inline constexpr PerRemaster<Signature> kFsr2DispatchFrameIndexBytes{
    {sig(kFsr2DispatchFrameIndex501Bytes), sig(kFsr2DispatchFrameIndex501Bytes),
        sig(kFsr2DispatchFrameIndex501Bytes)}};
// inc eax; and eax,0xF; mov [r15+0x10],eax
inline constexpr uint8_t kFsr2DispatchCounter501Bytes[] = {
    0xFF, 0xC0, 0x83, 0xE0, 0x0F, 0x41, 0x89, 0x47, 0x10};
inline constexpr PerRemaster<Signature> kFsr2DispatchCounterBytes{
    {sig(kFsr2DispatchCounter501Bytes), sig(kFsr2DispatchCounter501Bytes),
        sig(kFsr2DispatchCounter501Bytes)}};
// CRenderTarget (0x50 bytes, vtable 0x036EBA80): +8 the GpuApi texture id,
// +0xC/+0x10 size, +0x14 type, +0x18 format. Vtable slot 1 releases the
// texture and clears +8; slot 2 creates it from the object's description and
// stores the id at +8 (the store below), without touching anything else.
inline constexpr uint8_t kRenderTargetRelease501Bytes[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0x41, 0x08, 0x48, 0x8D, 0x59,
    0x08, 0x85, 0xC0, 0x74};
inline constexpr PerRemaster<Signature> kRenderTargetReleaseBytes{
    {sig(kRenderTargetRelease501Bytes), sig(kRenderTargetRelease501Bytes),
        sig(kRenderTargetRelease501Bytes)}};
inline constexpr uint8_t kRenderTargetCreate501Bytes[] = {
    0x40, 0x55, 0x53, 0x41, 0x55, 0x41, 0x56, 0x48, 0x8D, 0xAC, 0x24, 0x78,
    0xFF, 0xFF, 0xFF, 0x48};
inline constexpr PerRemaster<Signature> kRenderTargetCreateBytes{
    {sig(kRenderTargetCreate501Bytes), sig(kRenderTargetCreate501Bytes),
        sig(kRenderTargetCreate501Bytes)}};
// cmp dword [r13+0x14],9; lea rcx,[r13+8]; mov [rcx],r14d
inline constexpr uint8_t kRenderTargetIdStore501Bytes[] = {
    0x41, 0x83, 0x7D, 0x14, 0x09, 0x49, 0x8D, 0x4D, 0x08, 0x44, 0x89, 0x31};
inline constexpr PerRemaster<Signature> kRenderTargetIdStoreBytes{
    {sig(kRenderTargetIdStore501Bytes), sig(kRenderTargetIdStore501Bytes),
        sig(kRenderTargetIdStore501Bytes)}};

// [FIX:HUD-FADE-FILL] Fill-rect helper of the GUI pass (5.01 only): two
// vertex-coloured triangles with the render state at 0x05C78BF0. Its only
// callers draw the screen fade (GuiFadeFillReturn, FadeObjectFillReturn); the
// fill lands in the same target as the Flash HUD.
inline constexpr uint8_t kGuiFillRect501Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89,
    0x7C, 0x24, 0x18, 0x55, 0x48, 0x8D, 0x6C, 0x24, 0xB9, 0x48, 0x81, 0xEC,
    0xD0, 0x00, 0x00, 0x00, 0x8B, 0xDA, 0x41, 0x8B, 0xF1};
// First-person head channel: the whole script native (identical in 4.04 and every
// 5.x build) and the prologues of the bone-matrix native and the transform-to-euler
// helper (identical in 5.01, 5.01c and 5.02; 5.x uses VEX after the prologue).
inline constexpr uint8_t kActorGetHeadBoneIndexBytes[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0xFF, 0x42, 0x30, 0x48, 0x81,
    0xC1, 0x00, 0x02, 0x00, 0x00, 0x49, 0x8B, 0xD8, 0x48, 0x8B, 0x01, 0xFF,
    0x50, 0x38, 0x48, 0x85, 0xDB, 0x74, 0x02, 0x89, 0x03, 0x48, 0x83, 0xC4,
    0x20, 0x5B, 0xC3};
inline constexpr uint8_t kEntityGetBoneWorldMatrix501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x18, 0x48,
    0x89, 0x78, 0x20, 0x55, 0x48, 0x8D, 0x68, 0xA1, 0x48, 0x81, 0xEC, 0x00,
    0x01, 0x00, 0x00, 0xC5, 0xF8, 0x29, 0x70, 0xE8};
inline constexpr uint8_t kTransformToEuler501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x57, 0x48, 0x81, 0xEC, 0x90,
    0x00, 0x00, 0x00, 0xC5, 0xFA, 0x10, 0x41, 0x04, 0xC5, 0xFA, 0x10, 0x69,
    0x24, 0xC5, 0xF8, 0x29, 0x70, 0xE8, 0xC5, 0xFA};
// Code at the two fade sites, checked before the fill-rect detour is placed:
// the GUI pass's "fade amount > 0" test (vcomiss xmm0,[rdi+0x48]; jae) and the
// call instructions that end at the two return addresses.
inline constexpr uint8_t kGuiFadeAmountTest501Bytes[] = {
    0xC5, 0xF8, 0x2F, 0x47, 0x48, 0x0F, 0x83};
inline constexpr PerRemaster<Signature> kGuiFadeAmountTestBytes{
    {sig(kGuiFadeAmountTest501Bytes), sig(kGuiFadeAmountTest501Bytes),
        sig(kGuiFadeAmountTest501Bytes)}};
inline constexpr uint8_t kGuiFadeFillCall501Bytes[] = {
    0xE8, 0x5D, 0x28, 0x07, 0x00};
inline constexpr uint8_t kGuiFadeFillCall501cBytes[] = {
    0xE8, 0xFD, 0x26, 0x07, 0x00};
inline constexpr uint8_t kGuiFadeFillCall502Bytes[] = {
    0xE8, 0x7D, 0x33, 0x07, 0x00};
inline constexpr PerRemaster<Signature> kGuiFadeFillCallBytes{
    {sig(kGuiFadeFillCall501Bytes), sig(kGuiFadeFillCall501cBytes),
        sig(kGuiFadeFillCall502Bytes)}};
inline constexpr uint8_t kFadeObjectFillCall501Bytes[] = {
    0xE8, 0x33, 0xDE, 0x08, 0x00};
inline constexpr uint8_t kFadeObjectFillCall501cBytes[] = {
    0xE8, 0xD3, 0xDC, 0x08, 0x00};
inline constexpr uint8_t kFadeObjectFillCall502Bytes[] = {
    0xE8, 0xC3, 0xEE, 0x08, 0x00};
inline constexpr PerRemaster<Signature> kFadeObjectFillCallBytes{
    {sig(kFadeObjectFillCall501Bytes), sig(kFadeObjectFillCall501cBytes),
        sig(kFadeObjectFillCall502Bytes)}};

// [FIX:REMASTER-ANIMATED-VISIBILITY 1/8] Frustum AABB test (frustum, world
// box {min at +0, max at +0x10}). Both builds return al = 1 when the box is
// fully outside one of the six planes and 0 when it is inside or
// intersecting. 5.01 rewrote it with AVX over a structure-of-arrays frustum
// (planes at +0x80..+0x140). In each build its only caller is the
// animated-component visibility update (AnimatedComponentVisibilityReturn).
// The 5.01 code has a VEX instruction at byte 4 (MinHook cannot relocate it)
// and a RIP-relative one at byte 13 (too short for prefix_hook), so on 5.01
// the mod redirects that one call (src/call_site_hook.h) and leaves the
// function itself unpatched.
inline constexpr uint8_t kFrustumAabbTest501Bytes[] = {
    0x48, 0x83, 0xEC, 0x18, 0xC5, 0xF8, 0x10, 0x52, 0x10, 0xC5, 0xE8, 0x58,
    0x02, 0xC5, 0xF8, 0x59};
// The visibility update's call of the test (call rel32, ending at the return
// address; the rel32 encodes FrustumAabbTest) and the code right after it:
// lea rcx,[r15+0xF50]; mov [r15+0xF74],al (the "outside" byte the update
// branches on).
inline constexpr uint8_t kAnimatedComponentFrustumCall501Bytes[] = {
    0xE8, 0x20, 0x38, 0x56, 0xFE};
inline constexpr uint8_t kAnimatedComponentFrustumCall501cBytes[] = {
    0xE8, 0x80, 0x51, 0x56, 0xFE};
inline constexpr uint8_t kAnimatedComponentFrustumCall502Bytes[] = {
    0xE8, 0xA0, 0x64, 0x55, 0xFE};
inline constexpr PerRemaster<Signature> kAnimatedComponentFrustumCallBytes{
    {sig(kAnimatedComponentFrustumCall501Bytes), sig(kAnimatedComponentFrustumCall501cBytes),
        sig(kAnimatedComponentFrustumCall502Bytes)}};
inline constexpr uint8_t kAnimatedComponentFrustumStore501Bytes[] = {
    0x49, 0x8D, 0x8F, 0x50, 0x0F, 0x00, 0x00, 0x41, 0x88, 0x87, 0x74, 0x0F,
    0x00, 0x00};
inline constexpr PerRemaster<Signature> kAnimatedComponentFrustumStoreBytes{
    {sig(kAnimatedComponentFrustumStore501Bytes), sig(kAnimatedComponentFrustumStore501Bytes),
        sig(kAnimatedComponentFrustumStore501Bytes)}};

// [FIX:REMASTER-ASYNC-ANIM-TICK-VISIBILITY 1/5] 5.01 only. The async
// animation tick (CAsyncAnimTickManager, tick 0x14265D900) skips every
// registered entity (CAnimatedEntity, CBgCutsceneEntity, CBgNpc) whose cached
// box lies outside its frustum: such an entity is neither ticked nor gets its
// box refreshed. Its sync step (0x14265E870) builds that frustum from the GAME
// camera's world-to-clip matrix with FrustumFromMatrix and copies it to
// manager+0x40. The frustum's structure-of-arrays planes (8 lanes, 6 used):
// nx +0x60, ny +0x80, nz +0xA0, d +0xC0, |nx| +0xE0, |ny| +0x100, |nz| +0x120;
// the array-of-planes copy at +0x00..+0x5F is not read by the tick.
inline constexpr PerRemaster<uintptr_t> kFrustumFromMatrixRva{
    {0x026EE940, 0x026ECCB0, 0x02702960}};
// mov rax,rsp; sub rsp,0x118 (the next instruction is RIP-relative).
inline constexpr uint8_t kFrustumFromMatrix501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x48, 0x81, 0xEC, 0x18, 0x01, 0x00, 0x00};
inline constexpr PerRemaster<Signature> kFrustumFromMatrixBytes{
    {sig(kFrustumFromMatrix501Bytes), sig(kFrustumFromMatrix501Bytes),
        sig(kFrustumFromMatrix501Bytes)}};
// The sync step's call of FrustumFromMatrix (call rel32 ending at the return
// address) and the copy loop setup after it: lea rax,[r13+0x40]; mov edx,2.
inline constexpr PerRemaster<uintptr_t> kAsyncAnimTickFrustumReturnRva{
    {0x0265E9E9, 0x0265CF39, 0x02671A69}};
inline constexpr uint8_t kAsyncAnimTickFrustumCall501Bytes[] = {
    0xE8, 0x57, 0xFF, 0x08, 0x00};
inline constexpr uint8_t kAsyncAnimTickFrustumCall501cBytes[] = {
    0xE8, 0x77, 0xFD, 0x08, 0x00};
inline constexpr uint8_t kAsyncAnimTickFrustumCall502Bytes[] = {
    0xE8, 0xF7, 0x0E, 0x09, 0x00};
inline constexpr PerRemaster<Signature> kAsyncAnimTickFrustumCallBytes{
    {sig(kAsyncAnimTickFrustumCall501Bytes), sig(kAsyncAnimTickFrustumCall501cBytes),
        sig(kAsyncAnimTickFrustumCall502Bytes)}};
inline constexpr uint8_t kAsyncAnimTickFrustumCopy501Bytes[] = {
    0x49, 0x8D, 0x45, 0x40, 0xBA, 0x02, 0x00, 0x00, 0x00};
inline constexpr PerRemaster<Signature> kAsyncAnimTickFrustumCopyBytes{
    {sig(kAsyncAnimTickFrustumCopy501Bytes), sig(kAsyncAnimTickFrustumCopy501Bytes),
        sig(kAsyncAnimTickFrustumCopy501Bytes)}};
// The tick's inline plane test, from the nx multiply to the skip: the
// manager+0xA0..+0x160 operands pin the plane layout above, and the box is
// outside when any of the 6 lanes of n.c + d + |n|.e is negative
// (vcmpltps; vmovmskps; test al,0x3F; jne skip).
inline constexpr PerRemaster<uintptr_t> kAsyncAnimTickCullRva{
    {0x0265DA49, 0x0265BF99, 0x02670AC9}};
inline constexpr uint8_t kAsyncAnimTickCull501Bytes[] = {
    0xC5, 0xFC, 0x59, 0x8F, 0xA0, 0x00, 0x00, 0x00, 0xC5, 0xF4, 0x58, 0x9F,
    0x00, 0x01, 0x00, 0x00, 0xC4, 0xE3, 0x7D, 0x04, 0xD5, 0x55, 0xC5, 0xEC,
    0x59, 0x87, 0xC0, 0x00, 0x00, 0x00, 0xC5, 0xE4, 0x58, 0xE0, 0xC4, 0xE3,
    0x7D, 0x04, 0xCD, 0xAA, 0xC5, 0xF4, 0x59, 0x97, 0xE0, 0x00, 0x00, 0x00,
    0xC5, 0xDC, 0x58, 0xEA, 0xC4, 0xE3, 0x7D, 0x04, 0xC6, 0x00, 0xC5, 0xFC,
    0x59, 0x9F, 0x20, 0x01, 0x00, 0x00, 0xC4, 0xE3, 0x7D, 0x04, 0xCE, 0x55,
    0xC5, 0xF4, 0x59, 0x97, 0x40, 0x01, 0x00, 0x00, 0xC4, 0xE3, 0x7D, 0x04,
    0xC6, 0xAA, 0xC5, 0xFC, 0x59, 0x8F, 0x60, 0x01, 0x00, 0x00, 0xC5, 0xE4,
    0x58, 0xE2, 0xC5, 0xDC, 0x58, 0xD1, 0xC5, 0xD4, 0x58, 0xDA, 0xC4, 0xC1,
    0x64, 0xC2, 0xC4, 0x11, 0xC5, 0xFC, 0x50, 0xC0, 0xA8, 0x3F, 0x0F, 0x85,
    0x18, 0x01, 0x00, 0x00};
inline constexpr PerRemaster<Signature> kAsyncAnimTickCullBytes{
    {sig(kAsyncAnimTickCull501Bytes), sig(kAsyncAnimTickCull501Bytes),
        sig(kAsyncAnimTickCull501Bytes)}};

// Code at a fixed site: its RVA and the bytes expected there.
struct CodeSite {
    uintptr_t rva;
    Signature bytes;
};
// Several sites checked together; the first is the hooked function.
struct CodeSites {
    const CodeSite* sites;
    size_t count;
};
template <size_t N>
constexpr CodeSites sites(const CodeSite (&list)[N]) {
    return CodeSites{list, N};
}

// Calls of the 5.02 temporal camera snapshot leaf (see
// kTemporalCameraSnapshot502Bytes); none on builds with a record builder.
inline constexpr CodeSite kTemporalCameraSnapshotCalls502[] = {
    {0x02065CD0, sig(kTemporalCameraSnapshotCall502aBytes)},
    {0x02392462, sig(kTemporalCameraSnapshotCall502bBytes)},
    {0x023925DA, sig(kTemporalCameraSnapshotCall502cBytes)},
    {0x024FBD12, sig(kTemporalCameraSnapshotCall502dBytes)}};
inline constexpr PerRemaster<CodeSites> kTemporalCameraSnapshotCalls{
    {CodeSites{nullptr, 0}, CodeSites{nullptr, 0}, sites(kTemporalCameraSnapshotCalls502)}};

// [FEATURE:REMASTER-VR-DRS 1/6] 5.x only: the engine's own dynamic resolution.
// It keeps every scalable render target in about 57 sizes between the minimum
// (half) and the full output size and picks one per engine render.
// UpdateDrs(mode, fence): mode 0 takes the level from DrsPercentage, 1 is a
// minimum-size render (a setting changed or the history is invalid), 2 and 4
// render at full size and save the level (menus), 3 restores a saved level.
// Its only caller is the frame builder. These bytes end with mode 1's
// mov dword ptr [SavedLevel],-1.
inline constexpr uint8_t kDrsUpdate501Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x20, 0x57, 0x48, 0x81, 0xEC, 0xA0, 0x00, 0x00,
    0x00, 0x8B, 0xDA, 0x44, 0x8B, 0xD9, 0x83, 0xF9, 0x01, 0x75, 0x28, 0x33,
    0xFF, 0xC7, 0x05, 0x31, 0x99, 0x28, 0x03, 0xFF, 0xFF, 0xFF, 0xFF};
inline constexpr uint8_t kDrsUpdate501cBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x20, 0x57, 0x48, 0x81, 0xEC, 0xA0, 0x00, 0x00,
    0x00, 0x8B, 0xDA, 0x44, 0x8B, 0xD9, 0x83, 0xF9, 0x01, 0x75, 0x28, 0x33,
    0xFF, 0xC7, 0x05, 0xB1, 0x7F, 0x28, 0x03, 0xFF, 0xFF, 0xFF, 0xFF};
inline constexpr uint8_t kDrsUpdate502Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x20, 0x57, 0x48, 0x81, 0xEC, 0xA0, 0x00, 0x00,
    0x00, 0x8B, 0xDA, 0x44, 0x8B, 0xD9, 0x83, 0xF9, 0x01, 0x75, 0x28, 0x33,
    0xFF, 0xC7, 0x05, 0xA1, 0x6B, 0x2F, 0x03, 0xFF, 0xFF, 0xFF, 0xFF};
// Code that names the globals (kDrsGlobalReferences lists where). The bytes
// include the RIP displacements, so a matching site proves the address too.
// UpdateDrs: mov eax,[AntiAliasingType]; cmp eax,6.
inline constexpr uint8_t kDrsAaType501Bytes[] = {
    0x8B, 0x05, 0x39, 0x99, 0x28, 0x03, 0x83, 0xF8, 0x06};
inline constexpr uint8_t kDrsAaType501cBytes[] = {
    0x8B, 0x05, 0xB9, 0x7F, 0x28, 0x03, 0x83, 0xF8, 0x06};
inline constexpr uint8_t kDrsAaType502Bytes[] = {
    0x8B, 0x05, 0xA9, 0x6B, 0x2F, 0x03, 0x83, 0xF8, 0x06};
// UpdateDrs: cmp byte ptr [Enable],0; jne; cmp eax,5; jne; mov edx,[MaxHeight].
inline constexpr uint8_t kDrsEnable501Bytes[] = {
    0x80, 0x3D, 0x91, 0x46, 0x2A, 0x03, 0x00, 0x75, 0x7C, 0x83, 0xF8, 0x05,
    0x75, 0x48, 0x8B, 0x15, 0xB4, 0x98, 0x28, 0x03};
inline constexpr uint8_t kDrsEnable501cBytes[] = {
    0x80, 0x3D, 0x11, 0x2D, 0x2A, 0x03, 0x00, 0x75, 0x7C, 0x83, 0xF8, 0x05,
    0x75, 0x48, 0x8B, 0x15, 0x34, 0x7F, 0x28, 0x03};
inline constexpr uint8_t kDrsEnable502Bytes[] = {
    0x80, 0x3D, 0xC9, 0x87, 0x31, 0x03, 0x00, 0x75, 0x7C, 0x83, 0xF8, 0x05,
    0x75, 0x48, 0x8B, 0x15, 0x24, 0x6B, 0x2F, 0x03};
// UpdateDrs: mov ecx,[LevelCount]; level = trunc((count - 1) * percentage);
// SetLevel(level * 100, 0).
inline constexpr uint8_t kDrsLevel501Bytes[] = {
    0x8B, 0x0D, 0xCE, 0x97, 0x28, 0x03, 0x33, 0xD2, 0xFF, 0xC9, 0xC5, 0xF8,
    0x57, 0xC0, 0xC4, 0xE1, 0xFA, 0x2A, 0xC1, 0xC5, 0xFA, 0x59, 0xCA, 0xC4,
    0xE1, 0xFA, 0x2C, 0xC1, 0x6B, 0xC8, 0x64, 0xE8, 0x3C, 0xF6, 0xFF, 0xFF};
inline constexpr uint8_t kDrsLevel501cBytes[] = {
    0x8B, 0x0D, 0x4E, 0x7E, 0x28, 0x03, 0x33, 0xD2, 0xFF, 0xC9, 0xC5, 0xF8,
    0x57, 0xC0, 0xC4, 0xE1, 0xFA, 0x2A, 0xC1, 0xC5, 0xFA, 0x59, 0xCA, 0xC4,
    0xE1, 0xFA, 0x2C, 0xC1, 0x6B, 0xC8, 0x64, 0xE8, 0x3C, 0xF6, 0xFF, 0xFF};
inline constexpr uint8_t kDrsLevel502Bytes[] = {
    0x8B, 0x0D, 0x3E, 0x6A, 0x2F, 0x03, 0x33, 0xD2, 0xFF, 0xC9, 0xC5, 0xF8,
    0x57, 0xC0, 0xC4, 0xE1, 0xFA, 0x2A, 0xC1, 0xC5, 0xFA, 0x59, 0xCA, 0xC4,
    0xE1, 0xFA, 0x2C, 0xC1, 0x6B, 0xC8, 0x64, 0xE8, 0x3C, 0xF6, 0xFF, 0xFF};
// SetLevel: mov r9d,[CurrentLevel]; xor r10b,r10b.
inline constexpr uint8_t kDrsCurrent501Bytes[] = {
    0x44, 0x8B, 0x0D, 0x1C, 0xA1, 0x28, 0x03, 0x45, 0x32, 0xD2};
inline constexpr uint8_t kDrsCurrent501cBytes[] = {
    0x44, 0x8B, 0x0D, 0x9C, 0x87, 0x28, 0x03, 0x45, 0x32, 0xD2};
inline constexpr uint8_t kDrsCurrent502Bytes[] = {
    0x44, 0x8B, 0x0D, 0x8C, 0x73, 0x2F, 0x03, 0x45, 0x32, 0xD2};
// SetLevel: mov eax,[MaxHeight]; lea r8,[RenderHeight]; mov r9d,[MaxWidth];
// lea rdx,[RenderWidth]; mov [rsp+0x20],eax.
inline constexpr uint8_t kDrsSize501Bytes[] = {
    0x8B, 0x05, 0x93, 0xA0, 0x28, 0x03, 0x4C, 0x8D, 0x05, 0x84, 0xA0, 0x28,
    0x03, 0x44, 0x8B, 0x0D, 0x81, 0xA0, 0x28, 0x03, 0x48, 0x8D, 0x15, 0x72,
    0xA0, 0x28, 0x03, 0x89, 0x44, 0x24, 0x20};
inline constexpr uint8_t kDrsSize501cBytes[] = {
    0x8B, 0x05, 0x13, 0x87, 0x28, 0x03, 0x4C, 0x8D, 0x05, 0x04, 0x87, 0x28,
    0x03, 0x44, 0x8B, 0x0D, 0x01, 0x87, 0x28, 0x03, 0x48, 0x8D, 0x15, 0xF2,
    0x86, 0x28, 0x03, 0x89, 0x44, 0x24, 0x20};
inline constexpr uint8_t kDrsSize502Bytes[] = {
    0x8B, 0x05, 0x03, 0x73, 0x2F, 0x03, 0x4C, 0x8D, 0x05, 0xF4, 0x72, 0x2F,
    0x03, 0x44, 0x8B, 0x0D, 0xF1, 0x72, 0x2F, 0x03, 0x48, 0x8D, 0x15, 0xE2,
    0x72, 0x2F, 0x03, 0x89, 0x44, 0x24, 0x20};
// SetLevel: sub eax,[MinWidth]; imul eax,r9d; xor edx,edx; div r10d.
inline constexpr uint8_t kDrsMinWidth501Bytes[] = {
    0x2B, 0x05, 0x4F, 0xA0, 0x28, 0x03, 0x41, 0x0F, 0xAF, 0xC1, 0x33, 0xD2,
    0x41, 0xF7, 0xF2};
inline constexpr uint8_t kDrsMinWidth501cBytes[] = {
    0x2B, 0x05, 0xCF, 0x86, 0x28, 0x03, 0x41, 0x0F, 0xAF, 0xC1, 0x33, 0xD2,
    0x41, 0xF7, 0xF2};
inline constexpr uint8_t kDrsMinWidth502Bytes[] = {
    0x2B, 0x05, 0xBF, 0x72, 0x2F, 0x03, 0x41, 0x0F, 0xAF, 0xC1, 0x33, 0xD2,
    0x41, 0xF7, 0xF2};
// SetLevel: mov eax,[MaxHeight]; sub eax,[MinHeight]; imul eax,r9d.
inline constexpr uint8_t kDrsMinHeight501Bytes[] = {
    0x8B, 0x05, 0x27, 0xA0, 0x28, 0x03, 0x2B, 0x05, 0x29, 0xA0, 0x28, 0x03,
    0x41, 0x0F, 0xAF, 0xC1};
inline constexpr uint8_t kDrsMinHeight501cBytes[] = {
    0x8B, 0x05, 0xA7, 0x86, 0x28, 0x03, 0x2B, 0x05, 0xA9, 0x86, 0x28, 0x03,
    0x41, 0x0F, 0xAF, 0xC1};
inline constexpr uint8_t kDrsMinHeight502Bytes[] = {
    0x8B, 0x05, 0x97, 0x72, 0x2F, 0x03, 0x2B, 0x05, 0x99, 0x72, 0x2F, 0x03,
    0x41, 0x0F, 0xAF, 0xC1};
// Percentage getter: vmovss xmm0,[Percentage]; add rsp,0x28; ret.
inline constexpr uint8_t kDrsPercentage501Bytes[] = {
    0xC5, 0xFA, 0x10, 0x05, 0x8A, 0xEC, 0xEB, 0x02, 0x48, 0x83, 0xC4, 0x28,
    0xC3};
inline constexpr uint8_t kDrsPercentage501cBytes[] = {
    0xC5, 0xFA, 0x10, 0x05, 0x4A, 0xE6, 0xEB, 0x02, 0x48, 0x83, 0xC4, 0x28,
    0xC3};
inline constexpr uint8_t kDrsPercentage502Bytes[] = {
    0xC5, 0xFA, 0x10, 0x05, 0xE2, 0xCD, 0xF2, 0x02, 0x48, 0x83, 0xC4, 0x28,
    0xC3};
// Frame builder: call UpdateDrs; test al,al; je.
inline constexpr uint8_t kDrsCall501Bytes[] = {
    0xE8, 0x71, 0xB0, 0x28, 0x00, 0x84, 0xC0, 0x74, 0x2E};
inline constexpr uint8_t kDrsCall501cBytes[] = {
    0xE8, 0x91, 0xAE, 0x28, 0x00, 0x84, 0xC0, 0x74, 0x2E};
inline constexpr uint8_t kDrsCall502Bytes[] = {
    0xE8, 0x53, 0xFA, 0x28, 0x00, 0x84, 0xC0, 0x74, 0x29};
// Order of the sites below.
enum DrsSite : size_t {
    kDrsSiteAaType, kDrsSiteEnable, kDrsSiteLevel, kDrsSiteCurrent, kDrsSiteSize,
    kDrsSiteMinWidth, kDrsSiteMinHeight, kDrsSitePercentage, kDrsSiteCall, kDrsSiteCount,
};
inline constexpr CodeSite kDrsCode501[] = {
    {0x01EA5AAD, sig(kDrsAaType501Bytes)},
    {0x01EA5B00, sig(kDrsEnable501Bytes)},
    {0x01EA5C00, sig(kDrsLevel501Bytes)},
    {0x01EA528D, sig(kDrsCurrent501Bytes)},
    {0x01EA532F, sig(kDrsSize501Bytes)},
    {0x01EA5377, sig(kDrsMinWidth501Bytes)},
    {0x01EA539B, sig(kDrsMinHeight501Bytes)},
    {0x0228F37E, sig(kDrsPercentage501Bytes)},
    {0x01C1A9EA, sig(kDrsCall501Bytes)},
};
inline constexpr CodeSite kDrsCode501c[] = {
    {0x01EA547D, sig(kDrsAaType501cBytes)},
    {0x01EA54D0, sig(kDrsEnable501cBytes)},
    {0x01EA55D0, sig(kDrsLevel501cBytes)},
    {0x01EA4C5D, sig(kDrsCurrent501cBytes)},
    {0x01EA4CFF, sig(kDrsSize501cBytes)},
    {0x01EA4D47, sig(kDrsMinWidth501cBytes)},
    {0x01EA4D6B, sig(kDrsMinHeight501cBytes)},
    {0x0228DA0E, sig(kDrsPercentage501cBytes)},
    {0x01C1A59A, sig(kDrsCall501cBytes)},
};
inline constexpr CodeSite kDrsCode502[] = {
    {0x01EB2E3D, sig(kDrsAaType502Bytes)},
    {0x01EB2E90, sig(kDrsEnable502Bytes)},
    {0x01EB2F90, sig(kDrsLevel502Bytes)},
    {0x01EB261D, sig(kDrsCurrent502Bytes)},
    {0x01EB26BF, sig(kDrsSize502Bytes)},
    {0x01EB2707, sig(kDrsMinWidth502Bytes)},
    {0x01EB272B, sig(kDrsMinHeight502Bytes)},
    {0x0229B7AE, sig(kDrsPercentage502Bytes)},
    {0x01C23398, sig(kDrsCall502Bytes)},
};
inline constexpr PerRemaster<CodeSites> kDrsCode{
    {sites(kDrsCode501), sites(kDrsCode501c), sites(kDrsCode502)}};
// 5.02 only: after a level change the frame builder invalidates the history of
// a temporal pass: mov rcx,[renderer]; mov rax,[rcx]; call [rax+0x368] (render
// surfaces); or dword ptr [rax+0x398],2. The pass (0x01C3ECE0) clears the bit
// when it ran, so the second eye of a pair would not see it. 5.01 and 5.01c
// set the bit on every render, changed or not: nothing to repeat there.
inline constexpr uint8_t kDrsHistoryReset502Bytes[] = {
    0x48, 0x8B, 0x0D, 0x9E, 0x2F, 0xEB, 0x03, 0x48, 0x8B, 0x01, 0xFF, 0x90,
    0x68, 0x03, 0x00, 0x00, 0x83, 0x88, 0x98, 0x03, 0x00, 0x00, 0x02};
inline constexpr PerRemaster<CodeSite> kDrsHistoryReset{
    {{0, {}}, {0, {}}, {0x01C233B3, sig(kDrsHistoryReset502Bytes)}}};

// [PERF:CPU-MEASUREMENT 2/5] REDengine's job wait (5.01 0x141D53740): spins
// with pause backoff, then SwitchToThread, then sleeps 1 ms, until the job
// counter at (*handle)+0x10 reaches zero. The staged-object wait (5.01
// 0x141BF9770) spins with pause until [obj+0x40] passes the requested stage,
// running the next stage itself when it wins [obj+0x100]; the command-buffer
// state poll (5.01 0x141C69AE0) reads "EXEC"/"REST". Prologues only.
inline constexpr uint8_t kEngineJobWait501Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30};
inline constexpr uint8_t kEngineStageWait501Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30};
inline constexpr uint8_t kEngineCommandPoll501Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x83, 0xEC, 0x20};
inline constexpr PerRemaster<CodeSite> kEngineJobWait{
    {{0x01D53740, sig(kEngineJobWait501Bytes)},
    {0x01D53270, sig(kEngineJobWait501Bytes)},
    {0x01D5F610, sig(kEngineJobWait501Bytes)}}};
inline constexpr PerRemaster<CodeSite> kEngineStageWait{
    {{0x01BF9770, sig(kEngineStageWait501Bytes)},
    {0x01BF92E0, sig(kEngineStageWait501Bytes)},
    {0x01C02050, sig(kEngineStageWait501Bytes)}}};
inline constexpr PerRemaster<CodeSite> kEngineCommandPoll{
    {{0x01C69AE0, sig(kEngineCommandPoll501Bytes)},
    {0x01C69650, sig(kEngineCommandPoll501Bytes)},
    {0x01C74010, sig(kEngineCommandPoll501Bytes)}}};

// [FEATURE:REMASTER-SHADOW-PAIR-REUSE] Code the sun-shadow pair reuse depends
// on (layout described at kShadowCollectorFrameOffset in dxgi_proxy.cpp).
// Fit and cull (collector): the prologue through lea rbx,[rcx+0x100] (the
// set); after the fit, set+0 = collector, the frame+0xF5E4 and set+0x8 count
// tests and the copy of the caster frusta to [collector+0x4EE8]+0x1C0 with the
// count at +0x6C0. The fit (5.01 0x141CD7500) toggles the parity byte
// set+0x4CA0.
inline constexpr uint8_t kShadowFitPrologue501Bytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89,
    0x7C, 0x24, 0x18, 0x4C, 0x89, 0x74, 0x24, 0x20, 0x55, 0x48, 0x81, 0xEC,
    0x60, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x6C, 0x24, 0x40, 0x48, 0x83, 0xE5,
    0xE0, 0x48, 0x8B, 0x51, 0x10, 0x48, 0x8D, 0x99, 0x00, 0x01, 0x00, 0x00};
inline constexpr uint8_t kShadowFitStore501Bytes[] = {
    0x48, 0x89, 0x3B, 0x48, 0x8B, 0x47, 0x10, 0x44, 0x38, 0xB0, 0xE4, 0xF5,
    0x00, 0x00, 0x0F, 0x84, 0x26, 0x02, 0x00, 0x00, 0x0F, 0xB7, 0x87, 0x08,
    0x01, 0x00, 0x00, 0x66, 0x85, 0xC0, 0x0F, 0x84, 0x16, 0x02, 0x00, 0x00,
    0x4C, 0x8B, 0x8F, 0xE8, 0x4E, 0x00, 0x00, 0x4D, 0x85, 0xC9, 0x0F, 0x84,
    0xD2, 0x00, 0x00, 0x00, 0x41, 0x89, 0x81, 0xC0, 0x06, 0x00, 0x00};
inline constexpr uint8_t kShadowFitStore501cBytes[] = {
    0x48, 0x89, 0x3B, 0x48, 0x8B, 0x47, 0x10, 0x44, 0x38, 0xB0, 0xE4, 0xF5,
    0x00, 0x00, 0x0F, 0x84, 0x22, 0x02, 0x00, 0x00, 0x0F, 0xB7, 0x87, 0x08,
    0x01, 0x00, 0x00, 0x66, 0x85, 0xC0, 0x0F, 0x84, 0x12, 0x02, 0x00, 0x00,
    0x4C, 0x8B, 0x8F, 0xE8, 0x4E, 0x00, 0x00, 0x4D, 0x85, 0xC9, 0x0F, 0x84,
    0xD2, 0x00, 0x00, 0x00, 0x41, 0x89, 0x81, 0xC0, 0x06, 0x00, 0x00};
// 5.02: frame+0xF874 and [collector+0x54E8] (the set count and the frusta
// copy are unchanged), parity byte set+0x52A0.
inline constexpr uint8_t kShadowFitStore502Bytes[] = {
    0x48, 0x89, 0x3B, 0x48, 0x8B, 0x47, 0x10, 0x44, 0x38, 0xB0, 0x74, 0xF8,
    0x00, 0x00, 0x0F, 0x84, 0x22, 0x02, 0x00, 0x00, 0x0F, 0xB7, 0x87, 0x08,
    0x01, 0x00, 0x00, 0x66, 0x85, 0xC0, 0x0F, 0x84, 0x12, 0x02, 0x00, 0x00,
    0x4C, 0x8B, 0x8F, 0xE8, 0x54, 0x00, 0x00, 0x4D, 0x85, 0xC9, 0x0F, 0x84,
    0xD2, 0x00, 0x00, 0x00, 0x41, 0x89, 0x81, 0xC0, 0x06, 0x00, 0x00};
inline constexpr uint8_t kShadowFitFrusta501Bytes[] = {
    0x49, 0x8D, 0x81, 0xC0, 0x01, 0x00, 0x00};
inline constexpr uint8_t kShadowFitParity501Bytes[] = {
    0x41, 0x2A, 0x87, 0xA0, 0x4C, 0x00, 0x00};
inline constexpr uint8_t kShadowFitParity502Bytes[] = {
    0x41, 0x2A, 0x87, 0xA0, 0x52, 0x00, 0x00};
inline constexpr CodeSite kShadowFitCode501[] = {
    {0x01BF39B0, sig(kShadowFitPrologue501Bytes)},
    {0x01BF3A74, sig(kShadowFitStore501Bytes)},
    {0x01BF3AC0, sig(kShadowFitFrusta501Bytes)},
    {0x01CD8531, sig(kShadowFitParity501Bytes)},
};
inline constexpr CodeSite kShadowFitCode501c[] = {
    {0x01BF3540, sig(kShadowFitPrologue501Bytes)},
    {0x01BF3604, sig(kShadowFitStore501cBytes)},
    {0x01BF3650, sig(kShadowFitFrusta501Bytes)},
    {0x01CD8021, sig(kShadowFitParity501Bytes)},
};
inline constexpr CodeSite kShadowFitCode502[] = {
    {0x01BFC2B0, sig(kShadowFitPrologue501Bytes)},
    {0x01BFC374, sig(kShadowFitStore502Bytes)},
    {0x01BFC3C0, sig(kShadowFitFrusta501Bytes)},
    {0x01CE2481, sig(kShadowFitParity502Bytes)},
};
// Cascade depth passes (renderer, frame, set, smap): the prologue; the loads
// of frame+0xF5E4 and the set count; and their early exit, which jumps
// straight to the epilogue (nothing recorded: no clear, no barrier, no draw).
inline constexpr uint8_t kShadowRenderPrologue501Bytes[] = {
    0x4C, 0x89, 0x4C, 0x24, 0x20, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89,
    0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x53, 0x56, 0x57,
    0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xAC, 0x24,
    0x08, 0xF2, 0xFF, 0xFF};
inline constexpr uint8_t kShadowRenderLoads501Bytes[] = {
    0x0F, 0xB6, 0xB2, 0xE4, 0xF5, 0x00, 0x00, 0x4D, 0x8B, 0xF8, 0x41, 0x0F,
    0xB7, 0x78, 0x08};
inline constexpr uint8_t kShadowRenderEarlyExit501Bytes[] = {
    0x40, 0x84, 0xF6, 0x0F, 0x84, 0x90, 0x0A, 0x00, 0x00, 0x66, 0x85, 0xFF,
    0x0F, 0x84, 0x87, 0x0A, 0x00, 0x00};
inline constexpr uint8_t kShadowRenderEpilogue501Bytes[] = {
    0x48, 0x81, 0xC4, 0xF8, 0x0E, 0x00, 0x00, 0x41, 0x5F, 0x41, 0x5E, 0x41,
    0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5B, 0x5D, 0xC3};
// 5.02: a 0x100 bytes larger frame and frame+0xF874.
inline constexpr uint8_t kShadowRenderPrologue502Bytes[] = {
    0x4C, 0x89, 0x4C, 0x24, 0x20, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89,
    0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x53, 0x56, 0x57,
    0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xAC, 0x24,
    0x08, 0xF1, 0xFF, 0xFF};
inline constexpr uint8_t kShadowRenderLoads502Bytes[] = {
    0x0F, 0xB6, 0xB2, 0x74, 0xF8, 0x00, 0x00, 0x4D, 0x8B, 0xF8, 0x41, 0x0F,
    0xB7, 0x78, 0x08};
inline constexpr uint8_t kShadowRenderEarlyExit502Bytes[] = {
    0x40, 0x84, 0xF6, 0x0F, 0x84, 0xED, 0x0A, 0x00, 0x00, 0x66, 0x85, 0xFF,
    0x0F, 0x84, 0xE4, 0x0A, 0x00, 0x00};
inline constexpr uint8_t kShadowRenderEpilogue502Bytes[] = {
    0x48, 0x81, 0xC4, 0xF8, 0x0F, 0x00, 0x00, 0x41, 0x5F, 0x41, 0x5E, 0x41,
    0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5B, 0x5D, 0xC3};
inline constexpr CodeSite kShadowRenderCode501[] = {
    {0x01D1EBF0, sig(kShadowRenderPrologue501Bytes)},
    {0x01D1EC29, sig(kShadowRenderLoads501Bytes)},
    {0x01D1ECC2, sig(kShadowRenderEarlyExit501Bytes)},
    {0x01D1F75B, sig(kShadowRenderEpilogue501Bytes)},
};
inline constexpr CodeSite kShadowRenderCode501c[] = {
    {0x01D1E6A0, sig(kShadowRenderPrologue501Bytes)},
    {0x01D1E6D9, sig(kShadowRenderLoads501Bytes)},
    {0x01D1E772, sig(kShadowRenderEarlyExit501Bytes)},
    {0x01D1F20B, sig(kShadowRenderEpilogue501Bytes)},
};
inline constexpr CodeSite kShadowRenderCode502[] = {
    {0x01D29EE0, sig(kShadowRenderPrologue502Bytes)},
    {0x01D29F19, sig(kShadowRenderLoads502Bytes)},
    {0x01D29FB2, sig(kShadowRenderEarlyExit502Bytes)},
    {0x01D2AAA8, sig(kShadowRenderEpilogue502Bytes)},
};
// End-of-render cleanup (5.01 0x141BF7F10, collector), called by the frame
// builder (5.01 0x141C1BD29) after the recording step (5.01 0x141C1BCD1) on
// every render. It joins the render's SpeedTree shadow job ([collector+8]
// scene, [scene+0x188] SpeedTree), so a skipped depth pass needs no join of
// its own, and it zeroes set+0 and the set count, which a skipped fit writes
// back. Not hooked: the first entry is not a function.
inline constexpr uint8_t kShadowCleanupSpeedTreeJoin501Bytes[] = {
    0x48, 0x8B, 0x7B, 0x08, 0x48, 0x85, 0xFF, 0x74, 0x34, 0x48, 0x8B, 0xBF,
    0x88, 0x01, 0x00, 0x00, 0x48, 0x85, 0xFF, 0x74, 0x28, 0x48, 0x8B, 0xCF,
    0xE8, 0xF0, 0x56, 0x0F, 0x00};
inline constexpr uint8_t kShadowCleanupSpeedTreeJoin501cBytes[] = {
    0x48, 0x8B, 0x7B, 0x08, 0x48, 0x85, 0xFF, 0x74, 0x34, 0x48, 0x8B, 0xBF,
    0x88, 0x01, 0x00, 0x00, 0x48, 0x85, 0xFF, 0x74, 0x28, 0x48, 0x8B, 0xCF,
    0xE8, 0x90, 0x56, 0x0F, 0x00};
inline constexpr uint8_t kShadowCleanupSetHeader501Bytes[] = {
    0x33, 0xF6, 0xC6, 0x83, 0xC2, 0x4D, 0x00, 0x00, 0x00, 0x48, 0x89, 0xB3,
    0x00, 0x01, 0x00, 0x00, 0xBF, 0xFF, 0xFF, 0xFF, 0xFF, 0x66, 0x89, 0xB3,
    0x08, 0x01, 0x00, 0x00};
inline constexpr uint8_t kShadowFrameBuilderRecord501Bytes[] = {
    0xE8, 0xCA, 0x69, 0x11, 0x00};
inline constexpr uint8_t kShadowFrameBuilderRecord501cBytes[] = {
    0xE8, 0x1A, 0x69, 0x11, 0x00};
inline constexpr uint8_t kShadowFrameBuilderCleanup501Bytes[] = {
    0x48, 0x8D, 0x8E, 0x40, 0x07, 0x00, 0x00, 0xE8, 0xE2, 0xC1, 0xFD, 0xFF};
inline constexpr uint8_t kShadowFrameBuilderCleanup501cBytes[] = {
    0x48, 0x8D, 0x8E, 0x40, 0x07, 0x00, 0x00, 0xE8, 0xA2, 0xC1, 0xFD, 0xFF};
// 5.02: the set header byte at +0x53C2 (four entries 0x180 larger) and the
// cleanup's collector at frame builder rsi+0x760.
inline constexpr uint8_t kShadowCleanupSpeedTreeJoin502Bytes[] = {
    0x48, 0x8B, 0x7B, 0x08, 0x48, 0x85, 0xFF, 0x74, 0x34, 0x48, 0x8B, 0xBF,
    0x88, 0x01, 0x00, 0x00, 0x48, 0x85, 0xFF, 0x74, 0x28, 0x48, 0x8B, 0xCF,
    0xE8, 0xD0, 0x6B, 0x0F, 0x00};
inline constexpr uint8_t kShadowCleanupSetHeader502Bytes[] = {
    0x33, 0xF6, 0xC6, 0x83, 0xC2, 0x53, 0x00, 0x00, 0x00, 0x48, 0x89, 0xB3,
    0x00, 0x01, 0x00, 0x00, 0xBF, 0xFF, 0xFF, 0xFF, 0xFF, 0x66, 0x89, 0xB3,
    0x08, 0x01, 0x00, 0x00};
inline constexpr uint8_t kShadowFrameBuilderRecord502Bytes[] = {
    0xE8, 0x2B, 0x9D, 0x11, 0x00};
inline constexpr uint8_t kShadowFrameBuilderCleanup502Bytes[] = {
    0x48, 0x8D, 0x8E, 0x60, 0x07, 0x00, 0x00, 0xE8, 0xF3, 0xBF, 0xFD, 0xFF};
inline constexpr CodeSite kShadowCleanupCode501[] = {
    {0x01BF7F63, sig(kShadowCleanupSpeedTreeJoin501Bytes)},
    {0x01BF7FB1, sig(kShadowCleanupSetHeader501Bytes)},
    {0x01C1BCD1, sig(kShadowFrameBuilderRecord501Bytes)},
    {0x01C1BD22, sig(kShadowFrameBuilderCleanup501Bytes)},
};
inline constexpr CodeSite kShadowCleanupCode501c[] = {
    {0x01BF7AD3, sig(kShadowCleanupSpeedTreeJoin501cBytes)},
    {0x01BF7B21, sig(kShadowCleanupSetHeader501Bytes)},
    {0x01C1B881, sig(kShadowFrameBuilderRecord501cBytes)},
    {0x01C1B8D2, sig(kShadowFrameBuilderCleanup501cBytes)},
};
inline constexpr CodeSite kShadowCleanupCode502[] = {
    {0x01C00843, sig(kShadowCleanupSpeedTreeJoin502Bytes)},
    {0x01C00891, sig(kShadowCleanupSetHeader502Bytes)},
    {0x01C247A0, sig(kShadowFrameBuilderRecord502Bytes)},
    {0x01C247F1, sig(kShadowFrameBuilderCleanup502Bytes)},
};
// Timers only: SpeedTree cascade views (speedtree, collector) and the
// RenderShadows stage (renderer, collector) around the depth passes.
inline constexpr uint8_t kSpeedTreeShadowViewsPrologue501Bytes[] = {
    0x40, 0x55, 0x53, 0x41, 0x55, 0x41, 0x56, 0x48, 0x8D, 0x6C, 0x24, 0x88,
    0x48, 0x81, 0xEC, 0x78, 0x01, 0x00, 0x00, 0x83, 0xB9, 0xE0, 0x39, 0x00};
inline constexpr uint8_t kRenderShadowsPrologue501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x41, 0x55, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x68, 0x4C,
    0x8B, 0x7A, 0x10, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x68, 0x18, 0x48};
inline constexpr CodeSite kSpeedTreeShadowViewsCode501[] = {
    {0x01CEBC30, sig(kSpeedTreeShadowViewsPrologue501Bytes)},
};
inline constexpr CodeSite kSpeedTreeShadowViewsCode501c[] = {
    {0x01CEB740, sig(kSpeedTreeShadowViewsPrologue501Bytes)},
};
inline constexpr CodeSite kSpeedTreeShadowViewsCode502[] = {
    {0x01CF59F0, sig(kSpeedTreeShadowViewsPrologue501Bytes)},
};
inline constexpr CodeSite kRenderShadowsCode501[] = {
    {0x01C34E90, sig(kRenderShadowsPrologue501Bytes)},
};
inline constexpr CodeSite kRenderShadowsCode501c[] = {
    {0x01C349F0, sig(kRenderShadowsPrologue501Bytes)},
};
inline constexpr CodeSite kRenderShadowsCode502[] = {
    {0x01C3E140, sig(kRenderShadowsPrologue501Bytes)},
};
inline constexpr PerRemaster<CodeSites> kShadowFitCode{
    {sites(kShadowFitCode501), sites(kShadowFitCode501c), sites(kShadowFitCode502)}};
inline constexpr PerRemaster<CodeSites> kShadowRenderCode{
    {sites(kShadowRenderCode501), sites(kShadowRenderCode501c), sites(kShadowRenderCode502)}};
inline constexpr PerRemaster<CodeSites> kShadowCleanupCode{
    {sites(kShadowCleanupCode501), sites(kShadowCleanupCode501c), sites(kShadowCleanupCode502)}};
inline constexpr PerRemaster<CodeSites> kSpeedTreeShadowViewsCode{
    {sites(kSpeedTreeShadowViewsCode501), sites(kSpeedTreeShadowViewsCode501c),
        sites(kSpeedTreeShadowViewsCode502)}};
inline constexpr PerRemaster<CodeSites> kRenderShadowsCode{
    {sites(kRenderShadowsCode501), sites(kRenderShadowsCode501c), sites(kRenderShadowsCode502)}};

// [FIX:REMASTER-PAIR-PREVIOUS] Collector init (from kaarele's
// [FEATURE:REMASTER-LOCAL-LIGHTS 2/2]): assigns the render's frame index
// (+0xB0): mov eax,[scene+0x1B8]; mov [collector+0xB0],eax at the second site.
// The three transform writers copy localToWorld (+0x40) to the previous
// transform (+0x80) and mark it valid for the next render (+0xC0 = +0xEC + 1).
inline constexpr uint8_t kCollectorInit501Bytes[] = {
    0x48, 0x8B, 0xC4, 0x4C, 0x89, 0x48, 0x20, 0x55, 0x48, 0x81, 0xEC, 0x90,
    0x00, 0x00, 0x00, 0x48, 0x89, 0x70, 0x10, 0x49, 0x8B, 0xE8, 0x48, 0x89};
inline constexpr uint8_t kCollectorFrameIndex501Bytes[] = {
    0x8B, 0x85, 0xB8, 0x01, 0x00, 0x00, 0x41, 0x89, 0x86, 0xB0, 0x00, 0x00, 0x00};
inline constexpr uint8_t kProxyRelinkTransform501Bytes[] = {
    0x8B, 0x81, 0xEC, 0x00, 0x00, 0x00, 0xFF, 0xC0, 0x89, 0x81, 0xC0, 0x00,
    0x00, 0x00, 0x8B, 0x41, 0x40, 0x89, 0x81, 0x80, 0x00, 0x00, 0x00};
inline constexpr uint8_t kProxyUpdateTransform501Bytes[] = {
    0x48, 0x83, 0xEC, 0x58, 0x8B, 0x81, 0xEC, 0x00, 0x00, 0x00, 0xFF, 0xC0,
    0x89, 0x81, 0xC0, 0x00, 0x00, 0x00, 0x8B, 0x41, 0x40, 0x89, 0x81, 0x80,
    0x00, 0x00, 0x00};
inline constexpr uint8_t kDecalUpdateTransform501Bytes[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x50, 0x8B, 0x81, 0xEC, 0x00, 0x00, 0x00,
    0x48, 0x8B, 0xD9, 0xFF, 0xC0, 0x89, 0x81, 0xC0, 0x00, 0x00, 0x00, 0x8B,
    0x41, 0x40, 0x89, 0x81, 0x80, 0x00};
inline constexpr PerRemaster<CodeSite> kCollectorInit{
    {{0x01BF84D0, sig(kCollectorInit501Bytes)},
    {0x01BF8040, sig(kCollectorInit501Bytes)},
    {0x01C00DB0, sig(kCollectorInit501Bytes)}}};
inline constexpr PerRemaster<CodeSite> kCollectorFrameIndex{
    {{0x01BF85B6, sig(kCollectorFrameIndex501Bytes)},
    {0x01BF8126, sig(kCollectorFrameIndex501Bytes)},
    {0x01C00E9D, sig(kCollectorFrameIndex501Bytes)}}};
inline constexpr PerRemaster<CodeSite> kProxyRelinkTransform{
    {{0x01D46670, sig(kProxyRelinkTransform501Bytes)},
    {0x01D461B0, sig(kProxyRelinkTransform501Bytes)},
    {0x01D524F0, sig(kProxyRelinkTransform501Bytes)}}};
inline constexpr PerRemaster<CodeSite> kProxyUpdateTransform{
    {{0x01D46AA0, sig(kProxyUpdateTransform501Bytes)},
    {0x01D465E0, sig(kProxyUpdateTransform501Bytes)},
    {0x01D52920, sig(kProxyUpdateTransform501Bytes)}}};
inline constexpr PerRemaster<CodeSite> kDecalUpdateTransform{
    {{0x01CF5A10, sig(kDecalUpdateTransform501Bytes)},
    {0x01CF5510, sig(kDecalUpdateTransform501Bytes)},
    {0x01CFF7D0, sig(kDecalUpdateTransform501Bytes)}}};

// [FEATURE:REMASTER-SL-WINE-GATE] Streamline gate: call [GetProcAddress];
// test rax,rax; jne +0x42 (the two bytes the bypass replaces, at +9);
// cmp [rip+..],r13. 5.02 has no such gate: its Streamline setup (0x01B7ADF0)
// creates the Streamline object without a Wine test. The cached Wine test it
// added (0x02811AA0) is read where a setting is compared with 12 or 13
// (presumably the Steam Deck presets), not in front of Streamline. Nothing to
// bypass there; DLSS under Proton on 5.02 is still untested.
inline constexpr uint8_t kStreamlineWineGate501Bytes[] = {
    0xFF, 0x15, 0x68, 0x3F, 0xE1, 0x00, 0x48, 0x85, 0xC0,
    0x75, 0x42, 0x4C, 0x39, 0x2D, 0x74, 0xF5, 0xCD, 0x03};
inline constexpr uint8_t kStreamlineWineGate501cBytes[] = {
    0xFF, 0x15, 0xB8, 0x22, 0xE1, 0x00, 0x48, 0x85, 0xC0, 0x75, 0x42, 0x4C,
    0x39, 0x35, 0xE4, 0xD9, 0xCD, 0x03};
inline constexpr PerRemaster<CodeSite> kStreamlineWineGate{
    {{0x01B788C2, sig(kStreamlineWineGate501Bytes)},
    {0x01B78452, sig(kStreamlineWineGate501cBytes)},
    {0, Signature{}}}};
inline constexpr size_t kStreamlineWineGateJumpOffset = 9;

constexpr bool site_matches(const uint8_t* module, CodeSite site) {
    if (module == nullptr || site.rva == 0 || site.bytes.size == 0) {
        return false;
    }
    for (size_t i = 0; i < site.bytes.size; ++i) {
        if (module[site.rva + i] != site.bytes.bytes[i]) {
            return false;
        }
    }
    return true;
}

constexpr bool sites_match(const uint8_t* module, CodeSites list) {
    if (list.count == 0) {
        return false;
    }
    for (size_t i = 0; i < list.count; ++i) {
        if (!site_matches(module, list.sites[i])) {
            return false;
        }
    }
    return true;
}

inline constexpr Entry kEntries[] = {
    {"IsAnyMenu", 0x01F3C5C0, {{0x01DF41A0, 0x01DF3C20, 0x01E00690}},
        {{sig(kIsAnyMenuBytes), sig(kIsAnyMenuBytes), sig(kIsAnyMenuBytes)}}},
    {"IsLoadingScreenVideoPlaying", 0x0154EED0, {{0x0227A0F0, 0x022787D0, 0x02285B90}},
        {{sig(kIsLoadingScreenVideoPlayingBytes), sig(kIsLoadingScreenVideoPlayingBytes),
            sig(kIsLoadingScreenVideoPlayingBytes)}}},
    {"Actor.IsInGameplayScene", 0x01C4CD70, {{0x0210B410, 0x0210A4F0, 0x0211A190}},
        {{sig(kActorIsInGameplaySceneBytes), sig(kActorIsInGameplaySceneBytes),
            sig(kActorIsInGameplaySceneBytes)}}},
    {"Actor.IsInNonGameplayCutscene", 0x01C4CD90, {{0x0210B430, 0x0210A510, 0x0211A1B0}},
        {{sig(kActorIsInNonGameplayCutsceneBytes), sig(kActorIsInNonGameplayCutsceneBytes),
            sig(kActorIsInNonGameplayCutsceneBytes)}}},
    {"Game.IsPlayingNonGameplayScene", 0x01549800, {{0x022753C0, 0x02273B00, 0x02280E90}},
        {{sig(kGameIsPlayingNonGameplaySceneBytes), sig(kGameIsPlayingNonGameplaySceneBytes),
            sig(kGameIsPlayingNonGameplaySceneBytes)}}},
    {"FrameDataFactory", 0x016214C0, {{0x022C0820, 0x022BEEE0, 0x022C9120}},
        {{sig(kFrameDataFactory501Bytes), sig(kFrameDataFactory501Bytes),
            sig(kFrameDataFactory502Bytes)}}},
    {"SceneEnqueue", 0x01621FC0, {{0x022BE990, 0x022BD050, 0x022C7210}},
        {{sig(kSceneEnqueue501Bytes), sig(kSceneEnqueue501cBytes), sig(kSceneEnqueue502Bytes)}}},
    {"CameraDirector.GetTopmostCameraObject", 0x0161B9C0, {{0x023825D0, 0x02380EE0, 0x02390120}},
        {{sig(kTopmostCameraObject501Bytes), sig(kTopmostCameraObject501Bytes),
            sig(kTopmostCameraObject501Bytes)}}},
    {"ViewRebuild", 0x015FE550, {{0x02293240, 0x022918D0, 0x022DA0E0}},
        {{sig(kViewRebuild501Bytes), sig(kViewRebuild501Bytes), sig(kViewRebuild502Bytes)}}},
    {"GameplayEntry", 0x01D00260, {{0x01D0C570, 0x01D0C040, 0x01D177E0}},
        {{sig(kGameplayEntry501Bytes), sig(kGameplayEntry501cBytes), sig(kGameplayEntry502Bytes)}}},
    {"RenderSceneSetup", 0x01553070, {{0x0227D1F0, 0x0227B8D0, 0x02288DA0}},
        {{sig(kRenderSceneSetup501Bytes), sig(kRenderSceneSetup501Bytes),
            sig(kRenderSceneSetup502Bytes)}}},
    {"FrameBuilder", 0x01D86400, {{0x01C1A210, 0x01C19DC0, 0x01C22AD0}},
        {{sig(kFrameBuilder501Bytes), sig(kFrameBuilder501Bytes), sig(kFrameBuilder501Bytes)}}},
    {"CustomCamera.EnableManualControl", 0x01F580E0, {{0x01E0D800, 0x01E0D220, 0x01E1A640}},
        {{sig(kCameraEnableManualControl501Bytes), sig(kCameraEnableManualControl501cBytes),
            sig(kCameraEnableManualControl502Bytes)}}},
    {"CameraDirector.GetCameraDirection", 0x0161BBC0, {{0x023826F0, 0x02381000, 0x02390240}},
        {{sig(kCameraDirection501Bytes), sig(kCameraDirection501Bytes),
            sig(kCameraDirection502Bytes)}}},
    {"ViewportResolution", 0x01563DC0, {{0x0228F3B0, 0x0228DA40, 0x0229B7E0}},
        {{sig(kViewportResolution501Bytes), sig(kViewportResolution501Bytes),
            sig(kViewportResolution501Bytes)}}},
    {"CameraLightPlacement", 0x00718310, {{0x0035B500, 0x0035C700, 0x0035B240}},
        {{sig(kCameraLightPlacement501Bytes), sig(kCameraLightPlacement501Bytes),
            sig(kCameraLightPlacement501Bytes)}}},
    {"RenderFenceWait", 0, {{0x01CABDE0, 0x01CAB840, 0x01CB5BF0}},
        {{sig(kRenderFenceWait501Bytes), sig(kRenderFenceWait501Bytes),
            sig(kRenderFenceWait501Bytes)}}},
    {"ParallelRenderCommands.FlushCommands", 0, {{0x01C1CA10, 0x01C1C5C0, 0x01C255A0}},
        {{sig(kParallelFlushCommands501Bytes), sig(kParallelFlushCommands501Bytes),
            sig(kParallelFlushCommands501Bytes)}}},
    {"DlssConstantsBuilder", 0x01CFE280, {{0x01B80230, 0x01B7FD80, 0x01B82940}},
        {{sig(kDlssConstantsBuilder501Bytes), sig(kDlssConstantsBuilder501cBytes),
            sig(kDlssConstantsBuilder502Bytes)}}},
    {"DlssInputPrepare", 0x01CFD760, {{0x01B7F550, 0x01B7F0A0, 0x01B81C60}},
        {{sig(kDlssInputPrepare501Bytes), sig(kDlssInputPrepare501Bytes),
            sig(kDlssInputPrepare501Bytes)}}},
    {"DlssSrApply", 0x01CFCF20, {{0x01B7E720, 0x01B7E270, 0x01B80E40}},
        {{sig(kDlssSrApply501Bytes), sig(kDlssSrApply501Bytes), sig(kDlssSrApply501Bytes)}}},
    // 5.02: the snapshot leaf (Value::TemporalCameraRecordSource 2).
    {"TemporalCameraBuild", 0x015FE010, {{0x02291600, 0x0228FC90, 0x022D8610}},
        {{sig(kTemporalCameraBuild501Bytes), sig(kTemporalCameraBuild501Bytes),
            sig(kTemporalCameraSnapshot502Bytes)}}},
    {"DlssMipBias", 0, {{0x01C1D180, 0x01C1CD30, 0x01C25CE0}},
        {{sig(kDlssMipBias501Bytes), sig(kDlssMipBias501Bytes), sig(kDlssMipBias502Bytes)}}},
    {"FsrUpscaleDispatch", 0, {{0x01C665B0, 0x01C66100, 0x01C70B60}},
        {{sig(kFsrUpscaleDispatch501Bytes), sig(kFsrUpscaleDispatch501Bytes),
            sig(kFsrUpscaleDispatch502Bytes)}}},
    {"FrustumAabbTest", 0x0031E050, {{0x0099B2B0, 0x0099B860, 0x0099C520}},
        {{sig(kFrustumAabbTest501Bytes), sig(kFrustumAabbTest501Bytes),
            sig(kFrustumAabbTest501Bytes)}}},
    {"GuiFillRect", 0, {{0x01C99780, 0x01C991E0, 0x01CA3410}},
        {{sig(kGuiFillRect501Bytes), sig(kGuiFillRect501Bytes), sig(kGuiFillRect501Bytes)}}},
    {"Actor.GetHeadBoneIndex", 0x01C4B550, {{0x0210A1F0, 0x02109300, 0x02118FA0}},
        {{sig(kActorGetHeadBoneIndexBytes), sig(kActorGetHeadBoneIndexBytes),
            sig(kActorGetHeadBoneIndexBytes)}}},
    {"Entity.GetBoneWorldMatrix", 0x0152E600, {{0x02259FC0, 0x02258730, 0x02265900}},
        {{sig(kEntityGetBoneWorldMatrix501Bytes), sig(kEntityGetBoneWorldMatrix501Bytes),
            sig(kEntityGetBoneWorldMatrix501Bytes)}}},
    {"TransformToEuler", 0x002C9C30, {{0x003B2540, 0x003B36C0, 0x003B2680}},
        {{sig(kTransformToEuler501Bytes), sig(kTransformToEuler501Bytes),
            sig(kTransformToEuler501Bytes)}}},
    {"UpdateDrs", 0, {{0x01EA5A60, 0x01EA5430, 0x01EB2DF0}},
        {{sig(kDrsUpdate501Bytes), sig(kDrsUpdate501cBytes), sig(kDrsUpdate502Bytes)}}},
};
static_assert(sizeof(kEntries) / sizeof(kEntries[0]) ==
    static_cast<size_t>(Function::Count));

constexpr const Entry& entry(Function function) {
    return kEntries[static_cast<size_t>(function)];
}

// Build-dependent data addresses and object layout values (0 = unknown).
enum class Value : size_t {
    RenderSchedulerGlobal,      // RVA of the render scheduler pointer (flags at +0x3C)
    RenderContextSharedOffset,  // render context field passed on by the scene enqueue
    ViewCentreIndex,            // view-array float index of centre offset x, y and viewport w, h
    CustomCameraVtable,         // RVA of the CCustomCamera vtable at subobject +0x170
    ViewFactoryReturn,          // return address of the view rebuild call in the factory
    ViewCopyRebuildReturn,      // return address of the view rebuild call in the copy wrapper
    SceneDescriptorBytes,       // bytes of the stack scene descriptor copied for the second eye
    SceneDescriptorMinimumBytes,  // copy fails below this many readable bytes
    GameplayFrameBuilderReturn,   // return address of the frame-builder call in the gameplay entry
    // Frame data built by the factory: two views (core at +0x20 and the
    // secondary offset, stride 0x510 on 4.04 and 0x5E0 on 5.01), each with a
    // centre offset x, y and extent w, h block, then the input extent.
    FrameSecondaryViewOffset,     // secondary view core (primary core is +0x20)
    FramePrimaryCentreOffset,     // primary centre x, y; extent w, h follows at +8
    FrameSecondaryCentreOffset,   // secondary centre x, y; extent w, h follows at +8
    FrameInputExtentOffset,       // render input width, height
    FrameCameraTransformOffset,   // camera transform (row 3 = position); diagnostics only
    CustomCameraManualControlOffset,  // CCustomCamera manual-control flag byte
    RenderSceneFactoryReturn,     // return address of the frame-factory call in RenderSceneSetup
    RenderSceneFenceWaitReturn,   // return address of RenderSceneSetup's per-tick fence wait
    RenderSceneFenceOffset,       // RenderSceneSetup's this: its CRenderFence pointer
    ParallelStagedCountOffset,    // FlushCommands' this: entry count of staged bucket 0
    ParallelBucketStride,         // bytes from one bucket of a list to the next
    ParallelBucketCount,          // buckets per list (hashed by proxy address)
    TemporalCameraRecordOffset,   // bytes from a view to its previous-frame camera record
    TemporalCameraRecordBytes,    // size of that record
    TemporalCameraRecordSource,   // TemporalCameraBuild: 1 builds from camera inputs, 2 copies a rebuilt view
    DlssStateViewport,            // DLSS state: Streamline viewport id (u32)
    DlssStateConstantsFrame,      // DLSS state: frame index last given constants
    DlssStateApplyFrame,          // DLSS state: render counter of the last SR apply
    DlssStatePrepareFrame,        // DLSS state: render counter of the last input prepare
    DlssStateResetFlag,           // DLSS state: this frame's constants request a history reset
    DlssFrameRayReconstructionFlag,  // frame_data: Ray Reconstruction path active
    DlssFrameDataFromFrame,       // frame_data = frame + this
    FsrStateContext,              // FSR state: the game's upscale ffxContext
    FsrStateResetFlag,            // FSR state: byte requesting a history reset for the next dispatch
    FsrBuiltinBranch,             // RVA of the upscale dispatch's call into the built-in FSR 2
    Fsr2BuiltinDispatch,          // RVA of the built-in FSR 2 dispatch (object, frame_data, surfaces, ...)
    Fsr2DispatchResetSite,        // RVA: its reset-byte read and clear
    Fsr2DispatchParitySite,       // RVA: its ping-pong parity and LockStatus table read
    Fsr2DispatchUpscaledSite,     // RVA: its InternalUpscaled table read
    Fsr2DispatchLumaSite,         // RVA: its LumaHistory table read
    Fsr2DispatchFrameIndexSite,   // RVA: its frame-index reset / increment
    Fsr2DispatchCounterSite,      // RVA: its counter increment at the end
    FsrStateBuiltinFsr2,          // FSR state: the built-in FSR 2 object
    Fsr2FrameCounter,             // FSR 2 object: dispatch counter (low bit = history pair)
    Fsr2ResetFlag,                // FSR 2 object: reset byte
    Fsr2FrameIndex,               // FSR 2 object: constants' frame index
    RenderSurfacesTargets,        // CRenderSurfaces: CRenderTarget* table, indexed by name
    RenderTargetVtable,           // RVA of the CRenderTarget vtable
    RenderTargetReleaseFunction,  // RVA of CRenderTarget vtable slot 1 (release texture)
    RenderTargetCreateFunction,   // RVA of CRenderTarget vtable slot 2 (create texture)
    RenderTargetIdStoreSite,      // RVA: slot 2's store of the new texture id
    RenderTargetTexture,          // CRenderTarget: GpuApi texture id
    RenderTargetObjectSize,       // CRenderTarget: object size
    AnimatedComponentVisibilityReturn,  // return address of the frustum test call in the
                                        // animated-component visibility update
    GuiFadeAmountTest,            // RVA of the GUI pass's fade-amount test (5.01 only)
    GuiFadeFillReturn,            // return address of the fill-rect call drawing the GUI-pass fade
    FadeObjectFillReturn,         // return address of the fill-rect call in the standalone fade draw
    // View layout (float indices into a REDengine view, shared by 4.04 and 5.x code)
    ViewBasisIndex,               // camera right/forward/up rows (12 floats)
    ViewProjectionIndex,          // view-to-clip matrix (16 floats)
    ViewTemporalMatrixIndex,      // temporal (jittered) view-projection matrix (16 floats)
    // frame_data (the DLSS functions' second argument) on 5.x
    FrameDataRenderCounter,       // u32 render counter (+1 per engine render)
    FrameDataFrameIndex,          // u32 frame index
    FrameDataMipBiasRenderHeight, // u32 render height the texture LOD bias uses
    FrameDataMipBiasOutputHeight, // u32 output height the texture LOD bias uses
    FrameDataMipBiasSkip,         // byte: LOD bias left to the caller
    // CRenderSurfaces target index of the first built-in FSR 2 history target
    // (LockStatus1; then LockStatus2, InternalUpscaled1/2 and, two further,
    // LumaHistory)
    Fsr2HistoryTargetBase,
    // Sun-shadow pair reuse (5.x): cascade collector, cascade set, SpeedTree
    // scene object and the frame's shadow block
    ShadowCollectorFrame,
    ShadowCollectorActive,
    ShadowCollectorSet,
    ShadowCollectorSceneObject,
    ShadowSetCount,
    ShadowSetFrusta,
    ShadowSetEntry,
    ShadowSetEntryStride,
    ShadowSetEntryFit,
    ShadowSetParity,
    ShadowSceneObjectFrusta,
    ShadowSceneObjectCount,
    ShadowFrameFar,
    ShadowFrameSun,
    ShadowFrameSplit,
    ShadowFrameCascadeParams,
    ShadowFrameEnabled,
    ShadowFrameCasterFlags,
    // The engine's dynamic resolution (5.x only): RVAs of its globals, each
    // also decoded from the code (kDrsGlobalReferences).
    DrsEnable,                    // bool: [Rendering/DRS] Enable
    DrsPercentage,                // float: level (0..1); below 0 = the engine's own controller
    DrsCurrentLevel,              // int: current level * 100
    DrsSavedLevel,                // int: level * 100 to restore after a menu render, or -1
    DrsRenderWidth,               // int: current render size
    DrsRenderHeight,
    DrsMaxWidth,                  // int: size of the highest level (the output size)
    DrsMaxHeight,
    DrsMinWidth,                  // int: size of level 0
    DrsMinHeight,
    DrsLevelCount,                // int
    DrsAntiAliasingType,          // int: anti-aliasing of the current render (5 = FSR)
    Count,
};

// Where kDrsCode (and UpdateDrs's own bytes) name a global: the offset of the
// RIP displacement in the site's bytes and the offset the instruction ends at.
struct DrsGlobalReference {
    Value value;
    size_t site;  // DrsSite, or kDrsSiteCount for UpdateDrs's own bytes
    size_t displacement;
    size_t instruction_end;
};
inline constexpr DrsGlobalReference kDrsGlobalReferences[] = {
    {Value::DrsSavedLevel, kDrsSiteCount, 27, 35},
    {Value::DrsAntiAliasingType, kDrsSiteAaType, 2, 6},
    {Value::DrsEnable, kDrsSiteEnable, 2, 7},
    {Value::DrsMaxHeight, kDrsSiteEnable, 16, 20},
    {Value::DrsLevelCount, kDrsSiteLevel, 2, 6},
    {Value::DrsCurrentLevel, kDrsSiteCurrent, 3, 7},
    {Value::DrsMaxHeight, kDrsSiteSize, 2, 6},
    {Value::DrsRenderHeight, kDrsSiteSize, 9, 13},
    {Value::DrsMaxWidth, kDrsSiteSize, 16, 20},
    {Value::DrsRenderWidth, kDrsSiteSize, 23, 27},
    {Value::DrsMinWidth, kDrsSiteMinWidth, 2, 6},
    {Value::DrsMaxHeight, kDrsSiteMinHeight, 2, 6},
    {Value::DrsMinHeight, kDrsSiteMinHeight, 8, 12},
    {Value::DrsPercentage, kDrsSitePercentage, 4, 8},
};

struct ValueEntry {
    const char* name;
    uintptr_t next_gen_404;
    PerRemaster<uintptr_t> remaster;
};

inline constexpr ValueEntry kValues[] = {
    // 5.02: SceneEnqueue's first RIP-relative load (test [rax+0x3C],0x20).
    {"RenderSchedulerGlobal", 0x057F5930, {{0x05A5B8F0, 0x05A598F0, 0x05AD62F0}}},
    {"RenderContextSharedOffset", 0x620, {{0x5440, 0x5440, 0x5460}}},
    {"ViewCentreIndex", 0x100, {{0x130, 0x130, 0x120}}},
    {"CustomCameraVtable", 0x02D645B0, {{0x03810198, 0x0380E158, 0x03884528}}},
    {"ViewFactoryReturn", 0x0162196D, {{0x022C101A, 0x022BF6DA, 0x022C9945}}},
    {"ViewCopyRebuildReturn", 0x015FF863, {{0x02292EA7, 0x02291537, 0x022DA057}}},
    // The factory reads up to about +0xB765 (4.04), +0xF714 (5.01) and
    // +0xF9B4 (5.02).
    {"SceneDescriptorBytes", 0xC000, {{0x10000, 0x10000, 0x10000}}},
    {"SceneDescriptorMinimumBytes", 0xB000, {{0xF800, 0xF800, 0xFA00}}},
    {"GameplayFrameBuilderReturn", 0x01D002CF, {{0x01D0C5E1, 0x01D0C0B1, 0x01D17851}}},
    // 5.01 values follow the view stride (+0xD0 per view) and match the
    // temporal writer (frame+0x10 +0x4D0/+0xAB0) and the builder (+0xBEC).
    // 5.02: views of 0x660 bytes with the centre block at +0x480.
    {"FrameSecondaryViewOffset", 0x530, {{0x600, 0x600, 0x680}}},
    {"FramePrimaryCentreOffset", 0x420, {{0x4E0, 0x4E0, 0x4A0}}},
    {"FrameSecondaryCentreOffset", 0x930, {{0xAC0, 0xAC0, 0xB00}}},
    {"FrameInputExtentOffset", 0xA4C, {{0xBEC, 0xBEC, 0xCEC}}},
    // Secondary view +0x30 (view floats 0x0C-0x1B, unchanged below 0xAC).
    {"FrameCameraTransformOffset", 0x560, {{0x630, 0x630, 0x6B0}}},
    // EnableManualControl: the custom-camera fields moved by +0x10 in 5.01.
    {"CustomCameraManualControlOffset", 0x259, {{0x269, 0x269, 0x269}}},
    // [FIX:PAIR-ENQUEUE-AFTER-FENCE 2/11] RenderSceneSetup 0x0227D1F0 calls
    // the frame factory (0x0227D97D), then waits on the fence at this+0x1D0
    // that the previous tick's CRenderCommand_Fence signals (0x0227D9F4; the
    // first call finds no fence, creates it and does not wait), then commits
    // the primary RenderScene and the next Fence command.
    {"RenderSceneFactoryReturn", 0, {{0x0227D982, 0x0227C060, 0x0228958F}}},
    {"RenderSceneFenceWaitReturn", 0, {{0x0227D9F7, 0x0227C0D5, 0x02289607}}},
    {"RenderSceneFenceOffset", 0, {{0x1D0, 0x1D0, 0x1D0}}},
    // ParallelRenderCommands (renderer+0x118): 17 spinlocks, then the append,
    // staged and ready lists, 17 buckets each of 12 bytes (pointer, u32
    // count): staged at +0x154 (count +0x15C), ready at +0x220. The publish
    // (renderer vtable +0x2F8, called by the RenderScene and Fence command
    // constructors) appends the append lists to the staged ones;
    // FlushCommands swaps staged into ready and applies the ready entries.
    {"ParallelStagedCountOffset", 0, {{0x15C, 0x15C, 0x15C}}},
    {"ParallelBucketStride", 0, {{0xC, 0xC, 0xC}}},
    {"ParallelBucketCount", 0, {{17, 17, 17}}},
    // Previous-frame camera record inside a view: the frame-data factory tests
    // its valid byte at r8+0x470 (4.04 0x0162152D) / r8+0x540 (5.01 0x022C0888)
    // / r8+0x4F0 (5.02 0x022C9198), with the view at descriptor+0x10.
    {"TemporalCameraRecordOffset", 0x460, {{0x530, 0x530, 0x4E0}}},
    // 5.02: the record ends with the view (0x4E0 + 0x180 = 0x660); its valid
    // byte is tested by the view rebuild (0x022DA54B) before it derives the
    // previous-frame matrices from the record.
    {"TemporalCameraRecordBytes", 0xB0, {{0xB0, 0xB0, 0x180}}},
    {"TemporalCameraRecordSource", 1, {{1, 1, 2}}},
    // DLSS state object (rcx of the three DLSS functions): the Streamline
    // viewport id and the per-frame guards of the constants builder, the SR
    // apply and the input prepare (compared with frame_data +0xC44/+0xC40).
    // 5.02 moved them by +0x10.
    {"DlssStateViewport", 0, {{0x180, 0x180, 0x190}}},
    {"DlssStateConstantsFrame", 0x6C, {{0x120, 0x120, 0x130}}},
    {"DlssStateApplyFrame", 0x70, {{0x124, 0x124, 0x134}}},
    {"DlssStatePrepareFrame", 0x74, {{0x128, 0x128, 0x138}}},
    // Byte the constants builder sets when this frame's constants request a
    // history reset (stored 0x01B80513, read for Constants.reset 0x01B80552).
    {"DlssStateResetFlag", 0, {{0x110, 0x110, 0x120}}},
    // frame_data byte the upscaler dispatch tests to take the Ray
    // Reconstruction path instead of SR apply (0x01C09F7A, 5.02 0x01C12C59).
    {"DlssFrameRayReconstructionFlag", 0, {{0xF73C, 0xF73C, 0xF9D4}}},
    // The DLSS functions receive frame + 0x10 (FrameBuilder: lea r14,[r12+0x10]).
    {"DlssFrameDataFromFrame", 0x10, {{0x10, 0x10, 0x10}}},
    // [FEATURE:REMASTER-FSR-PER-EYE 2/7] See kFsrUpscaleDispatch501Bytes.
    {"FsrStateContext", 0, {{0x40, 0x40, 0x40}}},
    {"FsrStateResetFlag", 0, {{0x26, 0x26, 0x26}}},
    // [FEATURE:REMASTER-FSR2-PER-EYE 2/4] See kFsrBuiltinBranch501Bytes.
    {"FsrBuiltinBranch", 0, {{0x01C665D5, 0x01C66125, 0x01C70B84}}},
    {"Fsr2BuiltinDispatch", 0, {{0x01CD4A20, 0x01CD4510, 0x01CDE9F0}}},
    {"Fsr2DispatchResetSite", 0, {{0x01CD4A72, 0x01CD4562, 0x01CDEA42}}},
    {"Fsr2DispatchParitySite", 0, {{0x01CD4B88, 0x01CD4678, 0x01CDEB54}}},
    {"Fsr2DispatchUpscaledSite", 0, {{0x01CD4BCC, 0x01CD46BC, 0x01CDEB97}}},
    {"Fsr2DispatchLumaSite", 0, {{0x01CD4C11, 0x01CD4701, 0x01CDEBDB}}},
    {"Fsr2DispatchFrameIndexSite", 0, {{0x01CD5197, 0x01CD4C87, 0x01CDF164}}},
    {"Fsr2DispatchCounterSite", 0, {{0x01CD6612, 0x01CD6102, 0x01CE0570}}},
    {"FsrStateBuiltinFsr2", 0, {{0x8, 0x8, 0x8}}},
    {"Fsr2FrameCounter", 0, {{0x10, 0x10, 0x10}}},
    {"Fsr2ResetFlag", 0, {{0x14, 0x14, 0x14}}},
    {"Fsr2FrameIndex", 0, {{0x3C, 0x3C, 0x3C}}},
    {"RenderSurfacesTargets", 0, {{0x30, 0x30, 0x30}}},
    {"RenderTargetVtable", 0, {{0x036EBA80, 0x036E9A50, 0x0375ED80}}},
    {"RenderTargetReleaseFunction", 0, {{0x01BEF260, 0x01BEEDD0, 0x01BF7B00}}},
    {"RenderTargetCreateFunction", 0, {{0x01BEF2C0, 0x01BEEE30, 0x01BF7B60}}},
    {"RenderTargetIdStoreSite", 0, {{0x01BEF8B2, 0x01BEF434, 0x01BF8165}}},
    {"RenderTargetTexture", 0, {{0x8, 0x8, 0x8}}},
    {"RenderTargetObjectSize", 0, {{0x50, 0x50, 0x50}}},
    // [FIX:REMASTER-ANIMATED-VISIBILITY 2/8] CAnimatedComponent vtable slot 67
    // (4.04 0x015E1750, 5.01 0x02437970; shared by the mimic, moving-agent
    // and background-root components) tests the component's world bounds
    // against the game camera's frustum and stores the result at +0xF74.
    // While it is set, the update skips the skinned attachments (the body
    // keeps its last pose, or the bind pose if it was never updated) and only
    // moves plain child transforms such as a held weapon.
    {"AnimatedComponentVisibilityReturn", 0x015E186C, {{0x02437A90, 0x024366E0, 0x02446080}}},
    // [FIX:HUD-FADE-FILL] Screen fade (theGame.FadeOut/FadeIn, blackscreens)
    // in the GUI pass 0x01C26A60: after the HUD movie lists, if the amount at
    // fade block +0x48 is above 0, the colour (rgb*255, amount*255) goes to
    // GuiFillRect (call 0x01C26F1E). 0x01C0B7E0 is a standalone copy of that
    // draw (call 0x01C0B948). 4.04 has no such helper.
    {"GuiFadeAmountTest", 0, {{0x01C26DE4, 0x01C269A4, 0x01C2FF54}}},
    {"GuiFadeFillReturn", 0, {{0x01C26F23, 0x01C26AE3, 0x01C30093}}},
    {"FadeObjectFillReturn", 0, {{0x01C0B94D, 0x01C0B50D, 0x01C1454D}}},
    // View: the right/forward/up rows at byte +0x280 and the view-to-clip
    // matrix at +0x200 (ViewRebuild writes both), the temporal matrix at +0x3C0.
    // 5.02 moved the view's [0x200, 0x4D0) range down by 0x40.
    {"ViewBasisIndex", 0xA0, {{0xA0, 0xA0, 0x90}}},
    {"ViewProjectionIndex", 0x80, {{0x80, 0x80, 0x70}}},
    {"ViewTemporalMatrixIndex", 0xF0, {{0xF0, 0xF0, 0xE0}}},
    // DLSS input prepare compares the counter (0x01B7F571) and the constants
    // builder the frame index (0x01B80344) with the state's guards. The LOD bias
    // (kDlssMipBias501Bytes) reads +0xBE0/+0xBE8 and tests +0xBEC. 5.02: +0x100.
    {"FrameDataRenderCounter", 0, {{0xC40, 0xC40, 0xD40}}},
    {"FrameDataFrameIndex", 0, {{0xC44, 0xC44, 0xD44}}},
    {"FrameDataMipBiasRenderHeight", 0, {{0xBE0, 0xBE0, 0xCE0}}},
    {"FrameDataMipBiasOutputHeight", 0, {{0xBE8, 0xBE8, 0xCE8}}},
    {"FrameDataMipBiasSkip", 0, {{0xBEC, 0xBEC, 0xCEC}}},
    // Table at RenderSurfacesTargets: 0x30 + 0x5A * 8 = 0x300, the LockStatus
    // read at Fsr2DispatchParitySite (5.02: 0x308, one target later).
    {"Fsr2HistoryTargetBase", 0, {{0x5A, 0x5A, 0x5B}}},
    // Shadow layout: see the [OPT:REMASTER-SHADOW-PAIR-REUSE] notes in
    // dxgi_proxy.cpp and kShadowFitCode etc. above. A set entry is 0x30 bytes
    // of header, three views (0x5E0 each on 5.01, 0x660 on 5.02) and 0x10
    // bytes; the parity byte follows the four entries. "Frame" is frame_data:
    // FrameFar is the primary view's far plane. 5.02 moved the frame's shadow
    // block by +0x290 and the sun by +0x280.
    {"ShadowCollectorFrame", 0, {{0x10, 0x10, 0x10}}},
    {"ShadowCollectorActive", 0, {{0xCA, 0xCA, 0xCA}}},
    {"ShadowCollectorSet", 0, {{0x100, 0x100, 0x100}}},
    {"ShadowCollectorSceneObject", 0, {{0x4EE8, 0x4EE8, 0x54E8}}},
    {"ShadowSetCount", 0, {{0x8, 0x8, 0x8}}},
    {"ShadowSetFrusta", 0, {{0x20, 0x20, 0x20}}},
    {"ShadowSetEntry", 0, {{0x520, 0x520, 0x520}}},
    {"ShadowSetEntryStride", 0, {{0x11E0, 0x11E0, 0x1360}}},
    {"ShadowSetEntryFit", 0, {{0x30, 0x30, 0x30}}},
    {"ShadowSetParity", 0, {{0x4CA0, 0x4CA0, 0x52A0}}},
    {"ShadowSceneObjectFrusta", 0, {{0x1C0, 0x1C0, 0x1C0}}},
    {"ShadowSceneObjectCount", 0, {{0x6C0, 0x6C0, 0x6C0}}},
    {"ShadowFrameFar", 0, {{0x44, 0x44, 0x44}}},
    {"ShadowFrameSun", 0, {{0xEFB0, 0xEFB0, 0xF230}}},
    {"ShadowFrameSplit", 0, {{0xF548, 0xF548, 0xF7D8}}},
    {"ShadowFrameCascadeParams", 0, {{0xF59C, 0xF59C, 0xF82C}}},
    {"ShadowFrameEnabled", 0, {{0xF5E4, 0xF5E4, 0xF874}}},
    {"ShadowFrameCasterFlags", 0, {{0xF628, 0xF628, 0xF8B8}}},
    // [FEATURE:REMASTER-VR-DRS 1/6] See kDrsCode.
    {"DrsEnable", 0, {{0x0514A198, 0x051481E8, 0x051CB660}}},
    {"DrsPercentage", 0, {{0x0514E010, 0x0514C060, 0x051C8598}}},
    {"DrsCurrentLevel", 0, {{0x0512F3B0, 0x0512D400, 0x051A99B0}}},
    {"DrsSavedLevel", 0, {{0x0512F3B4, 0x0512D404, 0x051A99B4}}},
    {"DrsRenderWidth", 0, {{0x0512F3BC, 0x0512D40C, 0x051A99BC}}},
    {"DrsRenderHeight", 0, {{0x0512F3C0, 0x0512D410, 0x051A99C0}}},
    {"DrsMaxWidth", 0, {{0x0512F3C4, 0x0512D414, 0x051A99C4}}},
    {"DrsMaxHeight", 0, {{0x0512F3C8, 0x0512D418, 0x051A99C8}}},
    {"DrsMinWidth", 0, {{0x0512F3CC, 0x0512D41C, 0x051A99CC}}},
    {"DrsMinHeight", 0, {{0x0512F3D0, 0x0512D420, 0x051A99D0}}},
    {"DrsLevelCount", 0, {{0x0512F3D4, 0x0512D424, 0x051A99D4}}},
    {"DrsAntiAliasingType", 0, {{0x0512F3EC, 0x0512D43C, 0x051A99EC}}},
};
static_assert(sizeof(kValues) / sizeof(kValues[0]) == static_cast<size_t>(Value::Count));

constexpr uintptr_t value(game_build::Build build, Value which) {
    const ValueEntry& entry = kValues[static_cast<size_t>(which)];
    if (build == game_build::Build::NextGen404) {
        return entry.next_gen_404;
    }
    return at(build, entry.remaster);
}

// RVA of |function| on |build|, or 0 when it is unknown there.
constexpr uintptr_t rva(game_build::Build build, Function function) {
    if (build == game_build::Build::NextGen404) {
        return entry(function).next_gen_404;
    }
    return at(build, entry(function).remaster);
}

// Expected leading bytes at the RVA on |build|; empty when none are checked.
constexpr Signature signature(game_build::Build build, Function function) {
    return at(build, entry(function).remaster_signature);
}

constexpr bool signature_matches(const uint8_t* code, Signature expected) {
    for (size_t i = 0; i < expected.size; ++i) {
        if (code[i] != expected.bytes[i]) {
            return false;
        }
    }
    return true;
}

// Every code check the mod makes on a Remaster build, as (name, RVA, bytes):
// the function signatures, the call and site bytes (placed at their return
// address or site the same way the hooks place them), and the site lists.
// Used by the unit tests and by tools/address_check against a witcher3.exe.
struct CodeCheck {
    const char* name;
    uintptr_t rva;
    Signature bytes;
};
inline constexpr size_t kMaxCodeChecks = 160;
struct CodeCheckList {
    CodeCheck checks[kMaxCodeChecks];
    size_t count;
};

// Code checks a Remaster column leaves unknown on purpose (address 0, no
// bytes); the code that needs them stays off on that build. Every other check
// of every column must be known.
struct KnownGap {
    game_build::Build build;
    const char* name;
};
inline constexpr KnownGap kKnownGaps[] = {
    // No Wine gate in front of Streamline any more: the bypass is not needed.
    {game_build::Build::Remaster502, "StreamlineWineGate"},
    // These frame builders reset that history on every render (kDrsHistoryReset).
    {game_build::Build::Remaster501, "DrsHistoryReset"},
    {game_build::Build::Remaster501c, "DrsHistoryReset"},
};

constexpr bool same_name(const char* a, const char* b) {
    while (*a != '\0' && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

constexpr bool known_gap(game_build::Build build, const char* name) {
    for (const KnownGap& gap : kKnownGaps) {
        if (gap.build == build && same_name(gap.name, name)) {
            return true;
        }
    }
    return false;
}

constexpr CodeCheckList code_checks(game_build::Build build) {
    CodeCheckList list{};
    const auto add = [&list, build](const char* name, uintptr_t rva, Signature bytes) {
        if (rva == 0 && bytes.size == 0 && known_gap(build, name)) {
            return;
        }
        if (list.count < kMaxCodeChecks) {
            list.checks[list.count++] = CodeCheck{name, rva, bytes};
        }
    };
    // Bytes of a call that ends at |return_rva|.
    const auto add_call = [&add](const char* name, uintptr_t return_rva, Signature bytes) {
        add(name, return_rva > bytes.size ? return_rva - bytes.size : 0, bytes);
    };
    const auto add_sites = [&add](const char* name, CodeSites list_sites) {
        for (size_t i = 0; i < list_sites.count; ++i) {
            add(name, list_sites.sites[i].rva, list_sites.sites[i].bytes);
        }
    };
    if (!game_build::is_remaster(build)) {
        return list;
    }
    for (size_t i = 0; i < static_cast<size_t>(Function::Count); ++i) {
        const auto function = static_cast<Function>(i);
        add(entry(function).name, rva(build, function), signature(build, function));
    }
    add_call("RenderSceneFactoryCall", value(build, Value::RenderSceneFactoryReturn),
        at(build, kRenderSceneFactoryCallBytes));
    add_call("RenderSceneFenceWaitCall", value(build, Value::RenderSceneFenceWaitReturn),
        at(build, kRenderSceneFenceWaitCallBytes));
    add("TemporalJitterGenerator", at(build, kTemporalJitterGeneratorRva),
        at(build, kTemporalJitterGeneratorBytes));
    add("TemporalJitterCurrentSite", at(build, kTemporalJitterCurrentSiteRva),
        at(build, kTemporalJitterCurrentSiteBytes));
    add("TemporalJitterPreviousSite", at(build, kTemporalJitterPreviousSiteRva),
        at(build, kTemporalJitterPreviousSiteBytes));
    add("GtaoNoiseReadContext", at(build, kGtaoNoiseReadContextRva),
        at(build, kGtaoNoiseReadContextBytes));
    add("ScreenShadowNoiseReadContext", at(build, kScreenShadowNoiseReadContextRva),
        at(build, kScreenShadowNoiseReadContextBytes));
    const FrameNoiseReadSites extra_noise = at(build, kExtraFrameNoiseReads);
    for (size_t i = 0; i < extra_noise.count; ++i) {
        add(extra_noise.sites[i].name, extra_noise.sites[i].context_rva,
            extra_noise.sites[i].context);
    }
    add_sites("TemporalCameraSnapshotCall", at(build, kTemporalCameraSnapshotCalls));
    const uintptr_t fsr_dispatch = rva(build, Function::FsrUpscaleDispatch);
    add("FsrAfterFlagTest",
        fsr_dispatch != 0
            ? fsr_dispatch + signature(build, Function::FsrUpscaleDispatch).size + 4
            : 0,
        at(build, kFsrAfterFlagTestBytes));
    add("FsrBuiltinBranch", value(build, Value::FsrBuiltinBranch),
        at(build, kFsrBuiltinBranchBytes));
    add("Fsr2BuiltinDispatch", value(build, Value::Fsr2BuiltinDispatch),
        at(build, kFsr2BuiltinDispatchBytes));
    add("Fsr2DispatchReset", value(build, Value::Fsr2DispatchResetSite),
        at(build, kFsr2DispatchResetBytes));
    add("Fsr2DispatchParity", value(build, Value::Fsr2DispatchParitySite),
        at(build, kFsr2DispatchParityBytes));
    add("Fsr2DispatchUpscaled", value(build, Value::Fsr2DispatchUpscaledSite),
        at(build, kFsr2DispatchUpscaledBytes));
    add("Fsr2DispatchLuma", value(build, Value::Fsr2DispatchLumaSite),
        at(build, kFsr2DispatchLumaBytes));
    add("Fsr2DispatchFrameIndex", value(build, Value::Fsr2DispatchFrameIndexSite),
        at(build, kFsr2DispatchFrameIndexBytes));
    add("Fsr2DispatchCounter", value(build, Value::Fsr2DispatchCounterSite),
        at(build, kFsr2DispatchCounterBytes));
    add("RenderTargetRelease", value(build, Value::RenderTargetReleaseFunction),
        at(build, kRenderTargetReleaseBytes));
    add("RenderTargetCreate", value(build, Value::RenderTargetCreateFunction),
        at(build, kRenderTargetCreateBytes));
    add("RenderTargetIdStore", value(build, Value::RenderTargetIdStoreSite),
        at(build, kRenderTargetIdStoreBytes));
    add("GuiFadeAmountTest", value(build, Value::GuiFadeAmountTest),
        at(build, kGuiFadeAmountTestBytes));
    add_call("GuiFadeFillCall", value(build, Value::GuiFadeFillReturn),
        at(build, kGuiFadeFillCallBytes));
    add_call("FadeObjectFillCall", value(build, Value::FadeObjectFillReturn),
        at(build, kFadeObjectFillCallBytes));
    add_call("AnimatedComponentFrustumCall",
        value(build, Value::AnimatedComponentVisibilityReturn),
        at(build, kAnimatedComponentFrustumCallBytes));
    add("AnimatedComponentFrustumStore", value(build, Value::AnimatedComponentVisibilityReturn),
        at(build, kAnimatedComponentFrustumStoreBytes));
    add("FrustumFromMatrix", at(build, kFrustumFromMatrixRva), at(build, kFrustumFromMatrixBytes));
    add_call("AsyncAnimTickFrustumCall", at(build, kAsyncAnimTickFrustumReturnRva),
        at(build, kAsyncAnimTickFrustumCallBytes));
    add("AsyncAnimTickFrustumCopy", at(build, kAsyncAnimTickFrustumReturnRva),
        at(build, kAsyncAnimTickFrustumCopyBytes));
    add("AsyncAnimTickCull", at(build, kAsyncAnimTickCullRva), at(build, kAsyncAnimTickCullBytes));
    add("EngineJobWait", at(build, kEngineJobWait).rva, at(build, kEngineJobWait).bytes);
    add("EngineStageWait", at(build, kEngineStageWait).rva, at(build, kEngineStageWait).bytes);
    add("EngineCommandPoll", at(build, kEngineCommandPoll).rva,
        at(build, kEngineCommandPoll).bytes);
    add_sites("ShadowFit", at(build, kShadowFitCode));
    add_sites("ShadowRender", at(build, kShadowRenderCode));
    add_sites("ShadowCleanup", at(build, kShadowCleanupCode));
    add_sites("SpeedTreeShadowViews", at(build, kSpeedTreeShadowViewsCode));
    add_sites("RenderShadows", at(build, kRenderShadowsCode));
    add("CollectorInit", at(build, kCollectorInit).rva, at(build, kCollectorInit).bytes);
    add("CollectorFrameIndex", at(build, kCollectorFrameIndex).rva,
        at(build, kCollectorFrameIndex).bytes);
    add("ProxyRelinkTransform", at(build, kProxyRelinkTransform).rva,
        at(build, kProxyRelinkTransform).bytes);
    add("ProxyUpdateTransform", at(build, kProxyUpdateTransform).rva,
        at(build, kProxyUpdateTransform).bytes);
    add("DecalUpdateTransform", at(build, kDecalUpdateTransform).rva,
        at(build, kDecalUpdateTransform).bytes);
    add("StreamlineWineGate", at(build, kStreamlineWineGate).rva,
        at(build, kStreamlineWineGate).bytes);
    add_sites("DrsCode", at(build, kDrsCode));
    add("DrsHistoryReset", at(build, kDrsHistoryReset).rva, at(build, kDrsHistoryReset).bytes);
    return list;
}

}  // namespace w3vr::engine_addresses
