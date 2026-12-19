#pragma once

#include <cstdint>

// [FEATURE:CINEMA-TRANSITION-FADE] Black transition between the 3D Cinema
// panel and the normal VR view. The cinema detector switches the view at once,
// and between two consecutive cutscenes the game briefly shows its gameplay
// camera, so the VR view flashed for a moment before the next cutscene went
// back to the panel. The mod cannot see a switch coming, so it cannot fade out
// before it: the policy covers each switch with black at once, keeps the
// picture black until the view has stayed the same for a while, then fades the
// new view in.
namespace w3vr::cinema_transition {

struct Settings {
    // Black time after the last switch before the fade-in starts.
    uint32_t hold_ms{150};
    // Duration of the fade from black to the new view; 0 cuts straight back.
    uint32_t fade_ms{300};
    // After leaving the panel the detector needs 24 Presents without a
    // gameplay camera (cinema_enter_camera_age in dxgi_proxy.cpp) before it
    // can select the panel again. Black stays at least this many Presents,
    // that window plus a margin.
    uint32_t exit_hold_presents{32};
    // After leaving the panel black also stays while the gameplay camera is
    // missing again (the next cutscene has started and the detector is
    // counting towards re-entry), up to this bound.
    uint32_t max_exit_hold_ms{2000};
};

// A frame that arrives long after the last black one (a hitch at a cutscene
// start) starts the fade at most this long before itself, so the fade-in is
// still seen instead of popping in.
inline constexpr uint64_t kMaxFadeStartLagMs = 50;

struct State {
    bool initialized{};
    bool panel{};
    bool active{};
    bool exit{};
    bool fading{};
    uint64_t change_ms{};
    uint64_t change_present{};
    uint64_t fade_start_ms{};
    uint64_t last_black_ms{};
};

inline bool enabled(const Settings& settings) {
    return settings.hold_ms != 0 || settings.fade_ms != 0;
}

// Returns the black opacity (0 = no overlay, 1 = fully black) for this frame.
// `suppressed` frames (fullscreen menus, loading screens) are drawn without an
// overlay and do not update the tracked view, so the first frame after a menu
// is compared with the last view before it. `gameplay_camera_missing` is true
// while the mod has not applied a gameplay camera for a few Presents.
inline float update(State& state,
                    const Settings& settings,
                    bool panel,
                    bool suppressed,
                    bool gameplay_camera_missing,
                    uint64_t now_ms,
                    uint64_t now_present) {
    if (!enabled(settings)) {
        state = {};
        return 0.0f;
    }
    if (suppressed) {
        state.active = false;
        state.fading = false;
        return 0.0f;
    }
    if (!state.initialized) {
        // The first tracked frame is the starting view, not a switch.
        state.initialized = true;
        state.panel = panel;
        return 0.0f;
    }
    if (panel != state.panel) {
        // A switch during the hold or the fade restarts the hold from black.
        state.panel = panel;
        state.active = true;
        state.exit = !panel;
        state.fading = false;
        state.change_ms = now_ms;
        state.change_present = now_present;
        state.last_black_ms = now_ms;
    }
    if (!state.active) {
        return 0.0f;
    }
    if (!state.fading) {
        const uint64_t elapsed_ms =
            now_ms >= state.change_ms ? now_ms - state.change_ms : 0;
        const uint64_t elapsed_presents =
            now_present >= state.change_present
            ? now_present - state.change_present
            : 0;
        const bool exit_holding = state.exit &&
            elapsed_ms < settings.max_exit_hold_ms &&
            (elapsed_presents < settings.exit_hold_presents ||
                gameplay_camera_missing);
        if (elapsed_ms < settings.hold_ms || exit_holding) {
            state.last_black_ms = now_ms;
            return 1.0f;
        }
        // The fade starts where the hold ended: at hold_ms or at the last
        // black frame, but not more than kMaxFadeStartLagMs before now.
        state.fading = true;
        uint64_t fade_start_ms = state.change_ms + settings.hold_ms;
        if (state.last_black_ms > fade_start_ms) {
            fade_start_ms = state.last_black_ms;
        }
        if (now_ms > kMaxFadeStartLagMs &&
            now_ms - kMaxFadeStartLagMs > fade_start_ms) {
            fade_start_ms = now_ms - kMaxFadeStartLagMs;
        }
        state.fade_start_ms = fade_start_ms;
    }
    const uint64_t fade_elapsed_ms = now_ms >= state.fade_start_ms
        ? now_ms - state.fade_start_ms
        : 0;
    if (fade_elapsed_ms >= settings.fade_ms) {
        state.active = false;
        state.fading = false;
        return 0.0f;
    }
    return 1.0f - static_cast<float>(fade_elapsed_ms) /
        static_cast<float>(settings.fade_ms);
}

}  // namespace w3vr::cinema_transition
