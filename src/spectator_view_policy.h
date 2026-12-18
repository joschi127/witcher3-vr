#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace w3vr::spectator {

struct EyeFovTangents {
    float left{0.0f};   // Positive magnitude: -tan(angleLeft)
    float right{0.0f};  // Positive magnitude:  tan(angleRight)
    float up{0.0f};     // Positive magnitude:  tan(angleUp)
    float down{0.0f};   // Positive magnitude: -tan(angleDown)

    bool valid() const {
        return std::isfinite(left) && std::isfinite(right) &&
            std::isfinite(up) && std::isfinite(down) &&
            (left + right) > 1e-4f && (up + down) > 1e-4f &&
            left >= 0.0f && right >= 0.0f && up >= 0.0f && down >= 0.0f;
    }

    float horizontal_span() const { return left + right; }
    float vertical_span() const { return up + down; }
};

struct SourceSubRect {
    float u0{0.0f};
    float v0{0.0f};
    float u1{1.0f};
    float v1{1.0f};

    bool valid() const {
        return std::isfinite(u0) && std::isfinite(v0) &&
            std::isfinite(u1) && std::isfinite(v1) &&
            u1 > u0 && v1 > v0;
    }
};

struct CropRequest {
    uint32_t source_width{0};
    uint32_t source_height{0};
    uint32_t window_width{0};
    uint32_t window_height{0};
    SourceSubRect source_subrect{};
    EyeFovTangents eye_fov{};
    // Target horizontal FOV in degrees for desktop display.
    // 0 means widest undistorted cover crop (no extra zoom beyond aspect match).
    float target_hfov_deg{90.0f};
    // When true (2D fullscreen menus / loading videos), fit the full source
    // without cropping so UI edges remain visible, using letterboxing/pillarboxing.
    bool preserve_full_frame{false};
};

struct BlitLayout {
    // Source UV rectangle inside the cached eye texture.
    float u0{0.0f};
    float v0{0.0f};
    float u1{1.0f};
    float v1{1.0f};
    // Destination quad in NDC ([-1, 1] x [-1, 1], +Y up).
    float ndc_left{-1.0f};
    float ndc_top{1.0f};
    float ndc_right{1.0f};
    float ndc_bottom{-1.0f};
    // True when the destination quad does not cover the full render target and
    // the backbuffer should be cleared to black first.
    bool clear_background{false};
};

inline EyeFovTangents tangents_from_xr_fov(
    float angle_left, float angle_right, float angle_up, float angle_down) {
    EyeFovTangents result{};
    if (!std::isfinite(angle_left) || !std::isfinite(angle_right) ||
        !std::isfinite(angle_up) || !std::isfinite(angle_down)) {
        return result;
    }
    const float tan_l = -std::tan(angle_left);
    const float tan_r = std::tan(angle_right);
    const float tan_u = std::tan(angle_up);
    const float tan_d = -std::tan(angle_down);
    if (tan_l < 0.0f || tan_r < 0.0f || tan_u < 0.0f || tan_d < 0.0f) {
        return result;
    }
    result.left = tan_l;
    result.right = tan_r;
    result.up = tan_u;
    result.down = tan_d;
    return result;
}

inline SourceSubRect subrect_from_pixels(
    int32_t offset_x, int32_t offset_y,
    int32_t extent_width, int32_t extent_height,
    uint32_t texture_width, uint32_t texture_height) {
    SourceSubRect rect{};
    if (texture_width == 0 || texture_height == 0 ||
        extent_width <= 0 || extent_height <= 0) {
        return rect;
    }
    const float inv_w = 1.0f / static_cast<float>(texture_width);
    const float inv_h = 1.0f / static_cast<float>(texture_height);
    const float u0 = std::clamp(static_cast<float>(offset_x) * inv_w, 0.0f, 1.0f);
    const float v0 = std::clamp(static_cast<float>(offset_y) * inv_h, 0.0f, 1.0f);
    const float u1 = std::clamp(
        static_cast<float>(offset_x + extent_width) * inv_w, 0.0f, 1.0f);
    const float v1 = std::clamp(
        static_cast<float>(offset_y + extent_height) * inv_h, 0.0f, 1.0f);
    if (u1 > u0 + 1e-5f && v1 > v0 + 1e-5f) {
        rect.u0 = u0;
        rect.v0 = v0;
        rect.u1 = u1;
        rect.v1 = v1;
    }
    return rect;
}

inline int clamp_spectator_eye(int eye) {
    return eye <= 0 ? 0 : 1;
}

enum class HudMode : int {
    Off = 0,
    Fixed2D = 1,
    VrHud = 2,
};

inline int clamp_spectator_hud_mode(int mode) {
    if (mode <= 0) return 0;
    if (mode >= 2) return 2;
    return 1;
}

inline BlitLayout compute_hud_overlay_layout(
    uint32_t hud_width, uint32_t hud_height,
    uint32_t window_width, uint32_t window_height) {
    BlitLayout out{};
    out.clear_background = false;
    if (hud_width == 0 || hud_height == 0 ||
        window_width == 0 || window_height == 0) {
        return out;
    }
    const float hud_aspect =
        static_cast<float>(hud_width) / static_cast<float>(hud_height);
    const float window_aspect =
        static_cast<float>(window_width) / static_cast<float>(window_height);
    if (std::fabs(hud_aspect - window_aspect) > 1e-3f) {
        if (hud_aspect < window_aspect) {
            const float scale_x = hud_aspect / window_aspect;
            out.ndc_left = -scale_x;
            out.ndc_right = scale_x;
        } else {
            const float scale_y = window_aspect / hud_aspect;
            out.ndc_top = scale_y;
            out.ndc_bottom = -scale_y;
        }
    }
    return out;
}

inline float clamp_target_hfov_deg(float fov_deg) {
    if (!std::isfinite(fov_deg) || fov_deg <= 0.0f) {
        return 0.0f;
    }
    return std::clamp(fov_deg, 40.0f, 140.0f);
}

inline BlitLayout compute_blit_layout(const CropRequest& req) {
    BlitLayout out{};
    const SourceSubRect sub = req.source_subrect.valid()
        ? req.source_subrect
        : SourceSubRect{0.0f, 0.0f, 1.0f, 1.0f};
    out.u0 = sub.u0;
    out.v0 = sub.v0;
    out.u1 = sub.u1;
    out.v1 = sub.v1;

    if (req.source_width == 0 || req.source_height == 0 ||
        req.window_width == 0 || req.window_height == 0) {
        return out;
    }

    const float window_aspect =
        static_cast<float>(req.window_width) / static_cast<float>(req.window_height);
    const float active_src_w = static_cast<float>(req.source_width) * (sub.u1 - sub.u0);
    const float active_src_h = static_cast<float>(req.source_height) * (sub.v1 - sub.v0);
    if (active_src_w <= 1.0f || active_src_h <= 1.0f || window_aspect <= 1e-4f) {
        return out;
    }
    const float source_aspect = active_src_w / active_src_h;

    if (req.preserve_full_frame) {
        // Undistorted fit inside the desktop window without cropping UI edges.
        if (std::fabs(source_aspect - window_aspect) > 1e-3f) {
            if (source_aspect < window_aspect) {
                const float scale_x = source_aspect / window_aspect;
                out.ndc_left = -scale_x;
                out.ndc_right = scale_x;
                out.clear_background = true;
            } else {
                const float scale_y = window_aspect / source_aspect;
                out.ndc_top = scale_y;
                out.ndc_bottom = -scale_y;
                out.clear_background = true;
            }
        }
        return out;
    }

    // Gameplay / cinema fullscreen undistorted crop.
    EyeFovTangents fov = req.eye_fov;
    if (!fov.valid()) {
        // Synthesize symmetric tangents matching the active pixel aspect ratio
        // (horizontal span = 2.0 corresponds to 90 deg HFOV).
        fov.left = 1.0f;
        fov.right = 1.0f;
        const float half_v = 1.0f / source_aspect;
        fov.up = half_v;
        fov.down = half_v;
    }

    const float tan_w = fov.horizontal_span();
    const float tan_h = fov.vertical_span();
    const float cx = fov.left / tan_w;
    const float cy = fov.up / tan_h;

    const float clamped_target = clamp_target_hfov_deg(req.target_hfov_deg);
    float want_tan_w = tan_w;
    if (clamped_target > 0.0f) {
        constexpr float kPi = 3.14159265358979323846f;
        const float target_tan_w = 2.0f * std::tan(clamped_target * 0.5f * (kPi / 180.0f));
        want_tan_w = std::min(tan_w, target_tan_w);
    }

    float want_tan_h = want_tan_w / window_aspect;
    if (want_tan_h > tan_h) {
        want_tan_h = tan_h;
        want_tan_w = std::min(tan_w, want_tan_h * window_aspect);
    }

    const float frac_u = std::clamp(want_tan_w / tan_w, 0.05f, 1.0f);
    const float frac_v = std::clamp(want_tan_h / tan_h, 0.05f, 1.0f);

    const float local_u0 = std::clamp(cx - frac_u * 0.5f, 0.0f, 1.0f - frac_u);
    const float local_u1 = local_u0 + frac_u;
    const float local_v0 = std::clamp(cy - frac_v * 0.5f, 0.0f, 1.0f - frac_v);
    const float local_v1 = local_v0 + frac_v;

    out.u0 = sub.u0 + local_u0 * (sub.u1 - sub.u0);
    out.u1 = sub.u0 + local_u1 * (sub.u1 - sub.u0);
    out.v0 = sub.v0 + local_v0 * (sub.v1 - sub.v0);
    out.v1 = sub.v0 + local_v1 * (sub.v1 - sub.v0);
    return out;
}

}  // namespace w3vr::spectator
