#include "tgf/math/geometry.h"

#if !defined(TGF_NO_SIMD) && (defined(__SSE2__) || defined(_M_X64))
#include <emmintrin.h>
#define TGF_SSE2 1
#elif !defined(TGF_NO_SIMD) && (defined(__ARM_NEON) || defined(_M_ARM64))
#include <arm_neon.h>
#define TGF_NEON 1
#endif

namespace tgf {

static_assert(sizeof(Vec2) == 2 * sizeof(float));

void transform_points(const Affine2& m, const Vec2* in, Vec2* out, std::size_t count) noexcept {
    std::size_t i = 0;
#if defined(TGF_SSE2)
    const __m128 col0 = _mm_setr_ps(m.a, m.b, m.a, m.b);
    const __m128 col1 = _mm_setr_ps(m.c, m.d, m.c, m.d);
    const __m128 offset = _mm_setr_ps(m.tx, m.ty, m.tx, m.ty);
    for (; i + 2 <= count; i += 2) { // two points per iteration
        const __m128 p = _mm_loadu_ps(&in[i].x);
        const __m128 xs = _mm_shuffle_ps(p, p, _MM_SHUFFLE(2, 2, 0, 0));
        const __m128 ys = _mm_shuffle_ps(p, p, _MM_SHUFFLE(3, 3, 1, 1));
        const __m128 r =
            _mm_add_ps(_mm_add_ps(_mm_mul_ps(col0, xs), _mm_mul_ps(col1, ys)), offset);
        _mm_storeu_ps(&out[i].x, r);
    }
#elif defined(TGF_NEON)
    for (; i + 4 <= count; i += 4) {
        const float32x4x2_t p = vld2q_f32(&in[i].x);
        float32x4x2_t r;
        r.val[0] = vaddq_f32(vaddq_f32(vmulq_n_f32(p.val[0], m.a), vmulq_n_f32(p.val[1], m.c)),
                             vdupq_n_f32(m.tx));
        r.val[1] = vaddq_f32(vaddq_f32(vmulq_n_f32(p.val[0], m.b), vmulq_n_f32(p.val[1], m.d)),
                             vdupq_n_f32(m.ty));
        vst2q_f32(&out[i].x, r);
    }
#endif
    for (; i < count; ++i) out[i] = m.apply(in[i]);
}

} // namespace tgf
