#pragma once

#include "../config.h"
#include <cstddef>
#include <float.h>
#include <algorithm>
#include <bit>
#include <cstdint>
#include <memory.h>

#if defined(WCORE_X64)
#include <immintrin.h>
#elif defined(WCORE_ARM64)
#include <intrin.h>
#endif

// Equals to for(i=0, i < m; i++) if(allowed(i)) { fun; }
#define FOR_MASKED(i,m,allow,nallow,neg_allow,fun) { \
    constexpr size_t __bs = 32; \
    size_t __mb = round_up((int)(m), (int)(__bs)); \
    const int32_t __mask_ff = 0xffffffff; \
    const int32_t* __am = ((allow) == nullptr) ? &__mask_ff : (const int32_t*)(allow); \
    const size_t __mask_inc = ((allow) == nullptr) ? 0 : 1; \
    const int32_t __mmod = (neg_allow) ? 0xffffffff : 0x0; \
    for (size_t __ib = 0; __ib < __mb; __ib += __bs) { \
        int32_t __mask = *(__am) ^ __mmod; \
        __am += __mask_inc; \
        const size_t __ibs = std::min(__bs, (m) - __ib); \
        for (size_t __i = 0; __i < __ibs; __i++) { \
            if ((__mask >> __i) & 0x1) { \
                size_t i = __ib + __i; \
                fun \
            } \
        } \
        nallow += std::popcount((uint32_t)__mask); \
    } }

namespace warpcore::impl
{
    int decode_zigzag(unsigned int x);
    int round_down(int x, int blk);
    int round_up(int x, int blk);
	bool is_power_of_two(size_t x);
    float cumsum(const float* x, int n, float* sums);

    // Have the calling thread treat denormals as zeros, both in inputs and results.
    void set_denormals_to_zero(void);

    // Prefetch the cache line with p to all cache levels.
    inline void prefetch(const void* p)
    {
#if defined(WCORE_X64)
        _mm_prefetch((const char*)p, _MM_HINT_T0);
#elif defined(WCORE_ARM64)
        __prefetch(p);
#endif
    }

#if defined(WCORE_AVX2)
    // Find the first lane i in d that contains min(d). Then bestDist=d[i], bestIdx=idx[i], return i.
    int WCORE_VECCALL reduce_idxmin(const __m256 d, const __m256i idx, float& bestDist, int& bestIdx);   
#endif
 
    // Solve an overdetermined system of linear equations Ax=b when A is nrow x ncol and column-major.
    // Y is column-major or row-major (yrowmajor==true) nrow x nrhs. The resulting matrix must be ncol x nrhs. 
    // Returns true when successful, false when the system is rank-deficient. In either case, b is modified.
    bool solve_ls_chol(float* b, const float* a, const float* y, int nrow, int ncol, int nrhs, bool yrowmajor=false);  
    bool solve_ls_qr(float* b, const float* a, const float* y, int nrow, int ncol, int nrhs, bool yrowmajor=false);

    template<typename T>
    int binary_search(const T* x, int n, const T& v)
    {
        if (n < 1 || v < x[0])
            return 0;

        if (v > x[n-1])
            return n - 1;
        
        int il = 0;
        int ir = n - 1;

        int i = (il + ir) / 2;
        while (i != il) {
            if (x[i] <= v) {
                il = i;
            } else {
                ir = i;
            }
            i = (il + ir) / 2;		
        }		

        if (x[i] <= v)
            i = ir;

        return i;
    }

    template<typename T, int NDim>
    void get_row(const T* x, int n, int i, T* r)
    {
        for (int j = 0; j < NDim; j++)
            r[j] = x[j * n + i];
    }

    template<typename T, int NDim>
    void get_rows(const T* x, int n, const int* idx, int nidx, T* r)
    {
        for (int i = 0; i < nidx; i++) {
            for (int j = 0; j < NDim; j++) {
                r[NDim * i + j] = x[NDim * idx[i] + j];
            }
        }
    }

    template<typename T, int NDim>
    void put_row(T* x, int n, int i, const T* r)
    {
        for (int j = 0; j < NDim; j++)
            x[j * n + i] = r[j];
    }

    template<typename T, int NDim>
    void foreach_row(const T* x, int n, void (*fun)(const T* r, int i))
    {
        alignas(32) T r[NDim];
        for (int i = 0; i < n; i++) {
            get_row<T, NDim>(x, n, i, r);
            fun(r, i);
        }
    }

    template<typename T, int NDim, typename TAux>
    void foreach_row(const T* x, int n, TAux aux, void (*fun)(const T* r, int i, TAux aux))
    {
        alignas(32) T r[NDim];
        for (int i = 0; i < n; i++) {
            get_row<T, NDim>(x, n, i, r);
            fun(r, i, aux);
        }
    }


    template<typename T, int NDim>
    void foreach_row2(const T* x, const T* y, int n, void (*fun)(const T* r1, const T* r2, int i))
    {
        alignas(32) T r1[NDim];
        alignas(32) T r2[NDim];
        for (int i = 0; i < n; i++) {
            get_row<T, NDim>(x, n, i, r1);
            get_row<T, NDim>(y, n, i, r2);
            fun(r1, r2, i);
        }
    }

    template<typename T, int NDim, typename TAux>
    void foreach_row2(const T* x, const T* y, int n, TAux aux, void (*fun)(const T* r1, const T* r2, int i, TAux aux))
    {
        alignas(32) T r1[NDim];
        alignas(32) T r2[NDim];
        for (int i = 0; i < n; i++) {
            get_row<T, NDim>(x, n, i, r1);
            get_row<T, NDim>(y, n, i, r2);
            fun(r1, r2, i, aux);
        }
    }

    template<int NDim>
    float distsq(const float* x, int i0, int i1)
    {
        float sum = 0;
        for(int j = 0; j < NDim; j++) {
            const float d = x[j + i0 * NDim] - x[j + i1 * NDim];
            sum += d * d;
        }

        return sum;
    }

    template<typename T, int NDim, int NStride=1>
    void aos_to_soa(const T* x, int n, T* y)
    {
        for(int d = 0; d < NDim; d++) {
            for(int i = 0; i < n; i++) {
                *(y++) = x[(i * NDim + d) * NStride];
            }
        }
    }    

    template<typename T, int NDim, int NStride = 1>
    void soa_to_aos(T* x, int n, const T* y)
    {
        for (int d = 0; d < NDim; d++) {
            for (int i = 0; i < n; i++) {
                x[(i * NDim + d) * NStride] = *(y++);
            }
        }
    }

    template<typename T, size_t D>
    int compact_allowed(T* dest, const T* src, int n, const void* allow, bool neg_allow)
    {
        int ret = 0;
        size_t dest_idx = 0;
        FOR_MASKED(i, n, allow, ret, neg_allow, {
            for(size_t j = 0; j < D; j++)
                dest[dest_idx + j] = src[D * i + j];
            
            dest_idx += D;
            });
        return ret;
    }

    template<int NDim>
    int nearest(const float* x, int n, const float* t)
    {
        /*const __m256i rng = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
        __m256 bestDist = _mm256_set1_ps(FLT_MAX);
        __m256i bestIdx = _mm256_setzero_si256();

        const int nch = round_down(n, 8);
        for(int i = 0; i < nch; i += 8) {
            __m256 d = _mm256_setzero_ps();
            for(int k = 0; k < NDim; k++) {
                __m256 a = _mm256_loadu_ps(x + k * n + i);
                __m256 b = _mm256_broadcast_ss(t + k);
                __m256 c = _mm256_sub_ps(a, b);
                d = _mm256_fmadd_ps(c, c, d);
            }

            __m256 mask = _mm256_cmp_ps(bestDist, d, _CMP_GT_OQ);
            __m256i rngi = _mm256_add_epi32(rng, _mm256_set1_epi32(i));
            bestDist = _mm256_blendv_ps(bestDist, d, mask);
            bestIdx = _mm256_blendv_epi8(bestIdx, rngi, _mm256_castps_si256(mask));
        } 

        float retDist = FLT_MAX;
        int retIdx = 0;
        reduce_idxmin(bestDist, bestIdx, retDist, retIdx);*/

        const int nch = 0;
        float retDist = FLT_MAX;
        int retIdx = 0;
        for(int i = nch; i < n; i++) {
            float d = 0;
            for(int k = 0; k < NDim; k++) {
                const float c = x[k + NDim * i] - t[k];
                d += c * c;
            }

            if(d < retDist) {
                retDist = d;
                retIdx = i;
            }
        }

        return retIdx;
    }

    template<int NDim>
    inline int nearest(const float* x, int* ci, int n, int k, int i)
    {
        float d = FLT_MAX;
        int c = 0;
        for (int j = 0; j < k; j++) {
            const float d0 = distsq<NDim>(x, i, ci[j]);
            if (d0 < d) {
                d = d0;
                c = j;
            }
        }

        return c;
    }
}