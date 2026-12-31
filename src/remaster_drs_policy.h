#pragma once

// [FEATURE:REMASTER-VR-DRS 2/6] Dynamic internal render scale for VR: when to
// change the scale and by how much. Nothing here knows an upscaler or a
// graphics API: the inputs are the measured GPU time of an eye pair and the
// display period, the output is a render scale per dimension. FSR uses it
// through the engine's own dynamic resolution; DLSS could use the same code.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace w3vr::remaster_drs {

constexpr float kLowestMinimumScale = 0.50f;
constexpr float kHighestMinimumScale = 0.95f;
constexpr float kFullScale = 1.00f;
constexpr float kScaleStep = 0.05f;
constexpr float kScaleTolerance = 0.0005f;

// Scales the controller may use, normalized; disabled when min >= max.
struct ScaleRange {
    float min_scale{0.0f};
    float max_scale{kFullScale};

    constexpr bool enabled() const {
        return min_scale > 0.0f && min_scale < max_scale - kScaleTolerance;
    }
};

// 0, negative and non-finite minimums disable the range; others are clamped to
// [0.50, 0.95]. The maximum defaults to 1.00 and is clamped to [min, 1.00].
inline ScaleRange normalize_range(float requested_min, float requested_max) {
    ScaleRange range{};
    if (std::isfinite(requested_min) && requested_min > 0.0f) {
        range.min_scale =
            std::clamp(requested_min, kLowestMinimumScale, kHighestMinimumScale);
    }
    if (std::isfinite(requested_max) && requested_max > 0.0f) {
        range.max_scale = std::clamp(
            requested_max, std::max(range.min_scale, kLowestMinimumScale), kFullScale);
    }
    return range;
}

// The engine renders nothing below |engine_min_scale| (it raises its minimum
// for small outputs): steps below it would change the scale on paper only.
// 0 = not known yet, the range stays as configured.
inline ScaleRange clamp_to_engine_minimum(const ScaleRange& range, float engine_min_scale) {
    if (!range.enabled() || !std::isfinite(engine_min_scale) || engine_min_scale <= 0.0f) {
        return range;
    }
    const float minimum = std::min(engine_min_scale, kFullScale);
    return {std::max(range.min_scale, minimum), std::max(range.max_scale, minimum)};
}

// Discrete scales: step 0 is the maximum, each further step 5 % lower, the
// last one is the minimum (which may be a shorter step).
inline int step_count(const ScaleRange& range) {
    if (!range.enabled()) {
        return 1;
    }
    const float steps = (range.max_scale - range.min_scale) / kScaleStep;
    return static_cast<int>(std::ceil(steps - 0.01f)) + 1;
}

inline float step_scale(const ScaleRange& range, int step) {
    const int last = step_count(range) - 1;
    if (step <= 0 || last == 0) {
        return range.max_scale;
    }
    if (step >= last) {
        return range.min_scale;
    }
    return range.max_scale - kScaleStep * static_cast<float>(step);
}

constexpr double kDefaultDisplayPeriodMs = 1000.0 / 90.0;

// 30-240 Hz.
constexpr bool is_usable(int64_t predicted_display_period_ns) {
    return predicted_display_period_ns >= 4'150'000 &&
        predicted_display_period_ns <= 33'400'000;
}

// Display period from OpenXR's predictedDisplayPeriod. Zero (unpaced runtime)
// and values outside 30-240 Hz count as 90 Hz.
inline double display_period_ms(int64_t predicted_display_period_ns) {
    if (!is_usable(predicted_display_period_ns)) {
        return kDefaultDisplayPeriodMs;
    }
    return static_cast<double>(predicted_display_period_ns) / 1'000'000.0;
}

// The display period the pairs have to fit: the shortest stable one of the
// session. A runtime may report a doubled period while its motion smoothing
// runs; taking that as the budget would halve the load, raise the scale and
// keep the frame rate at half. A period is stable after |kStableReports|
// reports in a row, so a single wrong value does not stick. A headset switched
// to a lower refresh rate keeps the shorter period until the next start.
class DisplayPeriodTracker {
public:
    static constexpr int kStableReports = 45;
    static constexpr double kTolerance = 0.02;

    // One report of predictedDisplayPeriod; returns the period to use.
    double observe(int64_t predicted_display_period_ns) {
        const double period = display_period_ms(predicted_display_period_ns);
        if (!same(period, candidate_ms_)) {
            candidate_ms_ = period;
            reports_ = 0;
        }
        // The substitute for unusable reports is not a measured period.
        if (is_usable(predicted_display_period_ns)) {
            reports_ = std::min(reports_ + 1, kStableReports);
            if (reports_ >= kStableReports &&
                (shortest_ms_ == 0.0 ||
                    (candidate_ms_ < shortest_ms_ && !same(candidate_ms_, shortest_ms_)))) {
                shortest_ms_ = candidate_ms_;
            }
        } else {
            reports_ = 0;
        }
        return period_ms();
    }

    // The latest report until one period was stable.
    double period_ms() const { return shortest_ms_ > 0.0 ? shortest_ms_ : candidate_ms_; }

private:
    static bool same(double a, double b) { return std::fabs(a - b) <= kTolerance * b; }

    double candidate_ms_{kDefaultDisplayPeriodMs};
    double shortest_ms_{0.0};
    int reports_{0};
};

struct ControllerTuning {
    // Load = GPU time of a pair / display period.
    double drop_load{0.86};     // above: slow pair
    double urgent_load{1.00};   // above: the pair missed the period
    double rise_load{0.74};     // below: headroom
    int drop_pairs{3};          // consecutive slow pairs for one step down
    int urgent_pairs{2};        // consecutive missed pairs for two steps down
    int settle_pairs{3};        // pairs ignored after a change
    double rise_seconds{2.0};   // stable headroom for one step up
    // A drop soon after a rise means the higher step does not fit: wait
    // longer before the next attempt, so the scale does not oscillate.
    double failed_rise_seconds{10.0};
    double longest_rise_seconds{16.0};
    double longest_sample_seconds{0.1};  // a hitch does not count as headroom
};

class Controller {
public:
    Controller() = default;
    explicit Controller(const ScaleRange& range, const ControllerTuning& tuning = {})
        : range_(range), tuning_(tuning), rise_delay_(tuning.rise_seconds) {}

    float scale() const { return step_scale(range_, step_); }
    int step() const { return step_; }
    double rise_delay_seconds() const { return rise_delay_; }
    const ScaleRange& range() const { return range_; }

    // New limits (the engine minimum became known or changed). Continues with
    // the highest scale of the new range that is not above the current one.
    void set_range(const ScaleRange& range) {
        if (std::fabs(range.min_scale - range_.min_scale) <= kScaleTolerance &&
            std::fabs(range.max_scale - range_.max_scale) <= kScaleTolerance) {
            return;
        }
        const float current = scale();
        range_ = range;
        const int last = step_count(range_) - 1;
        int step = 0;
        while (step < last && step_scale(range_, step) > current + kScaleTolerance) {
            ++step;
        }
        rise_pending_ = false;
        change_to(step);
    }

    // One measured pair: its GPU time, the display period, the time since the
    // previous sample and the scale the pair was rendered with. Pairs of
    // another scale (still in flight at the last change) are ignored. Returns
    // true when the scale changed.
    bool observe(double gpu_ms, double period_ms, double elapsed_seconds, float sample_scale) {
        if (!range_.enabled() || !std::isfinite(gpu_ms) || gpu_ms <= 0.0 ||
            !std::isfinite(period_ms) || period_ms <= 0.0) {
            return false;
        }
        const double elapsed = std::isfinite(elapsed_seconds)
            ? std::clamp(elapsed_seconds, 0.0, tuning_.longest_sample_seconds)
            : 0.0;
        since_rise_ = std::min(since_rise_ + elapsed, 1.0e6);
        if (std::fabs(sample_scale - scale()) > kScaleTolerance) {
            return false;
        }
        if (settle_ > 0) {
            --settle_;
            return false;
        }
        if (rise_pending_ && since_rise_ >= tuning_.failed_rise_seconds) {
            // The last rise held: back to the normal delay.
            rise_pending_ = false;
            rise_delay_ = tuning_.rise_seconds;
        }
        const double load = gpu_ms / period_ms;
        urgent_run_ = load > tuning_.urgent_load ? urgent_run_ + 1 : 0;
        slow_run_ = load > tuning_.drop_load ? slow_run_ + 1 : 0;
        headroom_ = load < tuning_.rise_load ? headroom_ + elapsed : 0.0;

        const int last = step_count(range_) - 1;
        if (step_ < last) {
            if (urgent_run_ >= tuning_.urgent_pairs) {
                return drop_to(std::min(step_ + 2, last));
            }
            if (slow_run_ >= tuning_.drop_pairs) {
                return drop_to(step_ + 1);
            }
        }
        if (step_ > 0 && headroom_ >= rise_delay_) {
            since_rise_ = 0.0;
            rise_pending_ = true;
            return change_to(step_ - 1);
        }
        return false;
    }

private:
    bool drop_to(int step) {
        if (rise_pending_ && since_rise_ < tuning_.failed_rise_seconds) {
            rise_delay_ = std::min(rise_delay_ * 2.0, tuning_.longest_rise_seconds);
        }
        rise_pending_ = false;
        return change_to(step);
    }

    bool change_to(int step) {
        step_ = step;
        slow_run_ = 0;
        urgent_run_ = 0;
        headroom_ = 0.0;
        settle_ = tuning_.settle_pairs;
        return true;
    }

    ScaleRange range_{};
    ControllerTuning tuning_{};
    int step_{0};
    int slow_run_{0};
    int urgent_run_{0};
    int settle_{0};
    double headroom_{0.0};
    double rise_delay_{2.0};
    double since_rise_{0.0};
    bool rise_pending_{false};
};

// Deterministic replacement for the controller in tests: one step every
// |pairs_per_step| pairs, down to the minimum and back up.
inline float test_scale(const ScaleRange& range, uint64_t pair_number, uint32_t pairs_per_step) {
    const int last = step_count(range) - 1;
    if (pairs_per_step == 0 || last <= 0) {
        return range.max_scale;
    }
    const uint64_t cycle = static_cast<uint64_t>(last) * 2;
    const uint64_t position = (pair_number / pairs_per_step) % cycle;
    const uint64_t step = position <= static_cast<uint64_t>(last) ? position : cycle - position;
    return step_scale(range, static_cast<int>(step));
}

// REDengine's level percentage for a render scale: 0 is its minimum size
// (|engine_min_scale| of the output), 1 the full size.
inline float engine_percentage(float scale, float engine_min_scale) {
    if (!std::isfinite(scale) || !std::isfinite(engine_min_scale) ||
        engine_min_scale < 0.0f || engine_min_scale >= 1.0f) {
        return 1.0f;
    }
    return std::clamp((scale - engine_min_scale) / (1.0f - engine_min_scale), 0.0f, 1.0f);
}

// The engine's minimum scale from its sizes; 0 when they are not set yet.
inline float engine_minimum_scale(int32_t min_width, int32_t max_width) {
    if (min_width <= 0 || max_width <= 0 || min_width > max_width) {
        return 0.0f;
    }
    return static_cast<float>(min_width) / static_cast<float>(max_width);
}

// Holds one scale per stereo pair: the eye that arrives first takes the wanted
// scale, the other eye gets the same one whatever happened in between.
class PairLatch {
public:
    struct Result {
        float scale{kFullScale};
        bool new_pair{false};
    };

    Result latch(uint64_t pair_id, uint64_t generation, float wanted_scale) {
        const bool new_pair = !valid_ || pair_id_ != pair_id || generation_ != generation;
        if (new_pair) {
            valid_ = true;
            pair_id_ = pair_id;
            generation_ = generation;
            scale_ = wanted_scale;
            level_known_[0] = level_known_[1] = false;
        }
        return {scale_, new_pair};
    }

    // Level the engine used for |eye| of the latched pair. False when the
    // other eye of the same pair got another level.
    bool record_level(int eye, int32_t level) {
        if (!valid_ || eye < 0 || eye > 1) {
            return true;
        }
        level_[eye] = level;
        level_known_[eye] = true;
        return !level_known_[1 - eye] || level_[1 - eye] == level;
    }

private:
    bool valid_{false};
    uint64_t pair_id_{0};
    uint64_t generation_{0};
    float scale_{kFullScale};
    int32_t level_[2]{};
    bool level_known_[2]{};
};

// Which Presents one GPU time sample spans. The engine presents once per eye,
// so a pair takes two Presents: the window stays open until the Present after
// the pair's second eye. From one such Present to the next it holds the mod's
// composite of the previous pair, the first eye and the second eye, that is
// the GPU work of exactly one pair.
class PairWindow {
public:
    enum class Decision {
        KeepOpen,  // a pair is not complete yet
        Sample,    // complete pairs of one scale and nothing else
        Discard,   // had eyes, but does not measure whole pairs
        Idle,      // no eyes at all (menus, loading)
    };

    // A window without a complete pair ends after this many Presents, so it
    // does not collect the whole time in a menu.
    static constexpr int kLongestPresents = 4;

    // One eye render of the pair (|pair_id|, |generation|).
    void on_eye(uint64_t pair_id, uint64_t generation, int eye, float scale) {
        if (eye < 0 || eye > 1) {
            return;
        }
        const uint32_t bit = 1u << eye;
        const bool same_pair =
            eyes_ != 0 && pair_id_ == pair_id && generation_ == generation;
        if (!same_pair) {
            // The previous pair's second eye never arrived.
            incomplete_ = incomplete_ || half_open();
            pair_id_ = pair_id;
            generation_ = generation;
            eyes_ = 0;
        } else if ((eyes_ & bit) != 0) {
            incomplete_ = true;  // the same eye rendered again
        }
        if (!any_eye_) {
            scale_ = scale;
        } else if (std::fabs(scale - scale_) > kScaleTolerance) {
            incomplete_ = true;  // pairs of different scales
        }
        any_eye_ = true;
        const bool was_complete = eyes_ == kBothEyes;
        eyes_ |= bit;
        if (eyes_ == kBothEyes && !was_complete) {
            ++pairs_;
        }
    }

    // One Present. Any other decision than KeepOpen ends the window; the
    // caller then calls reset(). Without it (the caller could not end the
    // window) the same window also covers the next Presents.
    Decision on_present() {
        presents_ = std::min(presents_ + 1, kLongestPresents);
        if (pairs_ != 0 && !half_open()) {
            return incomplete_ ? Decision::Discard : Decision::Sample;
        }
        if (presents_ < kLongestPresents) {
            return Decision::KeepOpen;
        }
        return any_eye_ ? Decision::Discard : Decision::Idle;
    }

    void reset() { *this = PairWindow{}; }

    uint32_t pairs() const { return pairs_; }  // complete pairs
    float scale() const { return scale_; }

private:
    static constexpr uint32_t kBothEyes = 3;
    bool half_open() const { return eyes_ == 1 || eyes_ == 2; }

    uint64_t pair_id_{0};
    uint64_t generation_{0};
    uint32_t eyes_{0};  // of the latest pair
    uint32_t pairs_{0};
    int presents_{0};
    float scale_{0.0f};
    bool any_eye_{false};
    bool incomplete_{false};
};

struct TickInterval {
    uint64_t begin{0};
    uint64_t end{0};
};

// Ticks covered by at least one interval. Gaps (the queue idles, for example
// while the runtime paces the frames) do not count. Sorts |intervals|.
inline uint64_t busy_ticks(TickInterval* intervals, size_t count) {
    std::sort(intervals, intervals + count,
        [](const TickInterval& a, const TickInterval& b) { return a.begin < b.begin; });
    uint64_t busy = 0;
    uint64_t covered_until = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint64_t begin = std::max(intervals[i].begin, covered_until);
        if (intervals[i].end > begin) {
            busy += intervals[i].end - begin;
            covered_until = intervals[i].end;
        }
    }
    return busy;
}

}  // namespace w3vr::remaster_drs
