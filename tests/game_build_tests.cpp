#include "engine_addresses.h"
#include "game_build.h"

#include <cstdio>
#include <cstring>

namespace {
int failures{};
void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}
}

int main() {
    using namespace w3vr::game_build;

    require(identify(kNextGen404.time_date_stamp, kNextGen404.size_of_image) ==
            Build::NextGen404,
        "4.04 PE identity is recognized");
    require(identify(kRemaster501.time_date_stamp, kRemaster501.size_of_image) ==
            Build::Remaster501,
        "Remaster 5.01 PE identity is recognized");
    require(identify(kNextGen404.time_date_stamp, kRemaster501.size_of_image) ==
            Build::Unknown,
        "mixed identity fields are unknown");
    require(identify(0, 0) == Build::Unknown, "empty identity is unknown");

    require(engine_hooks_supported(Build::NextGen404),
        "engine hooks stay enabled on 4.04");
    require(!engine_hooks_supported(Build::Remaster501),
        "engine hooks are disabled on the Remaster until ported");
    require(!engine_hooks_supported(Build::Unknown),
        "engine hooks are disabled on unknown builds");
    require(is_remaster(Build::Remaster501), "5.01 is a Remaster build");
    require(!is_remaster(Build::NextGen404) && !is_remaster(Build::Unknown),
        "4.04 and unknown builds are not Remaster builds");

    require(std::strcmp(name(Build::NextGen404), "next-gen-4.04") == 0,
        "4.04 build name");
    require(std::strcmp(name(Build::Unknown), "unknown") == 0,
        "unknown build name");

    static_assert(identify(kNextGen404.time_date_stamp,
                      kNextGen404.size_of_image) == Build::NextGen404);

    {
        namespace addresses = w3vr::engine_addresses;
        using addresses::Function;
        require(addresses::rva(Build::NextGen404, Function::IsAnyMenu) == 0x01F3C5C0,
            "4.04 IsAnyMenu keeps its original RVA");
        require(addresses::rva(Build::Remaster501, Function::IsAnyMenu) == 0x01DF41A0,
            "5.01 IsAnyMenu RVA");
        require(addresses::rva(Build::NextGen404, Function::IsLoadingScreenVideoPlaying) ==
                0x0154EED0,
            "4.04 IsLoadingScreenVideoPlaying keeps its original RVA");
        require(addresses::rva(Build::Remaster501, Function::IsLoadingScreenVideoPlaying) ==
                0x0227A0F0,
            "5.01 IsLoadingScreenVideoPlaying RVA");
        require(addresses::rva(Build::NextGen404, Function::ActorIsInGameplayScene) ==
                0x01C4CD70 &&
                addresses::rva(Build::NextGen404, Function::ActorIsInNonGameplayCutscene) ==
                0x01C4CD90 &&
                addresses::rva(Build::NextGen404, Function::GameIsPlayingNonGameplayScene) ==
                0x01549800,
            "4.04 scene queries keep their original RVAs");
        for (size_t i = 0; i < static_cast<size_t>(Function::Count); ++i) {
            const auto function = static_cast<Function>(i);
            require(addresses::rva(Build::Remaster501, function) != 0 &&
                    addresses::signature(Build::Remaster501, function).size != 0,
                "every 5.01 entry has an address and a signature");
        }
        require(addresses::rva(Build::NextGen404, Function::FrameDataFactory) == 0x016214C0 &&
                addresses::rva(Build::NextGen404, Function::SceneEnqueue) == 0x01621FC0,
            "4.04 factory and enqueue keep their original RVAs");
        require(addresses::value(Build::NextGen404,
                    addresses::Value::RenderSchedulerGlobal) == 0x057F5930 &&
                addresses::value(Build::NextGen404,
                    addresses::Value::RenderContextSharedOffset) == 0x620,
            "4.04 data values keep their original values");
        require(addresses::value(Build::Unknown, addresses::Value::RenderSchedulerGlobal) == 0,
            "no data values on unknown builds");
        require(addresses::rva(Build::NextGen404, Function::ViewRebuild) == 0x015FE550 &&
                addresses::rva(Build::NextGen404, Function::GameplayEntry) == 0x01D00260 &&
                addresses::rva(Build::NextGen404, Function::RenderSceneSetup) == 0x01553070 &&
                addresses::rva(Build::NextGen404, Function::TopmostCameraObject) == 0x0161B9C0,
            "4.04 stereo-path RVAs keep their original values");
        require(addresses::value(Build::NextGen404, addresses::Value::ViewCentreIndex) == 0x100 &&
                addresses::value(Build::NextGen404, addresses::Value::CustomCameraVtable) ==
                0x02D645B0 &&
                addresses::value(Build::NextGen404, addresses::Value::ViewFactoryReturn) ==
                0x0162196D &&
                addresses::value(Build::NextGen404, addresses::Value::ViewCopyRebuildReturn) ==
                0x015FF863 &&
                addresses::value(Build::NextGen404, addresses::Value::SceneDescriptorBytes) ==
                0xC000 &&
                addresses::value(Build::NextGen404,
                    addresses::Value::SceneDescriptorMinimumBytes) == 0xB000,
            "4.04 stereo-path values keep their original values");
        require(addresses::rva(Build::NextGen404, Function::FrameBuilder) == 0x01D86400 &&
                addresses::value(Build::NextGen404,
                    addresses::Value::GameplayFrameBuilderReturn) == 0x01D002CF &&
                addresses::value(Build::NextGen404,
                    addresses::Value::FrameSecondaryViewOffset) == 0x530 &&
                addresses::value(Build::NextGen404,
                    addresses::Value::FramePrimaryCentreOffset) == 0x420 &&
                addresses::value(Build::NextGen404,
                    addresses::Value::FrameSecondaryCentreOffset) == 0x930 &&
                addresses::value(Build::NextGen404,
                    addresses::Value::FrameInputExtentOffset) == 0xA4C &&
                addresses::value(Build::NextGen404,
                    addresses::Value::FrameCameraTransformOffset) == 0x560,
            "4.04 frame-builder values keep their original values");
        for (size_t i = 0; i < static_cast<size_t>(addresses::Value::Count); ++i) {
            require(addresses::value(Build::Remaster501, static_cast<addresses::Value>(i)) != 0,
                "every 5.01 value is known");
        }
        {
            // The 5.01 call bytes end at the return address and encode the factory.
            const uint8_t* call = addresses::kRenderSceneFactoryCall501Bytes;
            int32_t rel{};
            std::memcpy(&rel, call + 1, sizeof(rel));
            const auto return_rva = static_cast<int64_t>(addresses::value(
                Build::Remaster501, addresses::Value::RenderSceneFactoryReturn));
            require(call[0] == 0xE8 &&
                    sizeof(addresses::kRenderSceneFactoryCall501Bytes) == 5 &&
                    static_cast<uintptr_t>(return_rva + rel) ==
                        addresses::rva(Build::Remaster501, Function::FrameDataFactory),
                "5.01 RenderSceneSetup factory call reaches the frame factory");
            require(addresses::rva(Build::NextGen404, Function::RenderFenceWait) == 0 &&
                    addresses::value(Build::NextGen404,
                        addresses::Value::RenderSceneFenceWaitReturn) == 0,
                "pair enqueue after fence is 5.01 only");
        }
        require(addresses::rva(Build::Remaster501, Function::FsrUpscaleDispatch) == 0x01C665B0 &&
                addresses::rva(Build::NextGen404, Function::FsrUpscaleDispatch) == 0 &&
                addresses::value(Build::Remaster501, addresses::Value::FsrStateContext) == 0x40 &&
                addresses::value(Build::Remaster501, addresses::Value::FsrStateResetFlag) == 0x26 &&
                addresses::value(Build::NextGen404, addresses::Value::FsrStateContext) == 0,
            "per-eye FSR is 5.01 only");
        require(addresses::rva(Build::NextGen404, Function::FrustumAabbTest) == 0x0031E050 &&
                addresses::value(Build::NextGen404,
                    addresses::Value::AnimatedComponentVisibilityReturn) == 0x015E186C,
            "4.04 animated-component visibility keeps its original RVAs");
        {
            // The 5.01 call bytes end at the return address and encode the test.
            const uint8_t* call = addresses::kAnimatedComponentFrustumCall501Bytes;
            int32_t rel{};
            std::memcpy(&rel, call + 1, sizeof(rel));
            const auto return_rva = static_cast<int64_t>(addresses::value(
                Build::Remaster501, addresses::Value::AnimatedComponentVisibilityReturn));
            require(call[0] == 0xE8 &&
                    sizeof(addresses::kAnimatedComponentFrustumCall501Bytes) == 5 &&
                    static_cast<uintptr_t>(return_rva + rel) ==
                        addresses::rva(Build::Remaster501, Function::FrustumAabbTest),
                "5.01 visibility call reaches the frustum test");
        }
        require(addresses::rva(Build::Remaster501, Function::GuiFillRect) == 0x01C99780 &&
                addresses::rva(Build::NextGen404, Function::GuiFillRect) == 0 &&
                addresses::value(Build::NextGen404,
                    addresses::Value::GuiFadeAmountTest) == 0 &&
                addresses::value(Build::NextGen404,
                    addresses::Value::GuiFadeFillReturn) == 0 &&
                addresses::value(Build::NextGen404,
                    addresses::Value::FadeObjectFillReturn) == 0,
            "the HUD fade fill hook is 5.01 only");
        {
            // Both 5.01 fade call sites end at their return address and
            // encode the fill-rect helper.
            struct FadeCall {
                const uint8_t* bytes;
                size_t size;
                addresses::Value return_value;
            };
            const FadeCall calls[] = {
                {addresses::kGuiFadeFillCall501Bytes,
                    sizeof(addresses::kGuiFadeFillCall501Bytes),
                    addresses::Value::GuiFadeFillReturn},
                {addresses::kFadeObjectFillCall501Bytes,
                    sizeof(addresses::kFadeObjectFillCall501Bytes),
                    addresses::Value::FadeObjectFillReturn},
            };
            for (const auto& call : calls) {
                int32_t rel{};
                std::memcpy(&rel, call.bytes + 1, sizeof(rel));
                const auto return_rva = static_cast<int64_t>(
                    addresses::value(Build::Remaster501, call.return_value));
                require(call.bytes[0] == 0xE8 && call.size == 5 &&
                        static_cast<uintptr_t>(return_rva + rel) ==
                            addresses::rva(Build::Remaster501, Function::GuiFillRect),
                    "5.01 fade call reaches the fill-rect helper");
            }
        }
        // Every Remaster column: complete, and the call bytes it checks reach
        // the functions of the same column.
        for (const Build build : addresses::kRemasterColumnBuilds) {
            require(is_remaster(build), "every column belongs to a Remaster build");
            const auto checks = addresses::code_checks(build);
            require(checks.count > 0 && checks.count < addresses::kMaxCodeChecks,
                "the code check list fits");
            for (size_t i = 0; i < checks.count; ++i) {
                require(checks.checks[i].rva != 0 && checks.checks[i].bytes.size != 0,
                    "every code check has an address and bytes");
            }
            for (size_t i = 0; i < static_cast<size_t>(Function::Count); ++i) {
                const auto function = static_cast<Function>(i);
                if (addresses::known_gap(build, addresses::entry(function).name)) {
                    require(addresses::rva(build, function) == 0 &&
                            addresses::signature(build, function).size == 0,
                        "a documented gap has neither address nor signature");
                    continue;
                }
                require(addresses::rva(build, function) != 0 &&
                        addresses::signature(build, function).size >= 10,
                    "every Remaster entry has an address and a signature");
            }
            for (size_t i = 0; i < static_cast<size_t>(addresses::Value::Count); ++i) {
                require(addresses::value(build, static_cast<addresses::Value>(i)) != 0,
                    "every Remaster value is known");
            }
            // call rel32 at |call_rva| (bytes |call|, ending with or being the call).
            const auto call_target = [](addresses::Signature call, uintptr_t call_end) {
                if (call.size < 5 || call.bytes[call.size - 5] != 0xE8) {
                    return uintptr_t{};
                }
                int32_t rel{};
                std::memcpy(&rel, call.bytes + call.size - 4, sizeof(rel));
                return static_cast<uintptr_t>(static_cast<int64_t>(call_end) + rel);
            };
            const auto value = [build](addresses::Value which) {
                return addresses::value(build, which);
            };
            require(call_target(addresses::at(build, addresses::kRenderSceneFactoryCallBytes),
                        value(addresses::Value::RenderSceneFactoryReturn)) ==
                    addresses::rva(build, Function::FrameDataFactory),
                "RenderSceneSetup factory call reaches the frame factory");
            require(call_target(
                        addresses::at(build, addresses::kAnimatedComponentFrustumCallBytes),
                        value(addresses::Value::AnimatedComponentVisibilityReturn)) ==
                    addresses::rva(build, Function::FrustumAabbTest),
                "visibility call reaches the frustum test");
            require(call_target(addresses::at(build, addresses::kGuiFadeFillCallBytes),
                        value(addresses::Value::GuiFadeFillReturn)) ==
                        addresses::rva(build, Function::GuiFillRect) &&
                    call_target(addresses::at(build, addresses::kFadeObjectFillCallBytes),
                        value(addresses::Value::FadeObjectFillReturn)) ==
                        addresses::rva(build, Function::GuiFillRect),
                "fade calls reach the fill-rect helper");
            require(call_target(addresses::at(build, addresses::kAsyncAnimTickFrustumCallBytes),
                        addresses::at(build, addresses::kAsyncAnimTickFrustumReturnRva)) ==
                    addresses::at(build, addresses::kFrustumFromMatrixRva),
                "async tick call reaches FrustumFromMatrix");
            const auto current = addresses::at(build, addresses::kTemporalJitterCurrentSiteBytes);
            const auto previous =
                addresses::at(build, addresses::kTemporalJitterPreviousSiteBytes);
            const uintptr_t current_site =
                addresses::at(build, addresses::kTemporalJitterCurrentSiteRva);
            const uintptr_t previous_site =
                addresses::at(build, addresses::kTemporalJitterPreviousSiteRva);
            require(addresses::at(build, addresses::kTemporalJitterCurrentCallRva) ==
                        current_site + current.size - 5 &&
                    addresses::at(build, addresses::kTemporalJitterPreviousCallRva) ==
                        previous_site + previous.size - 5 &&
                    call_target(current, current_site + current.size) ==
                        addresses::at(build, addresses::kTemporalJitterGeneratorRva) &&
                    call_target(previous, previous_site + previous.size) ==
                        addresses::at(build, addresses::kTemporalJitterGeneratorRva),
                "jitter calls reach the jitter generator");
            require(addresses::at(build, addresses::kShadowFitCode).count ==
                        addresses::at(Build::Remaster501, addresses::kShadowFitCode).count &&
                    addresses::at(build, addresses::kShadowRenderCode).count ==
                        addresses::at(Build::Remaster501, addresses::kShadowRenderCode).count &&
                    addresses::at(build, addresses::kShadowCleanupCode).count ==
                        addresses::at(Build::Remaster501, addresses::kShadowCleanupCode).count,
                "shadow site lists are complete");
            require(addresses::known_gap(build, "StreamlineWineGate") ||
                    (addresses::at(build, addresses::kStreamlineWineGate).rva != 0 &&
                        addresses::at(build, addresses::kStreamlineWineGate).bytes.bytes
                            [addresses::kStreamlineWineGateJumpOffset] == 0x75),
                "the Streamline Wine gate bypass patches a jne");
            // Dynamic resolution: the site bytes name exactly the globals in
            // the value table, and the frame builder's call reaches UpdateDrs.
            const auto drs_sites = addresses::at(build, addresses::kDrsCode);
            require(drs_sites.count == addresses::kDrsSiteCount,
                "the dynamic-resolution site list is complete");
            bool drs_value_seen[static_cast<size_t>(addresses::Value::Count)]{};
            for (const auto& reference : addresses::kDrsGlobalReferences) {
                const bool own_bytes = reference.site == addresses::kDrsSiteCount;
                const uintptr_t site_rva = own_bytes
                    ? addresses::rva(build, Function::UpdateDrs)
                    : drs_sites.sites[reference.site].rva;
                const auto bytes = own_bytes
                    ? addresses::signature(build, Function::UpdateDrs)
                    : drs_sites.sites[reference.site].bytes;
                require(reference.displacement + sizeof(int32_t) <= reference.instruction_end &&
                        reference.instruction_end <= bytes.size,
                    "a dynamic-resolution reference lies inside its site");
                int32_t displacement{};
                std::memcpy(&displacement, bytes.bytes + reference.displacement,
                    sizeof(displacement));
                require(static_cast<uintptr_t>(static_cast<int64_t>(
                            site_rva + reference.instruction_end) + displacement) ==
                        value(reference.value),
                    "a dynamic-resolution site names the global of the value table");
                drs_value_seen[static_cast<size_t>(reference.value)] = true;
                require(addresses::value(Build::NextGen404, reference.value) == 0,
                    "4.04 has no dynamic-resolution globals");
            }
            for (size_t i = static_cast<size_t>(addresses::Value::DrsEnable);
                 i <= static_cast<size_t>(addresses::Value::DrsAntiAliasingType); ++i) {
                require(drs_value_seen[i], "every dynamic-resolution global is decoded from code");
            }
            const auto& drs_call = drs_sites.sites[addresses::kDrsSiteCall];
            require(call_target(addresses::Signature{drs_call.bytes.bytes, 5},
                        drs_call.rva + 5) == addresses::rva(build, Function::UpdateDrs) &&
                    addresses::rva(Build::NextGen404, Function::UpdateDrs) == 0,
                "the frame builder's call reaches UpdateDrs, 5.x only");
            require(addresses::known_gap(build, "DrsHistoryReset") ==
                        (build != Build::Remaster502) &&
                    (addresses::at(build, addresses::kDrsHistoryReset).rva != 0) ==
                        (build == Build::Remaster502),
                "the history flag is repeated for the second eye on 5.02 only");
        }
        require(identify(kRemaster502.time_date_stamp, kRemaster502.size_of_image) ==
                    Build::Remaster502 &&
                is_remaster(Build::Remaster502) &&
                std::strcmp(name(Build::Remaster502), "remaster-5.02") == 0,
            "Remaster 5.02 is recognized");
        require(addresses::known_gap(Build::Remaster502, "StreamlineWineGate") &&
                !addresses::known_gap(Build::Remaster501, "StreamlineWineGate") &&
                !addresses::known_gap(Build::Remaster502, "TemporalCameraBuild") &&
                !addresses::known_gap(Build::Remaster502, "ScreenShadowNoiseReadContext"),
            "known gaps are per build and per name");
        for (const Build build : addresses::kRemasterColumnBuilds) {
            const uintptr_t record_offset =
                addresses::value(build, addresses::Value::TemporalCameraRecordOffset);
            const uintptr_t record_bytes =
                addresses::value(build, addresses::Value::TemporalCameraRecordBytes);
            const bool from_view =
                addresses::value(build, addresses::Value::TemporalCameraRecordSource) == 2;
            require(record_bytes != 0 && record_bytes <= 0x180 && record_offset != 0 &&
                    from_view == (build == Build::Remaster502),
                "temporal camera record layout is known per build");
            const uint8_t base = addresses::at(build, addresses::kScreenShadowNoiseReadBase);
            const auto context = addresses::at(build, addresses::kScreenShadowNoiseReadContextBytes);
            const uintptr_t context_rva =
                addresses::at(build, addresses::kScreenShadowNoiseReadContextRva);
            const uintptr_t read_rva = addresses::at(build, addresses::kScreenShadowNoiseReadRva);
            // The load (REX 0x41 only through r14) starts 2 bytes into the context.
            require(read_rva == context_rva + 2 && context.size > 2 + 6 &&
                    context.bytes[2] == (base == addresses::kFrameNoiseBaseR14 ? 0x41 : 0x8B),
                "screen-shadow noise load matches its base register");
            const auto extra_noise = addresses::at(build, addresses::kExtraFrameNoiseReads);
            for (size_t i = 0; i < extra_noise.count; ++i) {
                const auto& site = extra_noise.sites[i];
                const bool rex_b = site.base_register >= 8;
                const size_t load_len = rex_b ? 7 : 6;
                const size_t offset = site.read_rva - site.context_rva;
                const uint8_t modrm = static_cast<uint8_t>(
                    0x80 | ((site.destination_edx ? 2 : 0) << 3) | (site.base_register & 7));
                require(site.read_rva >= site.context_rva &&
                        offset + load_len <= site.context.size &&
                        site.context.bytes[offset] == (rex_b ? 0x41 : 0x8B) &&
                        site.context.bytes[offset + (rex_b ? 1 : 0)] == 0x8B &&
                        site.context.bytes[offset + (rex_b ? 2 : 1)] == modrm,
                    "extra frame noise site matches its encoded load");
            }
        }
        require(addresses::value(Build::Remaster502, addresses::Value::TemporalCameraRecordOffset) +
                    addresses::value(Build::Remaster502, addresses::Value::TemporalCameraRecordBytes) ==
                0x660,
            "the 5.02 temporal camera record ends with its view");
        require(identify(kRemaster501c.time_date_stamp, kRemaster501c.size_of_image) ==
                    Build::Remaster501c &&
                is_remaster(Build::Remaster501c) &&
                std::strcmp(name(Build::Remaster501c), "remaster-5.01c") == 0,
            "Remaster 5.01c is recognized");
        require(addresses::rva(Build::Remaster501c, Function::IsAnyMenu) != 0 &&
                addresses::rva(Build::Remaster501c, Function::IsAnyMenu) !=
                    addresses::rva(Build::Remaster501, Function::IsAnyMenu),
            "5.01c has its own address column");
        require(addresses::rva(Build::Unknown, Function::IsAnyMenu) == 0,
            "no engine addresses on unknown builds");
        require(addresses::signature(Build::NextGen404, Function::IsAnyMenu).size == 0,
            "4.04 entries are not signature-checked");
        const auto remaster =
            addresses::signature(Build::Remaster501, Function::IsAnyMenu);
        require(remaster.size != 0, "5.01 entries carry a signature");
        require(addresses::signature_matches(remaster.bytes, remaster),
            "a signature matches its own bytes");
        uint8_t changed[64]{};
        std::memcpy(changed, remaster.bytes, remaster.size);
        changed[remaster.size - 1] ^= 0xFF;
        require(!addresses::signature_matches(changed, remaster),
            "a changed byte fails the signature");
        require(addresses::signature_matches(changed, addresses::Signature{nullptr, 0}),
            "an empty signature always matches");
    }

    if (failures == 0) {
        std::puts("game_build tests passed");
    }
    return failures == 0 ? 0 : 1;
}
