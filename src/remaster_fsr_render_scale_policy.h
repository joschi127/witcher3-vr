#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace w3vr::remaster_fsr_render_scale {

constexpr float kMinimumRenderScale = 0.50f;
constexpr float kMaximumRenderScale = 1.00f;

// Normalizes [engine] remaster_fsr_render_scale: 0 or non-positive/non-finite
// disables the override (game FSR quality preset unchanged); positive values
// are clamped to [0.50, 1.00].
inline float normalize_render_scale(float requested_scale) {
    if (!std::isfinite(requested_scale) || requested_scale <= 0.0f) {
        return 0.0f;
    }
    return std::clamp(
        requested_scale, kMinimumRenderScale, kMaximumRenderScale);
}

inline bool is_override_active(float requested_scale) {
    return normalize_render_scale(requested_scale) > 0.0f;
}

// Per-dimension FSR upscale ratio (display / render = 1 / scale).
inline float upscale_ratio_from_scale(float requested_scale) {
    const float scale = normalize_render_scale(requested_scale);
    if (scale <= 0.0f) {
        return 1.0f;
    }
    return 1.0f / scale;
}

// Even-aligned render dimension derived from display_dim * scale, clamped to
// [2, display_dim] (keeping even alignment).
inline uint32_t scaled_even_dimension(uint32_t display_dim, float requested_scale) {
    if (display_dim < 2u) {
        return display_dim;
    }
    const float scale = normalize_render_scale(requested_scale);
    if (scale <= 0.0f || scale >= kMaximumRenderScale) {
        return display_dim;
    }
    const double raw =
        static_cast<double>(display_dim) * static_cast<double>(scale);
    const int64_t rounded_even =
        static_cast<int64_t>(std::llround(raw * 0.5)) * 2;
    const int64_t max_even = static_cast<int64_t>(display_dim & ~1u);
    const int64_t clamped = std::clamp<int64_t>(rounded_even, 2, max_even);
    return static_cast<uint32_t>(clamped);
}

} // namespace w3vr::remaster_fsr_render_scale
