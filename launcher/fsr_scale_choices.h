#pragma once

#include "../src/remaster_drs_policy.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <string>

// The launcher's "FSR Scale (5.x)" choices: the game's preset, dynamic ranges
// and fixed scales, in combo order.
namespace w3vr {

struct FsrScaleChoice {
    const wchar_t* label;
    float fixed_scale;    // [engine] remaster_fsr_render_scale
    float dynamic_min;    // [engine] remaster_fsr_render_scale_min; 0 = not dynamic
    float dynamic_max;    // [engine] remaster_fsr_render_scale_max; 1.0 when fixed
};

inline constexpr std::array<FsrScaleChoice, 14> kFsrScaleChoices{{
    {L"Game preset", 0.0f, 0.0f, 1.00f},
    {L"85-100% (Dynamic)", 0.0f, 0.85f, 1.00f},
    {L"75-100% (Dynamic)", 0.0f, 0.75f, 1.00f},
    {L"65-100% (Dynamic)", 0.0f, 0.65f, 1.00f},
    {L"50-75% (Dynamic)", 0.0f, 0.50f, 0.75f},
    {L"100% (Native AA)", 1.00f, 0.0f, 1.00f},
    {L"95%", 0.95f, 0.0f, 1.00f},
    {L"90%", 0.90f, 0.0f, 1.00f},
    {L"85%", 0.85f, 0.0f, 1.00f},
    {L"80%", 0.80f, 0.0f, 1.00f},
    {L"75%", 0.75f, 0.0f, 1.00f},
    {L"70%", 0.70f, 0.0f, 1.00f},
    {L"60%", 0.60f, 0.0f, 1.00f},
    {L"55%", 0.55f, 0.0f, 1.00f},
}};

// Choice for the INI values, or -1 for a value only the INI can hold. As in
// the DLL, an enabled dynamic range wins over the fixed scale.
inline int FsrScaleChoiceIndex(float fixed_scale, float dynamic_min, float dynamic_max) {
    const auto range = remaster_drs::normalize_range(dynamic_min, dynamic_max);
    const auto same = [](float a, float b) { return std::fabs(a - b) < 0.0005f; };
    if (range.enabled()) {
        for (std::size_t i = 0; i < kFsrScaleChoices.size(); ++i) {
            if (kFsrScaleChoices[i].dynamic_min > 0.0f &&
                same(kFsrScaleChoices[i].dynamic_min, range.min_scale) &&
                same(kFsrScaleChoices[i].dynamic_max, range.max_scale)) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }
    if (!(fixed_scale > 0.0f)) return 0;
    for (std::size_t i = 0; i < kFsrScaleChoices.size(); ++i) {
        if (kFsrScaleChoices[i].fixed_scale > 0.0f &&
            same(kFsrScaleChoices[i].fixed_scale, fixed_scale)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// Label of the extra entry for a value only the INI can hold. A range is always
// dynamic, so the short form fits the combo box.
inline std::wstring FsrScaleIniLabel(float fixed_scale, float dynamic_min, float dynamic_max) {
    const auto percent = [](float scale) {
        return std::to_wstring(static_cast<int>(std::lround(scale * 100.0f)));
    };
    const auto range = remaster_drs::normalize_range(dynamic_min, dynamic_max);
    if (range.enabled()) {
        return percent(range.min_scale) + L"-" + percent(range.max_scale) +
            L"% (INI)";
    }
    return percent(fixed_scale) + L"% (INI)";
}

}  // namespace w3vr
