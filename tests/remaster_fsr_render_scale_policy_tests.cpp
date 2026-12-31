#include "remaster_fsr_render_scale_policy.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <limits>

namespace {

bool near(float lhs, float rhs, float tolerance = 0.0005f) {
    return std::fabs(lhs - rhs) <= tolerance;
}

} // namespace

int main() {
    using namespace w3vr::remaster_fsr_render_scale;

    // Off / invalid values stay disabled (0.0f).
    assert(normalize_render_scale(0.0f) == 0.0f);
    assert(normalize_render_scale(-0.5f) == 0.0f);
    assert(normalize_render_scale(std::numeric_limits<float>::quiet_NaN()) == 0.0f);
    assert(normalize_render_scale(std::numeric_limits<float>::infinity()) == 0.0f);
    assert(!is_override_active(0.0f));
    assert(!is_override_active(-1.0f));

    // Positive values clamp to [0.50, 1.00].
    assert(near(normalize_render_scale(0.20f), 0.50f));
    assert(near(normalize_render_scale(0.50f), 0.50f));
    assert(near(normalize_render_scale(0.85f), 0.85f));
    assert(near(normalize_render_scale(1.00f), 1.00f));
    assert(near(normalize_render_scale(1.50f), 1.00f));
    assert(is_override_active(0.85f));
    assert(is_override_active(0.10f));

    // Upscale ratio = 1 / scale.
    assert(near(upscale_ratio_from_scale(0.0f), 1.0f));
    assert(near(upscale_ratio_from_scale(1.00f), 1.0f));
    assert(near(upscale_ratio_from_scale(0.50f), 2.0f));
    assert(near(upscale_ratio_from_scale(0.80f), 1.25f));
    assert(near(upscale_ratio_from_scale(0.85f), 1.0f / 0.85f));
    assert(near(upscale_ratio_from_scale(0.25f), 2.0f));

    // Even-aligned render resolution math.
    assert(scaled_even_dimension(2688, 0.0f) == 2688);
    assert(scaled_even_dimension(2688, 1.00f) == 2688);
    assert(scaled_even_dimension(2688, 0.50f) == 1344);
    assert(scaled_even_dimension(2688, 0.85f) == 2284);
    assert(scaled_even_dimension(2784, 0.85f) == 2366);
    assert(scaled_even_dimension(3072, 0.75f) == 2304);
    assert(scaled_even_dimension(3216, 0.75f) == 2412);
    assert(scaled_even_dimension(2688, 0.95f) == 2554);
    assert(scaled_even_dimension(2784, 0.55f) == 1532);

    // Edge cases: tiny and odd display dimensions.
    assert(scaled_even_dimension(0, 0.85f) == 0);
    assert(scaled_even_dimension(1, 0.85f) == 1);
    assert(scaled_even_dimension(2, 0.50f) == 2);
    assert(scaled_even_dimension(3, 0.50f) == 2);
    assert(scaled_even_dimension(101, 1.00f) == 101);
    assert((scaled_even_dimension(1921, 0.85f) % 2) == 0);
    assert(scaled_even_dimension(1921, 0.85f) <= 1921);

    return 0;
}
