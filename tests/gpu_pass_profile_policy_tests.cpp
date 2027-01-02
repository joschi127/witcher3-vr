#include "gpu_pass_profile_policy.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>

namespace {

using namespace w3vr::gpu_pass_profile;

constexpr uint64_t formats(uint32_t f0, uint32_t f1 = 0, uint32_t f2 = 0, uint32_t f3 = 0) {
    return uint64_t{f0} | (uint64_t{f1} << 8) | (uint64_t{f2} << 16) | (uint64_t{f3} << 24);
}

void test_classify() {
    assert(classify_graphics(0, kFormatD16, 1, 0) == Category::ShadowDepth);
    assert(classify_graphics(0, kFormatD32, 1, 0) == Category::ShadowDepth);
    assert(classify_graphics(0, kFormatD32S8, 1, 0) == Category::SceneDepth);
    assert(classify_graphics(0, kFormatUnknown, 1, 0) == Category::Other);
    assert(classify_graphics(4, kFormatD32S8, 1,
        formats(kFormatRgba8Unorm, kFormatRgba8Unorm, kFormatRgba8UnormSrgb,
            kFormatRgba16Float)) == Category::GBuffer);
    assert(classify_graphics(1, kFormatD32S8, 1, formats(kFormatRgba8Unorm)) ==
        Category::Decal);
    assert(classify_graphics(3, kFormatD32S8, 1,
        formats(kFormatRgba8Unorm, kFormatRgba8Unorm, kFormatRgba8Unorm)) == Category::Decal);
    assert(classify_graphics(2, kFormatD32S8, 1,
        formats(kFormatRgba16Float, kFormatRgba8Unorm)) == Category::SceneHdr);
    assert(classify_graphics(1, kFormatD32S8, 4, formats(kFormatRgba16Float)) ==
        Category::Other);
    assert(classify_graphics(1, kFormatD24S8, 1, formats(kFormatRgba8Unorm)) == Category::Ui);
    assert(classify_graphics(1, kFormatUnknown, 1, formats(kFormatRgba16Float)) ==
        Category::Post);
}

void test_window() {
    Window window;
    assert(window.add(0, Category::GBuffer, 1000, 3000, 1000000));    // 2 ms
    assert(window.add(1, Category::GBuffer, 5000, 6000, 1000000));    // 1 ms
    assert(window.add(3, Category::Post, 10000, 10500, 1000000));     // parity 1, 0.5 ms
    assert(!window.add(0, Category::Post, 0, 100, 1000000));          // no begin stamp
    assert(!window.add(0, Category::Post, 500, 100, 1000000));        // out of order
    assert(!window.add(0, Category::Post, 0 + 1, 200000, 1000000));   // > 100 ms
    assert(!window.add(0, Category::Count, 1, 2, 1000000));
    assert(window.rejected == 4);
    assert(std::fabs(window.total(0) - 2.0) < 1e-9);
    assert(std::fabs(window.total(1) - 1.5) < 1e-9);
    assert(window.segments[1][static_cast<size_t>(Category::Post)] == 1);
}

}  // namespace

int main() {
    test_classify();
    test_window();
    return 0;
}
