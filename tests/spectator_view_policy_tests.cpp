#include "spectator_view_policy.h"

#include <cmath>
#include <cstdio>

namespace {

int g_failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++g_failures;
    }
}

bool near(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}

void test_symmetric_wide_fov_crops_to_target_hfov() {
    // 104 deg x 104 deg symmetric eye on a 16:9 monitor with 90 deg target HFOV.
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    const float half = 52.0f * kDegToRad;
    w3vr::spectator::CropRequest req{};
    req.source_width = 2560;
    req.source_height = 2560;
    req.window_width = 2560;
    req.window_height = 1440;
    req.eye_fov = w3vr::spectator::tangents_from_xr_fov(-half, half, half, -half);
    req.target_hfov_deg = 90.0f;

    const auto out = w3vr::spectator::compute_blit_layout(req);
    expect(!out.clear_background, "fullscreen gameplay crop does not letterbox");
    expect(near(out.ndc_left, -1.0f) && near(out.ndc_right, 1.0f),
        "fullscreen gameplay fills NDC X");
    expect(near(out.ndc_top, 1.0f) && near(out.ndc_bottom, -1.0f),
        "fullscreen gameplay fills NDC Y");

    const float sampled_tan_w = (out.u1 - out.u0) * req.eye_fov.horizontal_span();
    const float sampled_tan_h = (out.v1 - out.v0) * req.eye_fov.vertical_span();
    expect(near(sampled_tan_w, 2.0f, 1e-2f),
        "90 deg target HFOV yields tan_w == 2.0");
    expect(near(sampled_tan_w / sampled_tan_h, 16.0f / 9.0f, 1e-2f),
        "sampled tangent aspect matches 16:9 monitor without distortion");
    expect(near((out.u0 + out.u1) * 0.5f, 0.5f), "symmetric eye crop centered in U");
    expect(near((out.v0 + out.v1) * 0.5f, 0.5f), "symmetric eye crop centered in V");
}

void test_narrow_vd_fov_uses_full_width_and_crops_vertically() {
    // Virtual Desktop reduced FOV (e.g. ~77 deg H x ~66 deg V, 2140x1760) on 16:9.
    w3vr::spectator::CropRequest req{};
    req.source_width = 2140;
    req.source_height = 1760;
    req.window_width = 1920;
    req.window_height = 1080;
    req.eye_fov = {0.80f, 0.80f, 0.658f, 0.658f};
    req.target_hfov_deg = 90.0f;

    const auto out = w3vr::spectator::compute_blit_layout(req);
    expect(near(out.u0, 0.0f) && near(out.u1, 1.0f),
        "narrower VR HFOV uses full horizontal eye width without padding");
    const float sampled_tan_w = (out.u1 - out.u0) * req.eye_fov.horizontal_span();
    const float sampled_tan_h = (out.v1 - out.v0) * req.eye_fov.vertical_span();
    expect(near(sampled_tan_w / sampled_tan_h, 16.0f / 9.0f, 1e-2f),
        "vertical crop matches 16:9 aspect ratio");
}

void test_zero_target_fov_uses_max_undistorted_cover() {
    w3vr::spectator::CropRequest req{};
    req.source_width = 2560;
    req.source_height = 2560;
    req.window_width = 2560;
    req.window_height = 1440;
    req.eye_fov = {1.28f, 1.28f, 1.28f, 1.28f};
    req.target_hfov_deg = 0.0f;

    const auto out = w3vr::spectator::compute_blit_layout(req);
    expect(near(out.u0, 0.0f) && near(out.u1, 1.0f),
        "target_hfov_deg=0 keeps full horizontal FOV");
    expect(near(out.v1 - out.v0, 9.0f / 16.0f, 1e-2f),
        "target_hfov_deg=0 crops vertically to 16:9");
}

void test_asymmetric_fov_centers_on_optical_center() {
    // Right eye with smaller nasal (left) and larger temporal (right) tangent.
    w3vr::spectator::CropRequest req{};
    req.source_width = 2000;
    req.source_height = 2000;
    req.window_width = 1920;
    req.window_height = 1080;
    req.eye_fov = {0.85f, 1.15f, 1.0f, 1.0f};
    req.target_hfov_deg = 70.0f;

    const auto out = w3vr::spectator::compute_blit_layout(req);
    const float optical_cx = 0.85f / 2.0f;  // 0.425
    const float crop_cx = (out.u0 + out.u1) * 0.5f;
    expect(near(crop_cx, optical_cx, 1e-2f),
        "asymmetric eye crop centers on optical center");
    expect(out.u0 >= 0.0f && out.u1 <= 1.0f && out.v0 >= 0.0f && out.v1 <= 1.0f,
        "asymmetric crop stays within [0, 1] UV bounds");
}

void test_subrect_mapping() {
    w3vr::spectator::CropRequest req{};
    req.source_width = 2000;
    req.source_height = 2000;
    req.window_width = 2000;
    req.window_height = 1000;  // 2:1
    req.source_subrect = w3vr::spectator::subrect_from_pixels(200, 100, 1600, 1600, 2000, 2000);
    req.eye_fov = {1.0f, 1.0f, 1.0f, 1.0f};
    req.target_hfov_deg = 0.0f;

    const auto out = w3vr::spectator::compute_blit_layout(req);
    expect(near(out.u0, 0.1f) && near(out.u1, 0.9f), "subrect U bounds preserved");
    expect(near(out.v0, 0.25f) && near(out.v1, 0.65f),
        "subrect V cropped to centered half-height inside [0.05, 0.85]");
}

void test_fullscreen_menu_preserves_full_frame_with_pillarbox() {
    w3vr::spectator::CropRequest req{};
    req.source_width = 2140;
    req.source_height = 1760;
    req.window_width = 2560;
    req.window_height = 1440;
    req.preserve_full_frame = true;

    const auto out = w3vr::spectator::compute_blit_layout(req);
    expect(out.clear_background, "narrow menu on 16:9 monitor enables black pillarbox");
    expect(near(out.u0, 0.0f) && near(out.u1, 1.0f) &&
        near(out.v0, 0.0f) && near(out.v1, 1.0f),
        "menu preserves full source UVs");
    const float expected_scale_x = (2140.0f / 1760.0f) / (2560.0f / 1440.0f);
    expect(near(out.ndc_left, -expected_scale_x) && near(out.ndc_right, expected_scale_x),
        "menu NDC X matches undistorted pillarbox");
    expect(near(out.ndc_top, 1.0f) && near(out.ndc_bottom, -1.0f),
        "menu NDC Y fills monitor height");
}

void test_clamp_helpers() {
    expect(w3vr::spectator::clamp_spectator_eye(-1) == 0, "negative eye clamps to left (0)");
    expect(w3vr::spectator::clamp_spectator_eye(0) == 0, "eye 0 stays left");
    expect(w3vr::spectator::clamp_spectator_eye(1) == 1, "eye 1 stays right");
    expect(w3vr::spectator::clamp_spectator_eye(2) == 1, "eye > 1 clamps to right (1)");
    expect(near(w3vr::spectator::clamp_target_hfov_deg(0.0f), 0.0f), "0 FOV stays 0");
    expect(near(w3vr::spectator::clamp_target_hfov_deg(-10.0f), 0.0f), "negative FOV becomes 0");
    expect(near(w3vr::spectator::clamp_target_hfov_deg(20.0f), 40.0f), "low FOV clamps to 40");
    expect(near(w3vr::spectator::clamp_target_hfov_deg(180.0f), 140.0f), "high FOV clamps to 140");
    expect(w3vr::spectator::clamp_spectator_hud_mode(-1) == 0, "negative hud mode clamps to 0");
    expect(w3vr::spectator::clamp_spectator_hud_mode(0) == 0, "hud mode 0 stays Off");
    expect(w3vr::spectator::clamp_spectator_hud_mode(1) == 1, "hud mode 1 stays Fixed2D");
    expect(w3vr::spectator::clamp_spectator_hud_mode(2) == 2, "hud mode 2 stays VrHud");
    expect(w3vr::spectator::clamp_spectator_hud_mode(9) == 2, "hud mode > 2 clamps to 2");
}

void test_hud_overlay_layout_fits_undistorted() {
    const auto out = w3vr::spectator::compute_hud_overlay_layout(2140, 1760, 1920, 1080);
    expect(!out.clear_background, "HUD overlay never clears background");
    const float expected_scale_x = (2140.0f / 1760.0f) / (1920.0f / 1080.0f);
    expect(near(out.ndc_left, -expected_scale_x) && near(out.ndc_right, expected_scale_x),
        "HUD overlay NDC X matches undistorted fit");
    expect(near(out.ndc_top, 1.0f) && near(out.ndc_bottom, -1.0f),
        "HUD overlay NDC Y fills monitor height");
}

}  // namespace

int main() {
    test_symmetric_wide_fov_crops_to_target_hfov();
    test_narrow_vd_fov_uses_full_width_and_crops_vertically();
    test_zero_target_fov_uses_max_undistorted_cover();
    test_asymmetric_fov_centers_on_optical_center();
    test_subrect_mapping();
    test_fullscreen_menu_preserves_full_frame_with_pillarbox();
    test_clamp_helpers();
    test_hud_overlay_layout_fits_undistorted();

    if (g_failures != 0) {
        std::fprintf(stderr, "spectator_view_policy_tests: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("spectator_view_policy_tests: all passed\n");
    return 0;
}
