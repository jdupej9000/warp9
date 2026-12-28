#include "p3f.h"
#include <cmath>
#include <algorithm>

namespace warpcore
{
#if defined(WCORE_X64)

    p3f p3f_zero(void) noexcept
    {
        return _mm_setzero_ps();
    }

    p3f p3f_set(float x) noexcept
    {
        return _mm_setr_ps(x, x, x, 0);
    }

    p3f p3f_set(float x, float y, float z) noexcept
    {
        return _mm_setr_ps(x, y, z, 0);
    }

    p3f p3f_set(const float* x)
    {
        return _mm_loadu_ps(x);
    }

    p3i p3i_zero(void) noexcept
    {
        return _mm_setzero_si128();
    }

    p3i p3i_set(int x) noexcept
    {
        return _mm_setr_epi32(x, x, x, 0);
    }

    p3i p3i_set(int x, int y, int z) noexcept
    {
        return _mm_setr_epi32(x, y, z, 0);
    }

    p3i p3i_set(const int* x) noexcept
    {
        return _mm_loadu_si128((const __m128i*)x);
    }

    p3f p3f_set(p3f p) noexcept
    {
        return _mm_blend_ps(p, _mm_setzero_ps(), 0b1000);
    }

    void p3f_store(float* x, p3f pt)
    {
        int* xi = (int*)x;
        ((int64_t*)xi)[0] = _mm_extract_epi64(_mm_castps_si128(pt), 0);
        //xi[0] = _mm_extract_ps(pt, 0);
        //xi[1] = _mm_extract_ps(pt, 1);
        xi[2] = _mm_extract_ps(pt, 2);
    }

    void p3i_store(int* x, p3i pt) noexcept
    {
        _mm_storel_epi64((__m128i*)x, pt);
        x[2] = _mm_extract_epi32(pt, 2);
    }

    p3i p3f_as_p3i(p3f a) noexcept
    {
        return _mm_castps_si128(a);
    }

    p3f p3i_as_p3f(p3i a) noexcept
    {
        return _mm_castsi128_ps(a);
    }

    p3i p3f_to_p3i(const p3f a) noexcept
    {
        return _mm_cvtps_epi32(_mm_round_ps(a, (_MM_FROUND_TO_NEG_INF |_MM_FROUND_NO_EXC)));
        //return _mm_cvtps_epi32(_mm_round_ps(a, (_MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC)));
    }

    p3f p3i_to_p3f(const p3i a) noexcept
    {
        return _mm_cvtepi32_ps(a);
    }

    void p3f_to_int(const p3f a, int& x, int& y, int& z) noexcept
    {
        __m128i rounded = _mm_cvtps_epi32(_mm_round_ps(a, (_MM_FROUND_TO_NEG_INF | _MM_FROUND_NO_EXC)));
        x = _mm_extract_epi32(rounded, 0);
        y = _mm_extract_epi32(rounded, 1);
        z = _mm_extract_epi32(rounded, 2);
        /*alignas(16) int xi[4];
        _mm_store_si128((__m128i*)xi, rounded);
        x = xi[0];
        y = xi[1];
        z = xi[2];*/
    }

    float p3f_get(p3f x, int i) noexcept
    {
        return _mm_cvtss_f32(_mm_permutevar_ps(x, _mm_cvtsi32_si128(i)));
    }

    int p3i_get(p3i x, int i) noexcept
    {
        //alignas(16) int xi[4];
        //_mm_store_si128((__m128i*)xi, x);
        //return xi[i];

        return _mm_extract_epi32(_mm_castps_si128(_mm_permutevar_ps(_mm_castsi128_ps(x),
            _mm_cvtsi32_si128(i))), 0);
    }

    int p3i_sum(p3i x) noexcept
    {
        return _mm_extract_epi32(x, 0) + _mm_extract_epi32(x, 1) + _mm_extract_epi32(x, 2);
    }

    bool p3i_equal(p3i x, p3i y) noexcept
    {
        // TODO: optimize
        return _mm_test_all_ones(
            _mm_blend_epi16(
                _mm_cmpeq_epi32(x, y), 
                _mm_set1_epi8(0xff), 
                0b11000000));
    }

    // Returns an integer mask with bits set at positions, where the coordinates of x
    // are equal to the minimal coordinate. Only the lowest 3 coordinates are considered.
    int p3f_min_mask(p3f x) noexcept
    {
        p3f xmin = _mm_min_ps(x, _mm_min_ss(_mm_shuffle_ps(x, x, 0b01), _mm_shuffle_ps(x, x, 0b10)));
        xmin = _mm_shuffle_ps(xmin, xmin, 0);
        __m128i maskf = _mm_cmpeq_epi32(_mm_castps_si128(x), _mm_castps_si128(xmin));
        int mask = _mm_movemask_epi8(maskf);
        return (int)_pext_u32(mask, 0x111);
    }

    p3f p3f_min_mask_full(p3f x) noexcept
    {
        p3f xmin = _mm_min_ps(x, _mm_min_ps(_mm_shuffle_ps(x, x, 0b01), _mm_shuffle_ps(x, x, 0b10)));
        xmin = _mm_shuffle_ps(xmin, xmin, 0);
        return _mm_cmpeq_ps(x, xmin);
    }

    float p3f_max(p3f a) noexcept
    {
        return _mm_cvtss_f32(_mm_max_ss(a, _mm_max_ss(_mm_shuffle_ps(a, a, 0b01), _mm_shuffle_ps(a, a, 0b10))));
    }

   
    p3f p3f_abs(p3f x) noexcept
    {
        // clear the sign bit
        return _mm_andnot_ps(_mm_set1_ps(-0.0f), x);
    }

    p3f p3f_sign(p3f x) noexcept
    {
        // 1.0f with copied sign from x
        return _mm_or_ps(_mm_and_ps(_mm_set1_ps(-0.0f), x), _mm_set1_ps(1.0f));
    }

    p3i p3f_isign(p3f x) noexcept
    {
        // 0xffffffff if x negative, 0x0 if positive
        p3i s = _mm_srai_epi32(_mm_castps_si128(x), 31);
        return _mm_or_si128(s, _mm_set1_epi32(1));
    }

    p3f p3f_floor(p3f x) noexcept
    {
        return _mm_round_ps(x, _MM_FROUND_TO_NEG_INF | _MM_FROUND_NO_EXC);
    }

    float p3f_dot(p3f a, p3f b) noexcept
    {
        __m128 ab = _mm_mul_ps(a, b);
        return _mm_cvtss_f32(_mm_add_ps(ab, _mm_add_ps(_mm_permute_ps(ab, 1), _mm_permute_ps(ab, 2))));
        //return _mm_cvtss_f32(_mm_dp_ps(a, b, 0x71));
    }

    p3f p3f_cross(p3f a, p3f b) noexcept
    {
        return _mm_fmsub_ps(_mm_shuffle_ps(a, a, 0b001001), _mm_shuffle_ps(b, b, 0b010010),
            _mm_mul_ps(_mm_shuffle_ps(a, a, 0b010010), _mm_shuffle_ps(b, b, 0b001001)));
    }

    p3f p3f_normalize(p3f a) noexcept
    {
        __m128 aa = _mm_mul_ps(a, a);

        // the first permute is only to set the upper lane and prevent NaNs when doing rsqrt.
        aa = _mm_add_ps(_mm_permute_ps(aa, 0b00100100), _mm_add_ps(
            _mm_permute_ps(aa, 0b00001001),
            _mm_permute_ps(aa, 0b00010010)));

        return _mm_mul_ps(a, _mm_rsqrt_ps(aa));
    }

    p3f p3f_sub(p3f a, p3f b) noexcept
    {
        return _mm_sub_ps(a, b);
    }

    p3f p3f_add(float a, p3f b) noexcept
    {
        return _mm_add_ps(_mm_set1_ps(a), b);
    }

    p3f p3f_add(p3f a, p3f b) noexcept
    {
        return _mm_add_ps(a, b);
    }

    p3i p3i_add(p3i a, p3i b) noexcept
    {
        return _mm_add_epi32(a, b);
    }

    p3i p3i_sub(p3i a, p3i b) noexcept
    {
        return _mm_sub_epi32(a, b);
    }

    p3i p3i_and(p3i a, p3i b) noexcept
    {
        return _mm_and_si128(a, b);
    }

    p3f p3f_and(p3f a, p3f b) noexcept
    {
        return _mm_and_ps(a, b);
    }

    p3f p3f_mul(p3f a, p3f b) noexcept
    {
        return _mm_mul_ps(a, b);
    }

    p3f p3f_mul(float a, p3f b) noexcept
    {
        return _mm_mul_ps(b, _mm_set1_ps(a));
    }

    p3i p3i_mul(p3i a, p3i b) noexcept
    {
        return _mm_mullo_epi32(a, b);
    }

    p3f p3f_div(p3f a, p3f b) noexcept
    {
        return _mm_div_ps(a, b);
    }

    p3f p3f_recip(p3f a) noexcept
    {
        return _mm_rcp_ps(a);
    }

    p3f p3f_fma(p3f a, p3f b, p3f c) noexcept
    {
        return _mm_fmadd_ps(a, b, c);
    }

    p3f p3f_fma(float a, p3f b, p3f c) noexcept
    {
        return _mm_fmadd_ps(_mm_set1_ps(a), b, c);
    }

    p3f p3f_mid(p3f a, p3f b) noexcept
    {
        return _mm_mul_ps(_mm_add_ps(a, b), _mm_set1_ps(0.5f));
    }

    p3f p3f_mid(p3f a, p3f b, p3f c) noexcept
    {
        return _mm_mul_ps(_mm_add_ps(_mm_add_ps(a, b), c), _mm_set1_ps(1.0f / 3.0f));
    }

    p3f p3f_lerp(p3f a, p3f b, float t) noexcept
    {
        return _mm_fmadd_ps(_mm_set1_ps(t), _mm_sub_ps(b, a), a);
    }

    p3f p3f_lerp(p3f a, p3f b, p3f t) noexcept
    {
        return _mm_fmadd_ps(t, _mm_sub_ps(b, a), a);
    }

    bool p3f_in_aabb(p3f x, p3f box0, p3f box1) noexcept
    {
        __m128 mask = _mm_and_ps(_mm_cmp_ps(x, box0, _CMP_GE_OQ),
            _mm_cmp_ps(x, box1, _CMP_LE_OQ));
        return (_mm_movemask_ps(mask) & 0x7) == 0x7;
    }

    p3f p3f_proj_to_aabb(p3f x, p3f box0, p3f box1) noexcept
    {
        return _mm_max_ps(_mm_min_ps(x, box1), box0);
    }

    p3f p3f_mask_is_almost_zero(p3f x) noexcept
    {
        return _mm_cmp_ps(p3f_abs(x), _mm_set1_ps(1e-10f), _CMP_LT_OQ);
    }

    p3f p3f_switch(p3f zero, p3f one, p3f mask) noexcept
    {
        return _mm_blendv_ps(zero, one, mask);
    }

    p3i p3i_in_range(p3i x, p3i box0, p3i box1) noexcept
    {
        p3i ret = _mm_or_si128(_mm_cmpeq_epi32(x, box0), _mm_cmpgt_epi32(x, box0));
        ret = _mm_and_si128(ret, _mm_cmplt_epi32(x, box1));
        return ret;
    }

    bool p3i_in_aabb(p3i x, p3i box0, p3i box1) noexcept
    {
        p3i ret = _mm_or_si128(_mm_cmpeq_epi32(x, box0), _mm_cmpgt_epi32(x, box0));
        ret = _mm_and_si128(ret, _mm_cmplt_epi32(x, box1));
        return (_mm_movemask_epi8(ret) & 0xfff) == 0xfff;
    }

    bool p3i_is_zero(p3i x) noexcept
    {
        return _mm_testz_si128(p3i_set(0xffffffff, 0xffffffff, 0xffffffff), x);
    }

    p3i p3i_clamp(p3i x, p3i box0, p3i box1) noexcept
    {
        return _mm_min_epi32(_mm_max_epi32(x, box0), box1);
    }

    p3f p3f_clamp_zero(p3f x) noexcept
    {
        return _mm_max_ps(x, _mm_setzero_ps());
    }

    p3f p3f_clamp(p3f x, float x0, float x1) noexcept
    {
        return _mm_max_ps(_mm_min_ps(x, _mm_set1_ps(x1)), _mm_set1_ps(x0));
    }

    p3f p3f_xy(p3f x) noexcept
    {
        return _mm_movelh_ps(x, _mm_setzero_ps());
    }

    float p3f_addxy(p3f x) noexcept
    {
        return _mm_cvtss_f32(_mm_add_ps(x, _mm_movehdup_ps(x)));
    }

    bool intersect_ray_aabb(p3f o, p3f d, p3f box0, p3f box1, float& t0, float& t1) noexcept
    {
        const __m128 cutoff = p3f_set(1e-8f);
        __m128 valid_mask = _mm_cmp_ps(p3f_abs(d), cutoff, _CMP_GT_OQ);
        int valid = _mm_movemask_ps(valid_mask);
        p3f dd = _mm_blendv_ps(cutoff, d, valid_mask); // avoid divisions by zero

        // TODO: profile this on d=0x`
        alignas(16) float k0[4];
        _mm_store_ps(k0, _mm_div_ps(_mm_sub_ps(box0, o), dd));

        alignas(16) float k1[4];
        _mm_store_ps(k1, _mm_div_ps(_mm_sub_ps(box1, o), dd));

        float tmin = 0.0f, tmax = 1e30f;

        for (int d = 0; d < 3; d++) {
            if (valid & (1 << d)) {
                tmin = std::max(tmin, std::min(k0[d], k1[d]));
                tmax = std::min(tmax, std::max(k0[d], k1[d]));
            }
        }

        t0 = tmin;
        t1 = tmax;
        return (tmax > 0 && tmin < tmax);
    }
        
    bool intersect_aabb_aabb(p3f a0, p3f a1, p3f b0, p3f b1) noexcept
    {
        p3f acent = p3f_mid(a0, a1);
        p3f bcent = p3f_mid(b0, b1);
        p3f ahw = p3f_mul(0.5f, p3f_sub(a1, a0));
        p3f bhw = p3f_mul(0.5f, p3f_sub(b1, b0));

        int m = _mm_movemask_ps(_mm_cmp_ps(
            p3f_abs(p3f_sub(acent, bcent)), 
            p3f_add(ahw, bhw),
            _CMP_GT_OQ));

        return (m & 0x7) != 0;
    }
        
    void tri_transpose_inplace(p3f& a, p3f& b, p3f& c) noexcept
    {
        p3f tmp3, tmp2, tmp1, tmp0;
        tmp0 = _mm_unpacklo_ps(a, b);
        tmp2 = _mm_unpacklo_ps(c, c);
        tmp1 = _mm_unpackhi_ps(a, b);
        tmp3 = _mm_unpackhi_ps(c, c);
        a = _mm_movelh_ps(tmp0, tmp2);
        b = _mm_movehl_ps(tmp2, tmp0);
        c = _mm_movelh_ps(tmp1, tmp3);
        //d := _mm_movehl_ps(tmp3, tmp1);
    }

#elif defined(WCORE_ARM64)

    // Some compilers alias all NEON vector types to one type. Do not overload functions on them.

    // Returns (a.y, a.z, a.x, a.x).
    static inline float32x4_t yzx(float32x4_t a) noexcept
    {
        return vcopyq_laneq_f32(vextq_f32(a, a, 1), 2, a, 0);
    }

    // Returns true if all bits are set in the lowest 3 lanes.
    static inline bool all_xyz(uint32x4_t mask) noexcept
    {
        return vminvq_u32(vsetq_lane_u32(0xffffffff, mask, 3)) == 0xffffffff;
    }

    // Returns true if any bit is set in the lowest 3 lanes.
    static inline bool any_xyz(uint32x4_t mask) noexcept
    {
        return vmaxvq_u32(vsetq_lane_u32(0, mask, 3)) != 0;
    }

    // Returns the lowest of the first 3 coordinates of x in all lanes.
    static inline float32x4_t min_xyz(float32x4_t x) noexcept
    {
        return vdupq_n_f32(vminnmvq_f32(vcopyq_laneq_f32(x, 3, x, 0)));
    }

    p3f p3f_zero(void) noexcept
    {
        return vdupq_n_f32(0);
    }

    p3f p3f_set(float x) noexcept
    {
        return vsetq_lane_f32(0, vdupq_n_f32(x), 3);
    }

    p3f p3f_set(float x, float y, float z) noexcept
    {
        const float t[4] = { x, y, z, 0 };
        return vld1q_f32(t);
    }

    p3f p3f_set(const float* x)
    {
        return vld1q_f32(x);
    }

    p3i p3i_zero(void) noexcept
    {
        return vdupq_n_s32(0);
    }

    p3i p3i_set(int x) noexcept
    {
        return vsetq_lane_s32(0, vdupq_n_s32(x), 3);
    }

    p3i p3i_set(int x, int y, int z) noexcept
    {
        const int32_t t[4] = { x, y, z, 0 };
        return vld1q_s32(t);
    }

    p3i p3i_set(const int* x) noexcept
    {
        return vld1q_s32(x);
    }

    p3f p3f_set(p3f p) noexcept
    {
        return vsetq_lane_f32(0, p, 3);
    }

    void p3f_store(float* x, p3f pt)
    {
        vst1_f32(x, vget_low_f32(pt));
        vst1q_lane_f32(x + 2, pt, 2);
    }

    void p3i_store(int* x, p3i pt) noexcept
    {
        vst1_s32(x, vget_low_s32(pt));
        vst1q_lane_s32(x + 2, pt, 2);
    }

    p3i p3f_to_p3i(const p3f a) noexcept
    {
        return vcvtmq_s32_f32(a);
    }

    p3f p3i_to_p3f(const p3i a) noexcept
    {
        return vcvtq_f32_s32(a);
    }

    p3i p3f_as_p3i(p3f a) noexcept
    {
        return vreinterpretq_s32_f32(a);
    }

    p3f p3i_as_p3f(p3i a) noexcept
    {
        return vreinterpretq_f32_s32(a);
    }

    void p3f_to_int(const p3f a, int& x, int& y, int& z) noexcept
    {
        const int32x4_t rounded = vcvtmq_s32_f32(a);
        x = vgetq_lane_s32(rounded, 0);
        y = vgetq_lane_s32(rounded, 1);
        z = vgetq_lane_s32(rounded, 2);
    }

    float p3f_get(p3f x, int i) noexcept
    {
        float t[4];
        vst1q_f32(t, x);
        return t[i];
    }

    int p3i_get(p3i x, int i) noexcept
    {
        int32_t t[4];
        vst1q_s32(t, x);
        return t[i];
    }

    int p3i_sum(p3i x) noexcept
    {
        return vaddvq_s32(vsetq_lane_s32(0, x, 3));
    }

    bool p3i_equal(p3i x, p3i y) noexcept
    {
        return all_xyz(vceqq_s32(x, y));
    }

    // Returns an integer mask with bits set at positions, where the coordinates of x
    // are equal to the minimal coordinate. Only the lowest 3 coordinates are considered.
    int p3f_min_mask(p3f x) noexcept
    {
        const uint32x4_t mask = vceqq_f32(x, min_xyz(x));
        return (vgetq_lane_u32(mask, 0) & 1) | (vgetq_lane_u32(mask, 1) & 2) | (vgetq_lane_u32(mask, 2) & 4);
    }

    p3f p3f_min_mask_full(p3f x) noexcept
    {
        return vreinterpretq_f32_u32(vceqq_f32(x, min_xyz(x)));
    }

    float p3f_max(p3f a) noexcept
    {
        return vmaxnmvq_f32(vcopyq_laneq_f32(a, 3, a, 0));
    }

    p3f p3f_abs(p3f x) noexcept
    {
        return vabsq_f32(x);
    }

    p3f p3f_sign(p3f x) noexcept
    {
        // 1.0f with copied sign from x
        return vbslq_f32(vdupq_n_u32(0x80000000), x, vdupq_n_f32(1.0f));
    }

    p3i p3f_isign(p3f x) noexcept
    {
        // 0xffffffff if x negative, 0x0 if positive
        const int32x4_t s = vshrq_n_s32(vreinterpretq_s32_f32(x), 31);
        return vorrq_s32(s, vdupq_n_s32(1));
    }

    p3f p3f_floor(p3f x) noexcept
    {
        return vrndmq_f32(x);
    }

    float p3f_dot(p3f a, p3f b) noexcept
    {
        return vaddvq_f32(vsetq_lane_f32(0, vmulq_f32(a, b), 3));
    }

    p3f p3f_cross(p3f a, p3f b) noexcept
    {
        const float32x4_t zxy = vfmsq_f32(vmulq_f32(a, yzx(b)), yzx(a), b);
        return vsetq_lane_f32(0, yzx(zxy), 3);
    }

    p3f p3f_normalize(p3f a) noexcept
    {
        return vdivq_f32(a, vdupq_n_f32(p3f_len(a)));
    }

    p3f p3f_sub(p3f a, p3f b) noexcept
    {
        return vsubq_f32(a, b);
    }

    p3f p3f_add(float a, p3f b) noexcept
    {
        return vaddq_f32(vdupq_n_f32(a), b);
    }

    p3f p3f_add(p3f a, p3f b) noexcept
    {
        return vaddq_f32(a, b);
    }

    p3f p3f_and(p3f a, p3f b) noexcept
    {
        return vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(a), vreinterpretq_u32_f32(b)));
    }

    p3i p3i_add(p3i a, p3i b) noexcept
    {
        return vaddq_s32(a, b);
    }

    p3i p3i_sub(p3i a, p3i b) noexcept
    {
        return vsubq_s32(a, b);
    }

    p3i p3i_and(p3i a, p3i b) noexcept
    {
        return vandq_s32(a, b);
    }

    p3f p3f_mul(p3f a, p3f b) noexcept
    {
        return vmulq_f32(a, b);
    }

    p3f p3f_mul(float a, p3f b) noexcept
    {
        return vmulq_n_f32(b, a);
    }

    p3i p3i_mul(p3i a, p3i b) noexcept
    {
        return vmulq_s32(a, b);
    }

    p3f p3f_div(p3f a, p3f b) noexcept
    {
        return vdivq_f32(a, b);
    }

    p3f p3f_recip(p3f a) noexcept
    {
        return vdivq_f32(vdupq_n_f32(1.0f), a);
    }

    p3f p3f_fma(p3f a, p3f b, p3f c) noexcept
    {
        return vfmaq_f32(c, a, b);
    }

    p3f p3f_fma(float a, p3f b, p3f c) noexcept
    {
        return vfmaq_f32(c, vdupq_n_f32(a), b);
    }

    p3f p3f_mid(p3f a, p3f b) noexcept
    {
        return vmulq_n_f32(vaddq_f32(a, b), 0.5f);
    }

    p3f p3f_mid(p3f a, p3f b, p3f c) noexcept
    {
        return vmulq_n_f32(vaddq_f32(vaddq_f32(a, b), c), 1.0f / 3.0f);
    }

    p3f p3f_lerp(p3f a, p3f b, float t) noexcept
    {
        return vfmaq_f32(a, vdupq_n_f32(t), vsubq_f32(b, a));
    }

    p3f p3f_lerp(p3f a, p3f b, p3f t) noexcept
    {
        return vfmaq_f32(a, t, vsubq_f32(b, a));
    }

    bool p3f_in_aabb(p3f x, p3f box0, p3f box1) noexcept
    {
        return all_xyz(vandq_u32(vcgeq_f32(x, box0), vcleq_f32(x, box1)));
    }

    p3f p3f_proj_to_aabb(p3f x, p3f box0, p3f box1) noexcept
    {
        return vmaxnmq_f32(vminnmq_f32(x, box1), box0);
    }

    p3f p3f_mask_is_almost_zero(p3f x) noexcept
    {
        return vreinterpretq_f32_u32(vcltq_f32(vabsq_f32(x), vdupq_n_f32(1e-10f)));
    }

    p3f p3f_switch(p3f zero, p3f one, p3f mask) noexcept
    {
        // Only the sign bits of mask are significant, like in SSE4.1 blendv.
        const int32x4_t sel = vshrq_n_s32(vreinterpretq_s32_f32(mask), 31);
        return vbslq_f32(vreinterpretq_u32_s32(sel), one, zero);
    }

    p3i p3i_in_range(p3i x, p3i box0, p3i box1) noexcept
    {
        return vreinterpretq_s32_u32(vandq_u32(vcgeq_s32(x, box0), vcltq_s32(x, box1)));
    }

    bool p3i_in_aabb(p3i x, p3i box0, p3i box1) noexcept
    {
        return all_xyz(vandq_u32(vcgeq_s32(x, box0), vcltq_s32(x, box1)));
    }

    bool p3i_is_zero(p3i x) noexcept
    {
        return !any_xyz(vreinterpretq_u32_s32(x));
    }

    p3i p3i_clamp(p3i x, p3i box0, p3i box1) noexcept
    {
        return vminq_s32(vmaxq_s32(x, box0), box1);
    }

    p3f p3f_clamp_zero(p3f x) noexcept
    {
        return vmaxnmq_f32(x, vdupq_n_f32(0));
    }

    p3f p3f_clamp(p3f x, float x0, float x1) noexcept
    {
        return vmaxnmq_f32(vminnmq_f32(x, vdupq_n_f32(x1)), vdupq_n_f32(x0));
    }

    p3f p3f_xy(p3f x) noexcept
    {
        return vcombine_f32(vget_low_f32(x), vdup_n_f32(0));
    }

    float p3f_addxy(p3f x) noexcept
    {
        return vaddv_f32(vget_low_f32(x));
    }

    bool intersect_ray_aabb(p3f o, p3f d, p3f box0, p3f box1, float& t0, float& t1) noexcept
    {
        const float32x4_t cutoff = vdupq_n_f32(1e-8f);
        const uint32x4_t valid_mask = vcgtq_f32(vabsq_f32(d), cutoff);
        const float32x4_t dd = vbslq_f32(valid_mask, d, cutoff); // avoid divisions by zero
        const float32x4_t k0 = vdivq_f32(vsubq_f32(box0, o), dd);
        const float32x4_t k1 = vdivq_f32(vsubq_f32(box1, o), dd);

        // Lanes that are not valid must not constrain the interval.
        float32x4_t kmin = vbslq_f32(valid_mask, vminnmq_f32(k0, k1), vdupq_n_f32(0.0f));
        float32x4_t kmax = vbslq_f32(valid_mask, vmaxnmq_f32(k0, k1), vdupq_n_f32(1e30f));
        kmin = vsetq_lane_f32(0.0f, kmin, 3);
        kmax = vsetq_lane_f32(1e30f, kmax, 3);

        t0 = vmaxnmvq_f32(kmin);
        t1 = vminnmvq_f32(kmax);
        return (t1 > 0 && t0 < t1);
    }

    bool intersect_aabb_aabb(p3f a0, p3f a1, p3f b0, p3f b1) noexcept
    {
        p3f acent = p3f_mid(a0, a1);
        p3f bcent = p3f_mid(b0, b1);
        p3f ahw = p3f_mul(0.5f, p3f_sub(a1, a0));
        p3f bhw = p3f_mul(0.5f, p3f_sub(b1, b0));

        return any_xyz(vcgtq_f32(vabsq_f32(vsubq_f32(acent, bcent)), vaddq_f32(ahw, bhw)));
    }

    void tri_transpose_inplace(p3f& a, p3f& b, p3f& c) noexcept
    {
        const float32x4_t tmp0 = vzip1q_f32(a, b);
        const float32x4_t tmp1 = vzip2q_f32(a, b);
        const float32x4_t tmp2 = vzip1q_f32(c, c);
        const float32x4_t tmp3 = vzip2q_f32(c, c);
        a = vcombine_f32(vget_low_f32(tmp0), vget_low_f32(tmp2));
        b = vcombine_f32(vget_high_f32(tmp0), vget_high_f32(tmp2));
        c = vcombine_f32(vget_low_f32(tmp1), vget_low_f32(tmp3));
    }

#endif

    float p3f_lensq(p3f a) noexcept
    {
        return p3f_dot(a, a);
    }

    float p3f_len(p3f a) noexcept
    {
        return sqrtf(p3f_dot(a, a));
    }

    float p3f_dist(p3f a, p3f b) noexcept
    {
        return p3f_len(p3f_sub(a, b));
    }

    float p3f_distsq(p3f a, p3f b) noexcept
    {
        return p3f_lensq(p3f_sub(a, b));
    }

    float intersect_ray_aabb(p3f o, p3f d, p3f box0, p3f box1) noexcept
    {
        float t0, t1;
        if (!intersect_ray_aabb(o, d, box0, box1, t0, t1))
            return -1;

        return t0;
    }
};
