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
    // gameplay camera before it can select the panel again. Black stays at
    // least this many Presents (that window plus a margin), so a short return
    // of the gameplay camera between two cutscenes never becomes visible.
    uint32_t exit_hold_presents{32};
};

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
// is compared with the last view before it.
inline float update(State& state,
                    const Settings& settings,
                    bool panel,
                    bool suppressed,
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
        const bool holding = elapsed_ms < settings.hold_ms ||
            (state.exit && elapsed_presents < settings.exit_hold_presents);
        if (holding) {
            state.last_black_ms = now_ms;
            return 1.0f;
        }
        // The fade starts where the hold ended: at hold_ms, or at the last
        // black frame when the Present bound ended it later.
        state.fading = true;
        const uint64_t hold_end_ms = state.change_ms + settings.hold_ms;
        state.fade_start_ms = hold_end_ms > state.last_black_ms
            ? hold_end_ms
            : state.last_black_ms;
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
