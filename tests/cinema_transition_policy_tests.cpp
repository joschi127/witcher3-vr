#include "cinema_transition_policy.h"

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

using w3vr::cinema_transition::Settings;
using w3vr::cinema_transition::State;
using w3vr::cinema_transition::update;

// One Present every 10 ms keeps the arithmetic readable.
float step(State& state, const Settings& settings, bool panel, uint64_t present,
           bool suppressed = false) {
    return update(state, settings, panel, suppressed, present * 10, present);
}

void test_first_frame_is_not_a_switch() {
    State state{};
    const Settings settings{};
    expect(near(step(state, settings, true, 0), 0.0f),
        "starting in the panel draws no black");
    expect(near(step(state, settings, true, 1), 0.0f),
        "an unchanged view draws no black");
}

void test_entry_cuts_to_black_then_fades_in() {
    State state{};
    const Settings settings{150, 300, 32};
    step(state, settings, false, 0);
    expect(near(step(state, settings, true, 10), 1.0f),
        "switch into the panel is black at once");
    expect(near(step(state, settings, true, 24), 1.0f),
        "black holds for hold_ms");
    // Hold ends at present 25 (150 ms); the fade starts there.
    expect(near(step(state, settings, true, 25), 1.0f),
        "fade starts fully black");
    expect(near(step(state, settings, true, 40), 0.5f),
        "half way through the fade");
    expect(near(step(state, settings, true, 55), 0.0f),
        "fade ends after fade_ms");
    expect(near(step(state, settings, true, 56), 0.0f),
        "no overlay after the fade");
}

void test_exit_holds_for_the_detector_reentry_window() {
    State state{};
    // A short hold_ms: the Present bound has to keep the picture black.
    const Settings settings{50, 300, 32};
    step(state, settings, true, 0);
    expect(near(step(state, settings, false, 100), 1.0f),
        "leaving the panel is black at once");
    expect(near(step(state, settings, false, 120), 1.0f),
        "black holds past hold_ms until the re-entry window has passed");
    expect(near(step(state, settings, false, 131), 1.0f),
        "last held Present");
    const float fade_start = step(state, settings, false, 132);
    expect(fade_start < 1.0f && fade_start > 0.9f,
        "fade starts at the end of the re-entry window");
    // The fade runs from the last black frame (present 131).
    expect(near(step(state, settings, false, 147), 1.0f - 160.0f / 300.0f),
        "fade runs from the end of the hold");
}

void test_short_gameplay_camera_between_cutscenes_stays_black() {
    State state{};
    const Settings settings{150, 300, 32};
    step(state, settings, true, 0);
    // The gameplay camera returns for a moment, then the next cutscene starts:
    // the detector selects the panel again 24 Presents later.
    expect(near(step(state, settings, false, 100), 1.0f), "exit is black");
    for (uint64_t present = 101; present < 126; ++present) {
        expect(near(step(state, settings, false, present), 1.0f),
            "the short VR view stays black");
    }
    expect(near(step(state, settings, true, 126), 1.0f),
        "re-entry restarts the hold from black");
    expect(near(step(state, settings, true, 140), 1.0f),
        "still black during the new hold");
    expect(step(state, settings, true, 160) < 1.0f,
        "the next cutscene fades in");
}

void test_switch_during_fade_restarts_from_black() {
    State state{};
    const Settings settings{150, 300, 32};
    step(state, settings, false, 0);
    step(state, settings, true, 10);
    expect(step(state, settings, true, 40) < 1.0f, "fading");
    expect(near(step(state, settings, false, 41), 1.0f),
        "a switch during the fade goes black again");
}

void test_menus_draw_no_overlay_and_keep_the_view() {
    State state{};
    const Settings settings{150, 300, 32};
    step(state, settings, true, 0);
    expect(near(step(state, settings, false, 10, true), 0.0f),
        "no overlay over a fullscreen menu or loading screen");
    expect(near(step(state, settings, true, 20), 0.0f),
        "same view after the menu is no switch");
    step(state, settings, true, 30, true);
    expect(near(step(state, settings, false, 40), 1.0f),
        "a different view after the menu fades in from black");
}

void test_zero_settings_disable_the_transition() {
    State state{};
    const Settings settings{0, 0, 32};
    step(state, settings, false, 0);
    expect(near(step(state, settings, true, 1), 0.0f),
        "hold 0 and fade 0 turn the transition off");
}

void test_zero_fade_cuts_back_after_the_hold() {
    State state{};
    const Settings settings{150, 0, 0};
    step(state, settings, false, 0);
    expect(near(step(state, settings, true, 10), 1.0f), "black hold");
    expect(near(step(state, settings, true, 25), 0.0f),
        "no fade: the view returns when the hold ends");
}

}  // namespace

int main() {
    test_first_frame_is_not_a_switch();
    test_entry_cuts_to_black_then_fades_in();
    test_exit_holds_for_the_detector_reentry_window();
    test_short_gameplay_camera_between_cutscenes_stays_black();
    test_switch_during_fade_restarts_from_black();
    test_menus_draw_no_overlay_and_keep_the_view();
    test_zero_settings_disable_the_transition();
    test_zero_fade_cuts_back_after_the_hold();
    if (g_failures != 0) {
        std::fprintf(stderr, "%d cinema transition policy check(s) failed\n",
            g_failures);
        return 1;
    }
    std::puts("cinema transition policy tests passed");
    return 0;
}
