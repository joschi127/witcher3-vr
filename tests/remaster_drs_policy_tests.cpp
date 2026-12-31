#include "remaster_drs_policy.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <limits>

namespace {

using namespace w3vr::remaster_drs;

constexpr double kPeriod90 = 1000.0 / 90.0;

bool near(double lhs, double rhs, double tolerance = 0.0005) {
    return std::fabs(lhs - rhs) <= tolerance;
}

// Feeds |pairs| pairs of a constant load at |hz| and counts scale changes.
int feed(Controller& controller, double load, int pairs, double hz = 90.0) {
    int changes = 0;
    for (int i = 0; i < pairs; ++i) {
        const double period = 1000.0 / hz;
        changes += controller.observe(load * period, period, 1.0 / hz, controller.scale()) ? 1 : 0;
    }
    return changes;
}

void test_range() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    assert(!normalize_range(0.0f, 1.0f).enabled());
    assert(!normalize_range(-0.5f, 1.0f).enabled());
    assert(!normalize_range(nan, 1.0f).enabled());
    assert(!normalize_range(infinity, 1.0f).enabled());
    assert(!ScaleRange{}.enabled());

    const ScaleRange normal = normalize_range(0.85f, 1.0f);
    assert(normal.enabled() && near(normal.min_scale, 0.85) && near(normal.max_scale, 1.0));
    assert(near(normalize_range(0.20f, 1.0f).min_scale, 0.50));
    assert(near(normalize_range(0.99f, 1.0f).min_scale, 0.95));
    // An unset or broken maximum is 1.00; the maximum never goes below the minimum.
    assert(near(normalize_range(0.75f, 0.0f).max_scale, 1.0));
    assert(near(normalize_range(0.75f, nan).max_scale, 1.0));
    assert(near(normalize_range(0.75f, 1.5f).max_scale, 1.0));
    const ScaleRange inverted = normalize_range(0.75f, 0.60f);
    assert(near(inverted.max_scale, 0.75) && !inverted.enabled());
    assert(!normalize_range(0.75f, 0.75f).enabled());
    assert(normalize_range(0.65f, 0.90f).enabled());
}

void test_steps() {
    const ScaleRange range = normalize_range(0.85f, 1.0f);
    assert(step_count(range) == 4);
    assert(near(step_scale(range, 0), 1.00) && near(step_scale(range, 1), 0.95) &&
        near(step_scale(range, 2), 0.90) && near(step_scale(range, 3), 0.85));
    assert(near(step_scale(range, -1), 1.00) && near(step_scale(range, 99), 0.85));
    assert(step_count(normalize_range(0.75f, 1.0f)) == 6);
    assert(step_count(normalize_range(0.65f, 1.0f)) == 8);
    assert(step_count(normalize_range(0.50f, 1.0f)) == 11);
    // A range that is no multiple of 5 % ends with a shorter step.
    const ScaleRange odd = normalize_range(0.87f, 1.0f);
    assert(step_count(odd) == 4 && near(step_scale(odd, 2), 0.90) &&
        near(step_scale(odd, 3), 0.87));
    assert(step_count(ScaleRange{}) == 1 && near(step_scale(ScaleRange{}, 3), 1.0));
}

void test_display_period() {
    assert(near(display_period_ms(0), kPeriod90));
    assert(near(display_period_ms(-1), kPeriod90));
    assert(near(display_period_ms(1), kPeriod90));
    assert(near(display_period_ms(1'000'000'000), kPeriod90));
    assert(near(display_period_ms(13'888'889), 1000.0 / 72.0));
    assert(near(display_period_ms(12'500'000), 1000.0 / 80.0));
    assert(near(display_period_ms(11'111'111), kPeriod90));
    assert(near(display_period_ms(8'333'333), 1000.0 / 120.0));
    assert(near(display_period_ms(4'166'667), 1000.0 / 240.0));
}

void test_shortest_display_period() {
    constexpr int64_t k90 = 11'111'111;
    constexpr int64_t k45 = 22'222'222;
    constexpr int kStable = DisplayPeriodTracker::kStableReports;
    const auto feed_period = [](DisplayPeriodTracker& tracker, int64_t period, int count) {
        double result = 0.0;
        for (int i = 0; i < count; ++i) {
            result = tracker.observe(period);
        }
        return result;
    };
    {
        // A doubled period during motion smoothing does not change the budget.
        DisplayPeriodTracker tracker;
        assert(near(tracker.period_ms(), kPeriod90));
        assert(near(feed_period(tracker, k90, kStable), kPeriod90));
        assert(near(feed_period(tracker, k45, 5000), kPeriod90));
        // Nor do unusable reports.
        assert(near(feed_period(tracker, 0, 5000), kPeriod90));
    }
    {
        // Started doubled: the first shorter stable period takes over.
        DisplayPeriodTracker tracker;
        assert(near(feed_period(tracker, k45, 500), 2.0 * kPeriod90));
        assert(near(feed_period(tracker, k90, kStable - 1), 2.0 * kPeriod90));
        assert(near(feed_period(tracker, k90, 1), kPeriod90));
    }
    {
        // Single short values do not stick, however often they come.
        DisplayPeriodTracker tracker;
        feed_period(tracker, k90, kStable);
        for (int i = 0; i < 200; ++i) {
            assert(near(tracker.observe(5'000'000), kPeriod90));
            assert(near(tracker.observe(k90), kPeriod90));
        }
    }
    {
        // Jitter counts as the same period.
        DisplayPeriodTracker tracker;
        for (int i = 0; i < 500; ++i) {
            assert(near(tracker.observe(k90 + (i % 3 - 1) * 50'000), kPeriod90, 0.12));
        }
        assert(near(feed_period(tracker, k45, 500), kPeriod90, 0.12));
    }
    {
        // An unpaced runtime (0) is 90 Hz and does not count as measured.
        DisplayPeriodTracker tracker;
        assert(near(feed_period(tracker, 0, 500), kPeriod90));
        assert(near(feed_period(tracker, 13'888'889, 1), 1000.0 / 72.0));
        assert(near(feed_period(tracker, 13'888'889, 500), 1000.0 / 72.0));
    }
}

void test_drop() {
    const ScaleRange range = normalize_range(0.85f, 1.0f);
    {
        Controller controller(range);
        assert(near(controller.scale(), 1.0));
        assert(feed(controller, 0.90, 2) == 0);
        assert(feed(controller, 0.90, 1) == 1 && near(controller.scale(), 0.95));
    }
    {
        // Slow pairs must be consecutive.
        Controller controller(range);
        for (int i = 0; i < 100; ++i) {
            assert(feed(controller, 0.95, 2) == 0);
            assert(feed(controller, 0.80, 1) == 0);
        }
        assert(near(controller.scale(), 1.0));
    }
    {
        // A missed period drops sooner and by two steps.
        Controller controller(range);
        assert(feed(controller, 1.20, 1) == 0);
        assert(feed(controller, 1.20, 1) == 1 && near(controller.scale(), 0.90));
        // Settling pairs are ignored, then it reaches the minimum and stays.
        assert(feed(controller, 1.20, 3) == 0);
        assert(feed(controller, 1.20, 2) == 1 && near(controller.scale(), 0.85));
        assert(feed(controller, 1.20, 200) == 0 && near(controller.scale(), 0.85));
    }
    {
        // The budget follows the display: 10 ms fits 72 Hz, not 90 Hz.
        Controller at_72(range);
        Controller at_90(range);
        for (int i = 0; i < 30; ++i) {
            at_72.observe(10.0, 1000.0 / 72.0, 1.0 / 72.0, at_72.scale());
            at_90.observe(10.0, kPeriod90, 1.0 / 90.0, at_90.scale());
        }
        assert(near(at_72.scale(), 1.0) && at_90.scale() < 1.0f);
    }
}

void test_rise_and_hysteresis() {
    const ScaleRange range = normalize_range(0.75f, 1.0f);
    {
        Controller controller(range);
        assert(feed(controller, 0.90, 3) == 1 && near(controller.scale(), 0.95));
        // Three settling pairs, then two seconds of headroom.
        assert(feed(controller, 0.60, 3 + 178) == 0);
        assert(feed(controller, 0.60, 4) == 1 && near(controller.scale(), 1.0));
        assert(feed(controller, 0.60, 1000) == 0);
    }
    {
        // Between the thresholds nothing changes, in either direction.
        Controller controller(range);
        feed(controller, 0.90, 3);
        assert(feed(controller, 0.80, 5000) == 0 && near(controller.scale(), 0.95));
    }
    {
        // One pair without headroom restarts the wait.
        Controller controller(range);
        feed(controller, 0.90, 3);
        for (int i = 0; i < 20; ++i) {
            assert(feed(controller, 0.60, 150) == 0);
            assert(feed(controller, 0.80, 1) == 0);
        }
        assert(near(controller.scale(), 0.95));
    }
    {
        // A long hitch does not count as seconds of headroom.
        Controller controller(range);
        feed(controller, 0.90, 3);
        feed(controller, 0.80, 3);
        assert(!controller.observe(5.0, kPeriod90, 30.0, controller.scale()));
        assert(near(controller.scale(), 0.95));
    }
    {
        // A step that never fits is tried less and less often.
        Controller controller(range);
        int changes = 0;
        for (int i = 0; i < 90 * 120; ++i) {
            const double load = controller.scale() > 0.97f ? 0.90 : 0.70;
            changes += controller.observe(
                load * kPeriod90, kPeriod90, 1.0 / 90.0, controller.scale()) ? 1 : 0;
        }
        // Without the longer waits this would be about 115 changes.
        assert(changes >= 4 && changes <= 24);
        assert(near(controller.rise_delay_seconds(), 16.0));
        // Once a rise holds, the normal delay returns.
        feed(controller, 0.60, 90 * 40);
        assert(near(controller.scale(), 1.0));
        assert(near(controller.rise_delay_seconds(), 2.0));
    }
}

void test_ignored_samples() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const ScaleRange range = normalize_range(0.85f, 1.0f);
    Controller controller(range);
    for (int i = 0; i < 50; ++i) {
        // Pairs rendered with another scale, and unusable times.
        assert(!controller.observe(20.0, kPeriod90, 0.011, 0.85f));
        assert(!controller.observe(nan, kPeriod90, 0.011, 1.0f));
        assert(!controller.observe(0.0, kPeriod90, 0.011, 1.0f));
        assert(!controller.observe(20.0, 0.0, 0.011, 1.0f));
    }
    assert(near(controller.scale(), 1.0));
    Controller disabled(ScaleRange{});
    assert(feed(disabled, 2.0, 100) == 0 && near(disabled.scale(), 1.0));
}

void test_test_scale() {
    const ScaleRange range = normalize_range(0.85f, 1.0f);
    const double expected[] = {1.0, 0.95, 0.90, 0.85, 0.90, 0.95, 1.0, 0.95};
    for (uint64_t step = 0; step < 8; ++step) {
        for (uint64_t pair = 0; pair < 10; ++pair) {
            assert(near(test_scale(range, step * 10 + pair, 10), expected[step]));
        }
    }
    assert(near(test_scale(range, 12345, 0), 1.0));
    assert(near(test_scale(ScaleRange{}, 12345, 10), 1.0));
}

void test_engine_percentage() {
    assert(near(engine_percentage(1.00f, 0.5f), 1.0));
    assert(near(engine_percentage(0.85f, 0.5f), 0.7));
    assert(near(engine_percentage(0.75f, 0.5f), 0.5));
    assert(near(engine_percentage(0.50f, 0.5f), 0.0));
    assert(near(engine_percentage(0.40f, 0.5f), 0.0));
    assert(near(engine_percentage(1.20f, 0.5f), 1.0));
    assert(near(engine_percentage(0.80f, 0.6f), 0.5));
    // Unusable inputs mean full size, never the minimum.
    assert(near(engine_percentage(0.85f, 1.0f), 1.0));
    assert(near(engine_percentage(0.85f, -0.1f), 1.0));
    assert(near(engine_percentage(std::numeric_limits<float>::quiet_NaN(), 0.5f), 1.0));
    assert(near(engine_minimum_scale(1070, 2140), 0.5));
    assert(engine_minimum_scale(0, 2140) == 0.0f && engine_minimum_scale(1070, 0) == 0.0f &&
        engine_minimum_scale(2140, 1070) == 0.0f);
}

void test_engine_minimum_clamp() {
    const ScaleRange configured = normalize_range(0.65f, 1.0f);
    // Not known yet, or below the configured minimum: unchanged.
    assert(near(clamp_to_engine_minimum(configured, 0.0f).min_scale, 0.65));
    assert(near(clamp_to_engine_minimum(configured, 0.5f).min_scale, 0.65));
    assert(near(clamp_to_engine_minimum(
        configured, std::numeric_limits<float>::quiet_NaN()).min_scale, 0.65));
    // A higher engine minimum: every remaining step changes the size.
    const ScaleRange clamped = clamp_to_engine_minimum(configured, 0.75f);
    assert(clamped.enabled() && near(clamped.min_scale, 0.75) && near(clamped.max_scale, 1.0));
    assert(step_count(clamped) == 6);
    for (int step = 1; step < step_count(clamped); ++step) {
        assert(engine_percentage(step_scale(clamped, step), 0.75f) <
            engine_percentage(step_scale(clamped, step - 1), 0.75f));
    }
    // A range completely below it becomes the fixed minimum.
    const ScaleRange below = clamp_to_engine_minimum(normalize_range(0.55f, 0.70f), 0.75f);
    assert(!below.enabled() && near(below.max_scale, 0.75) && near(step_scale(below, 5), 0.75));
    assert(!clamp_to_engine_minimum(ScaleRange{}, 0.75f).enabled());

    // The running controller takes the new limits over.
    Controller controller(configured);
    assert(near(controller.scale(), 1.0));
    controller.set_range(clamped);
    assert(near(controller.scale(), 1.0));
    feed(controller, 1.20, 200);
    assert(near(controller.scale(), 0.75));
    assert(feed(controller, 1.20, 200) == 0);
    // At a scale the new range does not have, it continues inside the range.
    Controller low(configured);
    feed(low, 1.20, 200);
    assert(near(low.scale(), 0.65));
    low.set_range(clamped);
    assert(near(low.scale(), 0.75));
    low.set_range(configured);
    assert(near(low.scale(), 0.75));
    // One step up takes the normal wait: no steps without an effect.
    assert(feed(low, 0.60, 3 + 185) == 1 && near(low.scale(), 0.80));
    // The same limits do not disturb a run of slow pairs.
    Controller running(configured);
    assert(feed(running, 0.90, 2) == 0);
    running.set_range(configured);
    assert(feed(running, 0.90, 1) == 1);
}

using Decision = PairWindow::Decision;

void test_pair_window_two_presents() {
    // Eye, Present, eye, Present: one sample per pair, never one per Present.
    PairWindow window;
    int samples = 0;
    for (uint64_t pair = 1; pair <= 50; ++pair) {
        const int first_eye = static_cast<int>(pair % 2);
        window.on_eye(pair, 1, first_eye, 0.95f);
        assert(window.on_present() == Decision::KeepOpen);
        window.on_eye(pair, 1, 1 - first_eye, 0.95f);
        assert(window.on_present() == Decision::Sample);
        assert(window.pairs() == 1 && near(window.scale(), 0.95));
        window.reset();
        ++samples;
    }
    assert(samples == 50);

    // The GPU time of such a window is composite + eye + eye. A 12 ms pair at
    // 90 Hz is above the period and has to lower the scale.
    Controller controller(normalize_range(0.85f, 1.0f));
    const uint64_t render_us[] = {5'500, 5'500};  // per eye
    constexpr uint64_t kCompositeUs = 1'000;
    uint64_t now = 0;
    TickInterval intervals[8]{};
    size_t count = 0;
    const auto submit = [&](uint64_t duration) {
        intervals[count++] = {now, now + duration};
        now += duration + 100;
    };
    for (uint64_t pair = 1; pair <= 3; ++pair) {
        for (int eye = 0; eye < 2; ++eye) {
            window.on_eye(pair, 1, eye, controller.scale());
            submit(render_us[eye]);
            if (window.on_present() == Decision::Sample) {
                const double gpu_ms = static_cast<double>(busy_ticks(intervals, count)) /
                    1000.0 / window.pairs();
                // The very first window has no composite of a previous pair.
                assert(near(gpu_ms, pair == 1 ? 11.0 : 12.0));
                controller.observe(gpu_ms, kPeriod90, kPeriod90 / 1000.0, window.scale());
                window.reset();
                count = 0;
                submit(kCompositeUs);
            }
        }
    }
    assert(near(controller.scale(), 0.90));
}

void test_pair_window_incomplete() {
    {
        // The second eye never arrives and the next pair follows: discarded at
        // that pair's end, then the windows are back in step.
        PairWindow window;
        window.on_eye(1, 1, 0, 1.0f);
        assert(window.on_present() == Decision::KeepOpen);
        window.on_eye(2, 1, 0, 1.0f);
        assert(window.on_present() == Decision::KeepOpen);
        window.on_eye(2, 1, 1, 1.0f);
        assert(window.on_present() == Decision::Discard);
        window.reset();
        window.on_eye(3, 1, 0, 1.0f);
        assert(window.on_present() == Decision::KeepOpen);
        window.on_eye(3, 1, 1, 1.0f);
        assert(window.on_present() == Decision::Sample && window.pairs() == 1);
    }
    {
        // Nothing follows (a menu opened): the window ends by itself.
        PairWindow window;
        window.on_eye(1, 1, 1, 1.0f);
        for (int i = 1; i < PairWindow::kLongestPresents; ++i) {
            assert(window.on_present() == Decision::KeepOpen);
        }
        assert(window.on_present() == Decision::Discard);
        window.reset();
        // The late second eye alone is no pair either.
        window.on_eye(1, 1, 0, 1.0f);
        assert(window.on_present() == Decision::KeepOpen);
        window.on_eye(2, 1, 1, 1.0f);
        assert(window.on_present() == Decision::KeepOpen);
        window.on_eye(2, 1, 0, 1.0f);
        assert(window.on_present() == Decision::Discard);
    }
    {
        // The same pair id of another generation is another pair.
        PairWindow window;
        window.on_eye(1, 1, 0, 1.0f);
        window.on_eye(1, 2, 1, 1.0f);
        assert(window.pairs() == 0);
        window.on_eye(1, 2, 0, 1.0f);
        assert(window.on_present() == Decision::Discard);
    }
    {
        // An eye that rendered twice costs more than a pair.
        PairWindow window;
        window.on_eye(1, 1, 0, 1.0f);
        window.on_eye(1, 1, 0, 1.0f);
        window.on_eye(1, 1, 1, 1.0f);
        assert(window.on_present() == Decision::Discard);
    }
    {
        // Eyes outside 0/1 are not counted.
        PairWindow window;
        window.on_eye(1, 1, -1, 1.0f);
        window.on_eye(1, 1, 2, 1.0f);
        for (int i = 1; i < PairWindow::kLongestPresents; ++i) {
            assert(window.on_present() == Decision::KeepOpen);
        }
        assert(window.on_present() == Decision::Idle);
    }
}

void test_pair_window_other_cases() {
    {
        // Presents without any eye are idle, not discarded.
        PairWindow window;
        for (int i = 0; i < 3 * PairWindow::kLongestPresents; ++i) {
            const Decision decision = window.on_present();
            assert(decision == Decision::KeepOpen || decision == Decision::Idle);
            if (decision == Decision::Idle) {
                window.reset();
            }
        }
        // An extra Present before a pair keeps the previous composite in it.
        window.reset();
        assert(window.on_present() == Decision::KeepOpen);
        window.on_eye(1, 1, 0, 1.0f);
        assert(window.on_present() == Decision::KeepOpen);
        window.on_eye(1, 1, 1, 1.0f);
        assert(window.on_present() == Decision::Sample);
    }
    {
        // Both eyes before one Present are a pair as well.
        PairWindow window;
        window.on_eye(1, 1, 0, 1.0f);
        window.on_eye(1, 1, 1, 1.0f);
        assert(window.on_present() == Decision::Sample && window.pairs() == 1);
        // Not reset (the window could not be closed): it grows by whole pairs.
        window.on_eye(2, 1, 0, 1.0f);
        assert(window.on_present() == Decision::KeepOpen);
        window.on_eye(2, 1, 1, 1.0f);
        assert(window.on_present() == Decision::Sample && window.pairs() == 2);
        // With a pair of another scale it no longer stands for one scale.
        window.on_eye(3, 1, 0, 0.95f);
        window.on_eye(3, 1, 1, 0.95f);
        assert(window.on_present() == Decision::Discard);
        window.reset();
        assert(window.pairs() == 0);
    }
}

void test_pair_latch() {
    PairLatch latch;
    auto result = latch.latch(7, 1, 1.0f);
    assert(result.new_pair && near(result.scale, 1.0));
    assert(latch.record_level(0, 5600));
    // The wanted scale changed between the eyes: the second eye keeps the first's.
    result = latch.latch(7, 1, 0.85f);
    assert(!result.new_pair && near(result.scale, 1.0));
    assert(latch.record_level(1, 5600));
    // The next pair takes it, whichever eye comes first.
    result = latch.latch(8, 1, 0.85f);
    assert(result.new_pair && near(result.scale, 0.85));
    assert(latch.record_level(1, 3900));
    assert(!latch.record_level(0, 5600));
    // A new generation with the same pair id is another pair.
    result = latch.latch(8, 2, 0.90f);
    assert(result.new_pair && near(result.scale, 0.90));
    assert(latch.record_level(0, 4400));
    assert(latch.record_level(2, 1) && latch.record_level(-1, 1));
}

void test_busy_ticks() {
    assert(busy_ticks(nullptr, 0) == 0);
    TickInterval gaps[] = {{100, 200}, {500, 600}};
    assert(busy_ticks(gaps, 2) == 200);
    TickInterval overlap[] = {{150, 300}, {100, 200}, {120, 130}};
    assert(busy_ticks(overlap, 3) == 200);
    TickInterval broken[] = {{300, 200}, {10, 20}};
    assert(busy_ticks(broken, 2) == 10);
}

}  // namespace

int main() {
    test_range();
    test_steps();
    test_display_period();
    test_shortest_display_period();
    test_drop();
    test_rise_and_hysteresis();
    test_ignored_samples();
    test_test_scale();
    test_engine_percentage();
    test_engine_minimum_clamp();
    test_pair_window_two_presents();
    test_pair_window_incomplete();
    test_pair_window_other_cases();
    test_pair_latch();
    test_busy_ticks();
    return 0;
}
