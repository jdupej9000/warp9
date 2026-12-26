#include "search_impl.h"
#include "utils.h"
#include "vec_math.h"
#include <cmath>

namespace warpcore::impl
{
#if defined(WCORE_AVX2)
    // Vert is assumed to be in an AoSoA order {x0,y0,z0,x1,y1,z1,x2,y2,z2}, where each element contains
    // one register worth of coordinates. A register is currently 8 floats. The last such block may be
    // partially filled, where each of the x0..z2 elements only has valid data in its lower k lanes. The
    // content of the other lanes does not matter. It is advisable though to fill that with valid data
    // (e.g. repeated lower lanes) so that the arithmetic does not generate expensive NaNs.
    __declspec(noalias) void _raytri(p3f orig, p3f dir, const float* vert, int n, __m256& bestu, __m256& bestv, __m256& bestt, __m256i& besti) noexcept
    {
        constexpr int VectorSize = 8;

        // Moller-Trumbore intersection algorithm, vectorized
        constexpr float EPS = 1e-30f;
        const __m256i rng = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);

        __m256 o = _mm256_set_m128(orig, orig);
        __m256 d = _mm256_set_m128(dir, dir);

        for(int i = 0; i < n; i += VectorSize) {
            __m256 mask = _mm256_castsi256_ps(_mm256_cmpgt_epi32(_mm256_set1_epi32(n - i), rng));

            //const float* vert_base = vert + 9 * (i & (~(VectorSize - 1)));
            const float* vert_base = vert + 9 * i;

            const __m256 ax = _mm256_loadu_ps(vert_base);
            const __m256 ay = _mm256_loadu_ps(vert_base + 1 * VectorSize);
            const __m256 az = _mm256_loadu_ps(vert_base + 2 * VectorSize);

            const __m256 e1x = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 3 * VectorSize), ax);
            const __m256 e1y = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 4 * VectorSize), ay);
            const __m256 e1z = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 5 * VectorSize), az);

            const __m256 e2x = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 6 * VectorSize), ax);
            const __m256 e2y = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 7 * VectorSize), ay);
            const __m256 e2z = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 8 * VectorSize), az);

            __m256 px = _mm256_undefined_ps(), py = _mm256_undefined_ps(), pz = _mm256_undefined_ps();
            cross(_mm256_permute_ps(d, 0b00000000), _mm256_permute_ps(d, 0b01010101), _mm256_permute_ps(d, 0b10101010),
                e2x, e2y, e2z, px, py, pz);

            __m256 det = dot(e1x, e1y, e1z, px, py, pz);
            
            mask = _mm256_and_ps(mask, _mm256_cmp_ps(_mm256_abs_ps(det), _mm256_set1_ps(EPS), _CMP_GT_OQ));
            if(_mm256_testz_ps(mask, mask))
                continue;

            __m256 inv_det = _mm256_rcp_ps(det);
            __m256 sx = _mm256_sub_ps(_mm256_permute_ps(o, 0b00000000), ax);
            __m256 sy = _mm256_sub_ps(_mm256_permute_ps(o, 0b01010101), ay);
            __m256 sz = _mm256_sub_ps(_mm256_permute_ps(o, 0b10101010), az);

            __m256 u = _mm256_mul_ps(dot(sx, sy, sz, px, py, pz), inv_det);

            mask = _mm256_and_ps(mask, mask_positive(u));
            mask = _mm256_and_ps(mask, _mm256_cmp_ps(u, _mm256_set1_ps(1), _CMP_LE_OQ));

            __m256 qx = _mm256_undefined_ps(), qy = _mm256_undefined_ps(), qz = _mm256_undefined_ps();
            cross(sx, sy, sz, e1x, e1y, e1z, qx, qy, qz);

            __m256 v = dot(_mm256_permute_ps(d, 0b00000000), _mm256_permute_ps(d, 0b01010101), _mm256_permute_ps(d, 0b10101010), qx, qy, qz);
            v = _mm256_mul_ps(v, inv_det);

            mask = _mm256_and_ps(mask, mask_positive(v));
            mask = _mm256_and_ps(mask, _mm256_cmp_ps(_mm256_add_ps(u, v), _mm256_set1_ps(1), _CMP_LE_OQ));

            if (_mm256_testz_ps(mask, mask))
                continue;

            __m256 tt = dot(e2x, e2y, e2z, qx, qy, qz);
            tt = _mm256_mul_ps(tt, inv_det);

            mask = _mm256_and_ps(mask, mask_positive(tt));
            mask = _mm256_and_ps(mask, _mm256_cmp_ps(tt, bestt, _CMP_LT_OQ));

            bestt = _mm256_blendv_ps(bestt, tt, mask);
            bestu = _mm256_blendv_ps(bestu, u, mask);
            bestv = _mm256_blendv_ps(bestv, v, mask);
            besti = _mm256_blendv_epi8(besti, 
                _mm256_add_epi32(rng, _mm256_set1_epi32(i)), 
                _mm256_castps_si256(mask));
        }
    }

    // For the layout of vert, see _raytri.
    __declspec(noalias) int _pttri(p3f orig, const float* vert, int n, p3f& retBary, p3f& retPt, float& retDist)
    {
        constexpr int VectorSize = 8;

        if (n == 0) return -1;

        const __m256i rng = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
        __m256 dist_best = _mm256_set1_ps(1e20f);
        __m256 u_best = _mm256_setzero_ps(), v_best = _mm256_setzero_ps();
        __m256i i_best = _mm256_setzero_si256();
        __m256 o = _mm256_set_m128(orig, orig);

        // This loop is a vectorized form of what's in Embree: 
        // https://github.com/RenderKit/embree/blob/master/tutorials/common/math/closest_point.h
        for (int i = 0; i < n; i += VectorSize) {
            const float* vert_base = vert + i * 9;
            __m256 mask = _mm256_castsi256_ps(_mm256_cmpgt_epi32(_mm256_set1_epi32(n - i), rng));

            __m256 u = _mm256_setzero_ps(), v = _mm256_setzero_ps();

            // load a
            const __m256 ax = _mm256_loadu_ps(vert_base);
            const __m256 ay = _mm256_loadu_ps(vert_base + 1 * VectorSize);
            const __m256 az = _mm256_loadu_ps(vert_base + 2 * VectorSize);

            // ab = b - a
            const __m256 abx = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 3 * VectorSize), ax);
            const __m256 aby = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 4 * VectorSize), ay);
            const __m256 abz = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 5 * VectorSize), az);

            // ac = c - a
            const __m256 acx = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 6 * VectorSize), ax);
            const __m256 acy = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 7 * VectorSize), ay);
            const __m256 acz = _mm256_sub_ps(_mm256_loadu_ps(vert_base + 8 * VectorSize), az);

            // ap = p - a
            const __m256 apx = _mm256_sub_ps(_mm256_permute_ps(o, 0b00000000), ax);
            const __m256 apy = _mm256_sub_ps(_mm256_permute_ps(o, 0b01010101), ay);
            const __m256 apz = _mm256_sub_ps(_mm256_permute_ps(o, 0b10101010), az);

            // d1 = dot(ab, ap); d2 = dot(ac, ap);
            __m256 d1 = dot(abx, aby, abz, apx, apy, apz);
            __m256 d2 = dot(acx, acy, acz, apx, apy, apz);

            // if (d1 <= 0.f && d2 <= 0.f) return a;
            __m256 m1 = _mm256_and_ps(mask_negative(d1), mask_negative(d2));
            __m256 m123456 = m1;
            //u = _mm256_blendv_ps(u, _mm256_setzero_ps(), m1); // these lanes are already zero
            //v = _mm256_blendv_ps(v, _mm256_setzero_ps(), m1);

            // bp = p - b
            const __m256 bpx = _mm256_sub_ps(_mm256_permute_ps(o, 0b00000000), _mm256_loadu_ps(vert_base + 3 * VectorSize));
            const __m256 bpy = _mm256_sub_ps(_mm256_permute_ps(o, 0b01010101), _mm256_loadu_ps(vert_base + 4 * VectorSize));
            const __m256 bpz = _mm256_sub_ps(_mm256_permute_ps(o, 0b10101010), _mm256_loadu_ps(vert_base + 5 * VectorSize));
            
            // d3 = dot(ab, bp); d4 = dot(ac, bp);
            __m256 d3 = dot(abx, aby, abz, bpx, bpy, bpz);
            __m256 d4 = dot(acx, acy, acz, bpx, bpy, bpz);

            // if (d3 >= 0.f && d4 <= d3) return b;
            __m256 m2 = _mm256_and_ps(mask_positive(d3), _mm256_cmp_ps(d4, d3, _CMP_LE_OQ));
            m123456 = _mm256_or_ps(m123456, m2);            
            u = blend_in(u, _mm256_set1_ps(1.0f), m2);
            //v = _mm256_blendv_ps(v, _mm256_setzero_ps(), m2); // these lanes are already zero

            // cp = p - c
            const __m256 cpx = _mm256_sub_ps(_mm256_permute_ps(o, 0b00000000), _mm256_loadu_ps(vert_base + 6 * VectorSize));
            const __m256 cpy = _mm256_sub_ps(_mm256_permute_ps(o, 0b01010101), _mm256_loadu_ps(vert_base + 7 * VectorSize));
            const __m256 cpz = _mm256_sub_ps(_mm256_permute_ps(o, 0b10101010), _mm256_loadu_ps(vert_base + 8 * VectorSize));

            // d5 = dot(ab, cp); d6 = dot(ac, cp);
            __m256 d5 = dot(abx, aby, abz, cpx, cpy, cpz);
            __m256 d6 = dot(acx, acy, acz, cpx, cpy, cpz);

            // if (d6 >= 0.f && d5 <= d6) return c;
            __m256 m3 = _mm256_and_ps(mask_positive(d6), _mm256_cmp_ps(d5, d6, _CMP_LE_OQ));
            m123456 = _mm256_or_ps(m123456, m3);            
            v = blend_in(v, _mm256_set1_ps(1.0f), m3);
            //u = _mm256_blendv_ps(u, _mm256_setzero_ps(), m3); 

            // const float vc = d1 * d4 - d3 * d2;
            __m256 vc = _mm256_sub_ps(_mm256_mul_ps(d1, d4), _mm256_mul_ps(d3, d2));

            // if (vc <= 0.f && d1 >= 0.f && d3 <= 0.f) {...
            __m256 m4 = _mm256_and_ps(mask_negative(vc),
                _mm256_and_ps(mask_positive(d1), mask_negative(d3)));                                        
            m123456 = _mm256_or_ps(m123456, m4);            
            if (!_mm256_testz_ps(m4, mask)) {
                __m256 t = _mm256_div_ps(d1, _mm256_sub_ps(d1, d3));
                u = blend_in(u, t, m4);
                //v = _mm256_blendv_ps(v, _mm256_setzero_ps(), m4); // these lanes are already zero
            }

            // const float vb = d5 * d2 - d1 * d6;
            __m256 vb = _mm256_sub_ps(_mm256_mul_ps(d5, d2), _mm256_mul_ps(d1, d6));

            // if (vb <= 0.f && d2 >= 0.f && d6 <= 0.f) { ...
            __m256 m5 = _mm256_and_ps(mask_negative(vb),
                _mm256_and_ps(mask_positive(d2), mask_negative(d6)));
            m123456 = _mm256_or_ps(m123456, m5);            
            if (!_mm256_testz_ps(m5, mask)) {
                __m256 t = _mm256_div_ps(d2, _mm256_sub_ps(d2, d6));
                v = blend_in(v, t, m5);
                //u = _mm256_blendv_ps(u, _mm256_setzero_ps(), m5); // these lanes are already zero
            }

            // const float va = d3 * d6 - d5 * d4;
            __m256 va = _mm256_sub_ps(_mm256_mul_ps(d3, d6), _mm256_mul_ps(d5, d4));
            
            //if (va <= 0.f && (d4 - d3) >= 0.f && (d5 - d6) >= 0.f) { ...
            __m256 m6 = _mm256_and_ps(  mask_negative(va),
                        _mm256_and_ps(  _mm256_cmp_ps(d4, d3, _CMP_GE_OQ),
                                        _mm256_cmp_ps(d5, d6, _CMP_GE_OQ)));
            m123456 = _mm256_or_ps(m123456, m6);            
            if (!_mm256_testz_ps(m6, mask)) {
                // const float v = (d4 - d3) / ((d4 - d3) + (d5 - d6));
                // return b + v * (c - b);
                __m256 d4d3 = _mm256_sub_ps(d4, d3);
                __m256 t = _mm256_div_ps(d4d3, _mm256_add_ps(d4d3, _mm256_sub_ps(d5, d6)));
                __m256 tc = _mm256_sub_ps(_mm256_set1_ps(1.0f), t);
                u = blend_in(u, tc, m6);
                v = blend_in(v, t, m6);
            }

            // m7 = mask & ~(m1 | m2 | ... | m6)           
            __m256 m7 = _mm256_andnot_ps(m123456, mask);

            // const float denom = 1.f / (va + vb + vc);
            // const float v = vb * denom;
            // const float w = vc * denom;
            __m256 denom = _mm256_rcp_ps(_mm256_add_ps(_mm256_add_ps(va, vb), vc));
            __m256 s = _mm256_mul_ps(vb, denom);
            __m256 t = _mm256_mul_ps(vc, denom);
            u = blend_in(u, s, m7);
            v = blend_in(v, t, m7);

            // convert from barycentric to cartesian
            __m256 rx = _mm256_fmadd_ps(u, abx, _mm256_fmadd_ps(v, acx, ax));
            __m256 ry = _mm256_fmadd_ps(u, aby, _mm256_fmadd_ps(v, acy, ay));
            __m256 rz = _mm256_fmadd_ps(u, abz, _mm256_fmadd_ps(v, acz, az));

            // calculate distance squared from p
            __m256 prx = _mm256_sub_ps(rx, _mm256_permute_ps(o, 0b00000000));
            __m256 pry = _mm256_sub_ps(ry, _mm256_permute_ps(o, 0b01010101));
            __m256 prz = _mm256_sub_ps(rz, _mm256_permute_ps(o, 0b10101010));
            __m256 dist2 = _mm256_fmadd_ps(prx, prx, 
                _mm256_add_ps(_mm256_mul_ps(pry, pry), _mm256_mul_ps(prz, prz)));

            // update uv, index on triangles that are closer in their lane
            __m256 mm = _mm256_and_ps(mask, _mm256_cmp_ps(dist2, dist_best, _CMP_LT_OQ));
            dist_best = _mm256_blendv_ps(dist_best, dist2, mm);
            u_best = _mm256_blendv_ps(u_best, u, mm);
            v_best = _mm256_blendv_ps(v_best, v, mm);
            i_best = _mm256_blendv_epi8(i_best, _mm256_set1_epi32(i), _mm256_castps_si256(mm));
        }

        int i = find_min_index(dist_best);
        //p3f& retBary, p3f& retPt, float& retDist
        int j = extract(i_best, i) + i;
        retDist = extract(dist_best, i);
        retBary = p3f_set(extract(u_best, i), extract(v_best, i), 0);
        
        p3f a, b, c;
        extract_aosoa_triangle<VectorSize>(vert, j, a, b, c);

        retPt = p3f_add(a, p3f_add(
                p3f_mul(p3f_broadcast<0>(retBary), p3f_sub(b, a)),
                p3f_mul(p3f_broadcast<1>(retBary), p3f_sub(c, a))));
        // p3f_from_bary(a, b, c, retBary);

        return j;
    }
#else
    // These functions read the same AoSoA layout as the vectorized ones, but test one triangle at a time.
    constexpr int VectorSize = 8;

    struct vec3
    {
        float x, y, z;
    };

    static inline vec3 sub(const vec3& a, const vec3& b) noexcept
    {
        return vec3{ a.x - b.x, a.y - b.y, a.z - b.z };
    }

    static inline float dot(const vec3& a, const vec3& b) noexcept
    {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    static inline vec3 cross(const vec3& a, const vec3& b) noexcept
    {
        return vec3{ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
    }

    static inline vec3 to_vec3(p3f a) noexcept
    {
        return vec3{ p3f_get<0>(a), p3f_get<1>(a), p3f_get<2>(a) };
    }

    // Extract the k-th vertex of the i-th triangle.
    static inline vec3 get_vertex(const float* vert, int i, int k) noexcept
    {
        const float* v = vert + 9 * (i & ~(VectorSize - 1)) + (i & (VectorSize - 1)) + 3 * VectorSize * k;
        return vec3{ v[0], v[VectorSize], v[2 * VectorSize] };
    }

    int _raytri(p3f orig, p3f dir, const float* vert, int n, float& bestu, float& bestv, float& bestt) noexcept
    {
        // Moller-Trumbore intersection algorithm
        constexpr float EPS = 1e-30f;
        const vec3 o = to_vec3(orig);
        const vec3 d = to_vec3(dir);
        int besti = -1;

        for (int i = 0; i < n; i++) {
            const vec3 a = get_vertex(vert, i, 0);
            const vec3 e1 = sub(get_vertex(vert, i, 1), a);
            const vec3 e2 = sub(get_vertex(vert, i, 2), a);

            const vec3 p = cross(d, e2);
            const float det = dot(e1, p);
            if (!(fabsf(det) > EPS))
                continue;

            const float inv_det = 1.0f / det;
            const vec3 s = sub(o, a);
            const float u = dot(s, p) * inv_det;
            if (!(u >= 0 && u <= 1))
                continue;

            const vec3 q = cross(s, e1);
            const float v = dot(d, q) * inv_det;
            if (!(v >= 0 && u + v <= 1))
                continue;

            const float t = dot(e2, q) * inv_det;
            if (t >= 0 && t < bestt) {
                bestt = t;
                bestu = u;
                bestv = v;
                besti = i;
            }
        }

        return besti;
    }

    // Find the barycentric coordinates u, v of the point in triangle abc that is the closest to p.
    // https://github.com/RenderKit/embree/blob/master/tutorials/common/math/closest_point.h
    static void closest_point(const vec3& p, const vec3& a, const vec3& b, const vec3& c, float& u, float& v) noexcept
    {
        const vec3 ab = sub(b, a);
        const vec3 ac = sub(c, a);
        u = 0;
        v = 0;

        const vec3 ap = sub(p, a);
        const float d1 = dot(ab, ap);
        const float d2 = dot(ac, ap);
        if (d1 <= 0 && d2 <= 0)
            return;

        const vec3 bp = sub(p, b);
        const float d3 = dot(ab, bp);
        const float d4 = dot(ac, bp);
        if (d3 >= 0 && d4 <= d3) {
            u = 1;
            return;
        }

        const vec3 cp = sub(p, c);
        const float d5 = dot(ab, cp);
        const float d6 = dot(ac, cp);
        if (d6 >= 0 && d5 <= d6) {
            v = 1;
            return;
        }

        const float vc = d1 * d4 - d3 * d2;
        if (vc <= 0 && d1 >= 0 && d3 <= 0) {
            u = d1 / (d1 - d3);
            return;
        }

        const float vb = d5 * d2 - d1 * d6;
        if (vb <= 0 && d2 >= 0 && d6 <= 0) {
            v = d2 / (d2 - d6);
            return;
        }

        const float va = d3 * d6 - d5 * d4;
        if (va <= 0 && d4 >= d3 && d5 >= d6) {
            v = (d4 - d3) / ((d4 - d3) + (d5 - d6));
            u = 1.0f - v;
            return;
        }

        const float denom = 1.0f / (va + vb + vc);
        u = vb * denom;
        v = vc * denom;
    }

    int _pttri(p3f orig, const float* vert, int n, p3f& retBary, p3f& retPt, float& retDist)
    {
        if (n == 0) return -1;

        const vec3 p = to_vec3(orig);
        float dist_best = 1e20f, u_best = 0, v_best = 0;
        vec3 pt_best = get_vertex(vert, 0, 0);
        int i_best = 0;

        for (int i = 0; i < n; i++) {
            const vec3 a = get_vertex(vert, i, 0);
            const vec3 b = get_vertex(vert, i, 1);
            const vec3 c = get_vertex(vert, i, 2);

            float u, v;
            closest_point(p, a, b, c, u, v);

            // convert from barycentric to cartesian
            const vec3 ab = sub(b, a);
            const vec3 ac = sub(c, a);
            const vec3 pt{ a.x + u * ab.x + v * ac.x, a.y + u * ab.y + v * ac.y, a.z + u * ab.z + v * ac.z };

            const vec3 r = sub(pt, p);
            const float dist = dot(r, r);
            if (dist < dist_best) {
                dist_best = dist;
                u_best = u;
                v_best = v;
                pt_best = pt;
                i_best = i;
            }
        }

        retDist = dist_best;
        retBary = p3f_set(u_best, v_best, 0);
        retPt = p3f_set(pt_best.x, pt_best.y, pt_best.z);
        return i_best;
    }
#endif
};
