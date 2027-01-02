#pragma once

// [FEATURE:GPU-PASS-PROFILE] Pass categories and accumulation for the GPU pass
// profile ([perf] gpu_pass_profile). A pipeline's category comes from its
// render-target signature at creation; the profiler writes a GPU timestamp into
// the engine's command list whenever the category of the bound pipeline changes,
// so each segment between two timestamps is charged to one category.

#include <array>
#include <cstddef>
#include <cstdint>

namespace w3vr::gpu_pass_profile {

enum class Category : uint8_t {
    Other,        // graphics pipelines that fit no class below
    Compute,
    ShadowDepth,  // depth only, D16 or D32 (shadow maps)
    SceneDepth,   // depth only on the scene depth target (D32S8)
    GBuffer,      // 4 RTs RGBA8 x3 + RGBA16F on D32S8
    Decal,        // 1 or 3 RTs RGBA8 on D32S8
    SceneHdr,     // RT0 RGBA16F on D32S8 (forward, sky, water, light volumes)
    Ui,           // D24S8
    Post,         // colour targets without depth (fullscreen passes)
    Count
};
constexpr size_t kCategoryCount = static_cast<size_t>(Category::Count);

// DXGI_FORMAT values, kept numeric so the header needs no Windows headers.
constexpr uint32_t kFormatUnknown = 0;
constexpr uint32_t kFormatRgba16Float = 10;
constexpr uint32_t kFormatD32S8 = 20;
constexpr uint32_t kFormatRgba8Unorm = 28;
constexpr uint32_t kFormatRgba8UnormSrgb = 29;
constexpr uint32_t kFormatD32 = 40;
constexpr uint32_t kFormatD24S8 = 45;
constexpr uint32_t kFormatD16 = 55;

inline const char* name(Category category) {
    switch (category) {
    case Category::Compute: return "compute";
    case Category::ShadowDepth: return "shadow_depth";
    case Category::SceneDepth: return "scene_depth";
    case Category::GBuffer: return "gbuffer";
    case Category::Decal: return "decal";
    case Category::SceneHdr: return "scene_hdr";
    case Category::Ui: return "ui";
    case Category::Post: return "post";
    default: return "other";
    }
}

constexpr bool is_rgba8(uint32_t format) {
    return format == kFormatRgba8Unorm || format == kFormatRgba8UnormSrgb;
}

// |rtv_formats| holds RTVFormats[0..7], eight bits each.
constexpr Category classify_graphics(
    uint32_t rt_count, uint32_t dsv_format, uint32_t samples, uint64_t rtv_formats) {
    const auto rt = [rtv_formats](uint32_t index) {
        return static_cast<uint32_t>((rtv_formats >> (index * 8)) & 0xFFu);
    };
    if (rt_count == 0) {
        if (dsv_format == kFormatD16 || dsv_format == kFormatD32) {
            return Category::ShadowDepth;
        }
        if (dsv_format == kFormatD32S8) {
            return Category::SceneDepth;
        }
        return Category::Other;
    }
    if (dsv_format == kFormatD24S8) {
        return Category::Ui;
    }
    if (dsv_format == kFormatUnknown) {
        return Category::Post;
    }
    if (dsv_format != kFormatD32S8 || samples != 1) {
        return Category::Other;
    }
    if (rt_count == 4 && is_rgba8(rt(0)) && is_rgba8(rt(1)) && is_rgba8(rt(2)) &&
        rt(3) == kFormatRgba16Float) {
        return Category::GBuffer;
    }
    if (rt_count == 1 || rt_count == 3) {
        bool all_rgba8 = true;
        for (uint32_t index = 0; index < rt_count; ++index) {
            all_rgba8 = all_rgba8 && is_rgba8(rt(index));
        }
        if (all_rgba8) {
            return Category::Decal;
        }
    }
    if (rt(0) == kFormatRgba16Float) {
        return Category::SceneHdr;
    }
    return Category::Other;
}

// GPU milliseconds per category, split by the parity of the Present during
// which the list was recorded (the engine presents once per eye, so the two
// parities are the two renders of an eye pair).
struct Window {
    std::array<std::array<double, kCategoryCount>, 2> ms{};
    std::array<std::array<uint64_t, kCategoryCount>, 2> segments{};
    uint64_t rejected{};

    // Rejects segments whose timestamps are missing, stale or out of order.
    bool add(uint32_t parity, Category category, uint64_t begin_tick, uint64_t end_tick,
        uint64_t ticks_per_second, double max_segment_ms = 100.0) {
        if (begin_tick == 0 || end_tick < begin_tick || ticks_per_second == 0 ||
            category >= Category::Count) {
            ++rejected;
            return false;
        }
        const double segment_ms = 1000.0 * static_cast<double>(end_tick - begin_tick) /
            static_cast<double>(ticks_per_second);
        if (segment_ms > max_segment_ms) {
            ++rejected;
            return false;
        }
        const auto index = static_cast<size_t>(category);
        ms[parity & 1u][index] += segment_ms;
        ++segments[parity & 1u][index];
        return true;
    }

    double total(uint32_t parity) const {
        double sum = 0.0;
        for (const double value : ms[parity & 1u]) {
            sum += value;
        }
        return sum;
    }
};

}  // namespace w3vr::gpu_pass_profile
