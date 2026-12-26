#pragma once
#include "config.h"
#include <cmath>

#if defined(WCORE_X64)
#include <immintrin.h>
#elif defined(WCORE_ARM64)
#include <arm_neon.h>
#else
#error p3f is not implemented for this platform.
#endif

namespace warpcore
{
#if defined(WCORE_X64)
    typedef __m128 p3f;
    typedef __m128 planef;
    typedef __m128i p3i;
#elif defined(WCORE_ARM64)
    typedef float32x4_t p3f;
    typedef float32x4_t planef;
    typedef int32x4_t p3i;
#endif

    p3f p3f_zero(void) noexcept;
    p3f p3f_set(float x) noexcept;
    p3f p3f_set(float x, float y, float z) noexcept;
    p3f p3f_set(const float* x);
    p3i p3i_zero(void) noexcept;
    p3i p3i_set(int x) noexcept;
    p3i p3i_set(int x, int y, int z) noexcept;
    p3i p3i_set(const int* x) noexcept;
    p3f p3f_set(p3f p) noexcept; // this merely clears the 4th lane to zero
    void p3f_store(float* x, p3f pt);
    void p3i_store(int* x, p3i pt) noexcept; // stores 3 lanes
    p3i p3f_as_p3i(p3f a) noexcept; // reinterprets bits, no conversion
    p3f p3i_as_p3f(p3i a) noexcept; // reinterprets bits, no conversion
    p3i p3f_to_p3i(const p3f a) noexcept;
    p3f p3i_to_p3f(const p3i a) noexcept;
    void p3f_to_int(const p3f a, int& x, int& y, int& z) noexcept;
    int p3f_min_mask(p3f x) noexcept;
    p3f p3f_min_mask_full(p3f x) noexcept;
    float p3f_max(p3f a) noexcept;
    p3f p3f_abs(p3f x) noexcept;
    p3f p3f_sign(p3f x) noexcept;
    p3i p3f_isign(p3f x) noexcept;
    p3f p3f_floor(p3f x) noexcept;
    float p3f_dot(p3f a, p3f b) noexcept;
    float p3f_lensq(p3f a) noexcept;
    float p3f_len(p3f a) noexcept;
    float p3f_dist(p3f a, p3f b) noexcept;
    float p3f_distsq(p3f a, p3f b) noexcept;
    p3f p3f_cross(p3f a, p3f b) noexcept;
    p3f p3f_normalize(p3f a) noexcept;
    p3f p3f_sub(p3f a, p3f b) noexcept;
    p3f p3f_add(p3f a, p3f b) noexcept;
    p3f p3f_add(float a, p3f b) noexcept;
    p3f p3f_and(p3f a, p3f b) noexcept;
    p3i p3i_add(p3i a, p3i b) noexcept;
    p3i p3i_sub(p3i a, p3i b) noexcept;
    p3i p3i_and(p3i a, p3i b) noexcept;
    p3f p3f_mul(p3f a, p3f b) noexcept;
    p3f p3f_mul(float a, p3f b) noexcept;
    p3i p3i_mul(p3i a, p3i b) noexcept;
    p3f p3f_div(p3f a, p3f b) noexcept;
    p3f p3f_recip(p3f a) noexcept;
    p3f p3f_fma(p3f a, p3f b, p3f c) noexcept;
    p3f p3f_fma(float a, p3f b, p3f c) noexcept;
    p3f p3f_mid(p3f a, p3f b) noexcept;
    p3f p3f_mid(p3f a, p3f b, p3f c) noexcept;
    p3f p3f_lerp(p3f a, p3f b, float t) noexcept;
    p3f p3f_lerp(p3f a, p3f b, p3f t) noexcept;
    bool p3f_in_aabb(p3f x, p3f box0, p3f box1) noexcept;
    p3f p3f_proj_to_aabb(p3f x, p3f box0, p3f box1) noexcept;
    p3f p3f_mask_is_almost_zero(p3f x) noexcept;
    p3f p3f_switch(p3f zero, p3f one, p3f mask) noexcept;
    p3i p3i_in_range(p3i x, p3i box0, p3i box1) noexcept;
    bool p3i_in_aabb(p3i x, p3i box0, p3i box1) noexcept;
    bool p3i_is_zero(p3i x) noexcept;
    p3i p3i_clamp(p3i x, p3i box0, p3i box1) noexcept;
    p3f p3f_clamp_zero(p3f x) noexcept;
    p3f p3f_clamp(p3f x, float x0, float x1) noexcept;
    p3f p3f_xy(p3f x) noexcept;
    float p3f_addxy(p3f x) noexcept;
    float p3f_get(p3f x, int i) noexcept;
    int p3i_get(p3i x, int i) noexcept;
    int p3i_sum(p3i x) noexcept;
    bool p3i_equal(p3i x, p3i y) noexcept;

    float intersect_ray_aabb(p3f o, p3f d, p3f box0, p3f box1) noexcept;
    bool intersect_ray_aabb(p3f o, p3f d, p3f box0, p3f box1, float& t0, float& t1) noexcept;

    bool intersect_aabb_aabb(p3f a0, p3f a1, p3f b0, p3f b1) noexcept;
    void tri_transpose_inplace(p3f& a, p3f& b, p3f& c) noexcept;

    template<int K>
    p3f p3f_broadcast(p3f a) noexcept
    {
        static_assert(K >= 0 && K < 4, "Lane index out of range.");
#if defined(WCORE_X64)
        return _mm_shuffle_ps(a, a, K | (K << 2) | (K << 4) | (K << 6)); // TODO: permute
#elif defined(WCORE_ARM64)
        return vdupq_laneq_f32(a, K);
#endif
    }

    template<int ISrc, int IDest>
    p3f p3f_insert(p3f a, p3f r) noexcept
    {
        static_assert(ISrc >= 0 && ISrc < 4, "Lane index out of range.");
        static_assert(IDest >= 0 && IDest < 4, "Lane index out of range.");
#if defined(WCORE_X64)
        return _mm_insert_ps(a, r, (IDest << 4) | (ISrc << 6)); 
#elif defined(WCORE_ARM64)
        return vcopyq_laneq_f32(a, IDest, r, ISrc);
#endif
    }

    template<int ISrc>
    float p3i_get(p3i x) noexcept
    {
#if defined(WCORE_X64)
        return _mm_extract_epi32(x, ISrc);
#elif defined(WCORE_ARM64)
        return vgetq_lane_s32(x, ISrc);
#endif
    }

    template<int ISrc>
    float p3f_get(p3f x) noexcept
    {
#if defined(WCORE_X64)
        return _mm_cvtss_f32(_mm_permute_ps(x, ISrc));
#elif defined(WCORE_ARM64)
        return vgetq_lane_f32(x, ISrc);
#endif
    }
  
    constexpr int _cabs(int x) {
#if _MSC_VER
        return x >= 0 ? x : -x;
#else
        return abs(x);
#endif
    }

    // Applies a swizzle with indices known at compile time. If any of the indices
    // is negative, that lane will be multiplied by -1 at a minor efficiency cost.
    // If any of the indices is zero, that lane will be set to zero, at furhter minor
    // efficiency cost. Permute is elided if there is no change in lane order.
    template<int IX, int IY, int IZ>
    p3f p3f_swizzle(p3f a)
    {
        // Set all to zero - easy peasy.
        if constexpr (IX == 0 && IY == 0 && IZ == 0)
            return p3f_zero();

        // Compute permute indices.
        constexpr int PX = (IX == 0) ? 0 : (_cabs(IX) - 1);
        constexpr int PY = (IY == 0) ? 0 : (_cabs(IY) - 1);
        constexpr int PZ = (IZ == 0) ? 0 : (_cabs(IZ) - 1);

        p3f ret = a; 

#if defined(WCORE_X64)
        // Permute only if there is a change in lane ordering.
        if constexpr (PX != 0 || PY != 1 || PZ != 2)
            ret = _mm_permute_ps(a, PX | (PY << 2) | (PZ << 4));

        // Negate selected lanes if needed.
        if constexpr (IX < 0 || IY < 0 || IZ < 0) {
            p3f mret = _mm_xor_ps(ret, _mm_set1_ps(-0.0f));           
            constexpr int mblend = ((IX < 0) ? 1 : 0) | ((IY < 0) ? 2 : 0) | ((IZ < 0) ? 4 : 0);
            ret = _mm_blend_ps(ret, mret, mblend);
        }

        // Set selected lanes to zero if needed.
        if constexpr (IX == 0 || IY == 0 || IZ == 0) {
            constexpr int zblend = ((IX == 0) ? 1 : 0) | ((IY == 0) ? 2 : 0) | ((IZ == 0) ? 4 : 0);
            ret = _mm_blend_ps(ret, _mm_setzero_ps(), zblend);
        }
#elif defined(WCORE_ARM64)
        // Permute only if there is a change in lane ordering.
        if constexpr (PX != 0)
            ret = vcopyq_laneq_f32(ret, 0, a, PX);
        if constexpr (PY != 1)
            ret = vcopyq_laneq_f32(ret, 1, a, PY);
        if constexpr (PZ != 2)
            ret = vcopyq_laneq_f32(ret, 2, a, PZ);

        // Negate selected lanes if needed.
        if constexpr (IX < 0 || IY < 0 || IZ < 0) {
            constexpr uint32_t sign[4] = { (IX < 0) ? 0x80000000u : 0u, (IY < 0) ? 0x80000000u : 0u, (IZ < 0) ? 0x80000000u : 0u, 0u };
            ret = vreinterpretq_f32_u32(veorq_u32(vreinterpretq_u32_f32(ret), vld1q_u32(sign)));
        }

        // Set selected lanes to zero if needed.
        if constexpr (IX == 0)
            ret = vsetq_lane_f32(0, ret, 0);
        if constexpr (IY == 0)
            ret = vsetq_lane_f32(0, ret, 1);
        if constexpr (IZ == 0)
            ret = vsetq_lane_f32(0, ret, 2);
#endif

        return ret;
    }


};