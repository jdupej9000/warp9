#include "pcl_utils.h"
#include "vec_math.h"
#include "utils.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <unordered_set>
#include "../p3f.h"

using namespace std;

namespace warpcore::impl
{
#if defined(WCORE_AVX2)
    void pcl_center(const float* x, int d, int m, float* c)
    {
        WCORE_ASSERT(d <= 4);

        __m128 sum = _mm_setzero_ps();
        for (int i = 0; i < m; i++) {
            sum = _mm_add_ps(sum, _mm_loadu_ps(x + d * i));
        }

        sum = _mm_mul_ps(sum, _mm_set1_ps(1.0f / m));
        alignas(16) float sump[4];
        _mm_store_ps(sump, sum);

        for (int i = 0; i < d; i++)
            c[i] = sump[i];
    }

    void pcl_center(const float* x, const void* allow, int d, int m, float* c)
    {
        WCORE_ASSERT(d <= 4);

        __m128 sum = _mm_setzero_ps();
        int nallow = 0;
        FOR_MASKED(i, m, allow, nallow, false, {
            sum = _mm_add_ps(sum, _mm_loadu_ps(x + d * i));
            });

        sum = _mm_mul_ps(sum, _mm_set1_ps(1.0f / nallow));
        alignas(16) float sump[4];
        _mm_store_ps(sump, sum);

        for (int i = 0; i < d; i++)
            c[i] = sump[i];
    }

    float pcl_cs(const float* x, int d, int m, const float* offs)
    {
        WCORE_ASSERT(d <= 4);

        __m128 center = _mm_loadu_ps(offs);
        __m128 ssq = _mm_setzero_ps();

        for (int i = 0; i < m; i++) {
            __m128 xt = _mm_sub_ps(_mm_loadu_ps(x + d * i), center);
            ssq = _mm_fmadd_ps(xt, xt, ssq);
        }

        alignas(16) float ssqp[4];
        _mm_store_ps(ssqp, ssq);

        float ret = 0;
        for (int i = 0; i < d; i++)
            ret += ssqp[i];

        return sqrtf(ret / m);
    }

    float pcl_cs(const float* x, const void* allow, int d, int m, const float* offs)
    {
        WCORE_ASSERT(d <= 4);

        __m128 center = _mm_loadu_ps(offs);
        __m128 ssq = _mm_setzero_ps();
        int num_allowed = 0;

        FOR_MASKED(i, m, allow, num_allowed, false, {
            __m128 xt = _mm_sub_ps(_mm_loadu_ps(x + d * i), center);
            ssq = _mm_fmadd_ps(xt, xt, ssq);
            });

        alignas(16) float ssqp[4];
        _mm_store_ps(ssqp, ssq);

        float ret = 0;
        for (int i = 0; i < d; i++)
            ret += ssqp[i];

        return sqrtf(ret / num_allowed);
    }

    void pcl_transform(const float* x, int d, int m, bool add, float sc, const float* offs, float* y)
    {
        WCORE_ASSERT(d == 3);

        __m128 center = _mm_loadu_ps(offs);
        __m128 scale = _mm_set1_ps(sc);

        // TODO: unwrap by 4, loading 3 xmms in one pass
        for (int i = 0; i < m; i++) {
            float* yi = y + 3 * i;
            __m128 yy = add ? _mm_loadu_ps(yi) : _mm_setzero_ps();

            yy = _mm_fmadd_ps(_mm_sub_ps(_mm_loadu_ps(x + 3 * i), center), scale, yy);

            _mm_storel_pi((__m64*)yi, yy);
            ((int*)yi)[2] = _mm_extract_ps(yy, 2);
        }
    }

    void pcl_transform(const float* x, int d, int m, bool add, float sc, const float* offs, const float* rot, float* y)
    {
        WCORE_ASSERT(d == 3);

        __m128 center = _mm_loadu_ps(offs);
        __m128 scale = _mm_set1_ps(sc);

        __m128 rot0 = _mm_loadu_ps(rot);
        __m128 rot1 = _mm_loadu_ps(rot + 3);
        __m128 rot2 = _mm_loadu_ps(rot + 6);

        // TODO: unwrap by 4, loading 3 xmms in one pass
        for (int i = 0; i < m; i++) {
            float* yi = y + 3 * i;

            __m128 yy = add ? _mm_loadu_ps(yi) : _mm_setzero_ps();
            __m128 xt = _mm_sub_ps(_mm_loadu_ps(x + 3 * i), center);

            __m128 xtr0 = _mm_mul_ps(rot0, _mm_shuffle_ps(xt, xt, 0b00000000));
            __m128 xtr1 = _mm_mul_ps(rot1, _mm_shuffle_ps(xt, xt, 0b01010101));
            __m128 xtr2 = _mm_mul_ps(rot2, _mm_shuffle_ps(xt, xt, 0b10101010));
            __m128 xtr = _mm_add_ps(_mm_add_ps(xtr0, xtr1), xtr2);

            yy = _mm_fmadd_ps(scale, xtr, yy);

            _mm_storel_pi((__m64*)yi, yy);
            ((int*)yi)[2] = _mm_extract_ps(yy, 2);
        }
    }


    float pcl_rmse(const float* x, const float* y, int d, int m)
    {
        float rms = 0;
        int k = d * m;
        int k8 = round_down(k, 8);

        __m256 rms_accum = _mm256_setzero_ps();
        for (int i = 0; i < k8; i += 8) {
            const __m256 r = _mm256_sub_ps(_mm256_loadu_ps(x + i), _mm256_loadu_ps(y + i));
            rms_accum = _mm256_fmadd_ps(r, r, rms_accum);
        }

        for (size_t i = k8; i < k; i++) {
            float r = x[i] - y[i];
            rms += r * r;
        }

        rms += reduce_add(rms_accum);
        return sqrtf(rms / m);
    }

    float pcl_rmse(const float* x, const float* y, int d, int m, const void* allow, bool neg_allow)
    {
        __m128 sse = _mm_setzero_ps();
        int num_included = 0;

        FOR_MASKED(i, m, allow, num_included, neg_allow, {
            __m128 xyi = _mm_sub_ps(_mm_loadu_ps(x + 3 * i), _mm_loadu_ps(y + 3 * i));
            sse = _mm_fmadd_ps(xyi, xyi, sse);
            });

        sse = _mm_blend_ps(_mm_setzero_ps(), sse, 0b111);
        sse = _mm_hadd_ps(sse, sse);
        sse = _mm_hadd_ps(sse, sse);

        float rmse = sqrtf(_mm_cvtss_f32(sse) / d / num_included);
        return rmse;
    }

    void pcl_aabb(const float* x, int d, int m, float* x0, float* x1)
    {
        WCORE_ASSERT(d <= 4);

        if (m < 1)
            return;

        __m128 xmin = _mm_loadu_ps(x);
        __m128 xmax = xmin;

        for (int i = 0; i < m; i++) {
            __m128 xi = _mm_loadu_ps(x + d * i);
            xmin = _mm_min_ps(xi, xmin);
            xmax = _mm_max_ps(xi, xmax);
        }

        alignas(16) float xminp[4], xmaxp[4];
        _mm_store_ps(xminp, xmin);
        _mm_store_ps(xmaxp, xmax);

        for (int i = 0; i < d; i++) {
            x0[i] = xminp[i];
            x1[i] = xmaxp[i];
        }
    }

    int pcl_aabb(const float* x, int d, int m, float* x0, float* x1, const void* allow, bool neg_allow)
    {
        WCORE_ASSERT(d <= 4);

        if (m < 1)
            return 0;

        int num_included = 0;
        __m128 xmin = _mm_set1_ps(FLT_MAX);
        __m128 xmax = _mm_set1_ps(FLT_MIN);

        FOR_MASKED(i, m, allow, num_included, neg_allow, {
            __m128 xi = _mm_loadu_ps(x + 3 * i);
            xmin = _mm_min_ps(xi, xmin);
            xmax = _mm_max_ps(xi, xmax);
            });

        alignas(16) float xminp[4], xmaxp[4];
        _mm_store_ps(xminp, xmin);
        _mm_store_ps(xmaxp, xmax);

        for (int i = 0; i < d; i++) {
            x0[i] = xminp[i];
            x1[i] = xmaxp[i];
        }

        return num_included;
    }
#else
    void pcl_center(const float* x, int d, int m, float* c)
    {
        pcl_center(x, nullptr, d, m, c);
    }

    void pcl_center(const float* x, const void* allow, int d, int m, float* c)
    {
        WCORE_ASSERT(d <= 4);

        double sum[4] = { 0, 0, 0, 0 };
        int nallow = 0;
        FOR_MASKED(i, m, allow, nallow, false, {
            for (int j = 0; j < d; j++)
                sum[j] += x[d * i + j];
            });

        if (allow == nullptr)
            nallow = m;

        for (int j = 0; j < d; j++)
            c[j] = (float)(sum[j] / nallow);
    }

    float pcl_cs(const float* x, int d, int m, const float* offs)
    {
        return pcl_cs(x, nullptr, d, m, offs);
    }

    float pcl_cs(const float* x, const void* allow, int d, int m, const float* offs)
    {
        double ssq = 0;
        int num_allowed = 0;
        FOR_MASKED(i, m, allow, num_allowed, false, {
            for (int j = 0; j < d; j++) {
                const float r = x[d * i + j] - offs[j];
                ssq += r * r;
            }
            });

        if (allow == nullptr)
            num_allowed = m;

        return (float)sqrt(ssq / num_allowed);
    }

    void pcl_transform(const float* x, int d, int m, bool add, float sc, const float* offs, float* y)
    {
        WCORE_ASSERT(d == 3);

        for (int i = 0; i < m; i++) {
            for (int j = 0; j < 3; j++) {
                const float yy = add ? y[3 * i + j] : 0.0f;
                y[3 * i + j] = (x[3 * i + j] - offs[j]) * sc + yy;
            }
        }
    }

    void pcl_transform(const float* x, int d, int m, bool add, float sc, const float* offs, const float* rot, float* y)
    {
        WCORE_ASSERT(d == 3);

        for (int i = 0; i < m; i++) {
            const float x0 = x[3 * i] - offs[0];
            const float x1 = x[3 * i + 1] - offs[1];
            const float x2 = x[3 * i + 2] - offs[2];

            for (int j = 0; j < 3; j++) {
                const float yy = add ? y[3 * i + j] : 0.0f;
                y[3 * i + j] = (x0 * rot[j] + x1 * rot[3 + j] + x2 * rot[6 + j]) * sc + yy;
            }
        }
    }

    float pcl_rmse(const float* x, const float* y, int d, int m)
    {
        double sse = 0;
        for (int i = 0; i < d * m; i++) {
            const float r = x[i] - y[i];
            sse += r * r;
        }

        return (float)sqrt(sse / m);
    }

    float pcl_rmse(const float* x, const float* y, int d, int m, const void* allow, bool neg_allow)
    {
        double sse = 0;
        int num_included = 0;

        FOR_MASKED(i, m, allow, num_included, neg_allow, {
            for (int j = 0; j < 3; j++) {
                const float r = x[3 * i + j] - y[3 * i + j];
                sse += r * r;
            }
            });

        return (float)sqrt(sse / d / num_included);
    }

    void pcl_aabb(const float* x, int d, int m, float* x0, float* x1)
    {
        if (m < 1)
            return;

        pcl_aabb(x, d, m, x0, x1, nullptr, false);
    }

    int pcl_aabb(const float* x, int d, int m, float* x0, float* x1, const void* allow, bool neg_allow)
    {
        WCORE_ASSERT(d <= 4);

        if (m < 1)
            return 0;

        for (int j = 0; j < d; j++) {
            x0[j] = FLT_MAX;
            x1[j] = -FLT_MAX;
        }

        int num_included = 0;
        FOR_MASKED(i, m, allow, num_included, neg_allow, {
            for (int j = 0; j < d; j++) {
                x0[j] = min(x0[j], x[d * i + j]);
                x1[j] = max(x1[j], x[d * i + j]);
            }
            });

        return num_included;
    }
#endif

    // Goes through the allowed vertices in x. For each cell (in grid_dim^3), finds the first vertex
    // that is contained in that cell and marks the index in indices.
    int grid_select(vector<int>& indices, const float* x, size_t n, int grid_dim, const void* allow, bool neg)
    {
        float dims[6];
        int num_allowed = pcl_aabb(x, 3, (int)n, dims, dims + 3, allow, neg);

        p3f p0 = p3f_set(dims);
        p3f pf = p3f_div(p3f_set(grid_dim), p3f_sub(p3f_set(dims + 3), p0));
        p3i flatten = p3i_set(1, grid_dim, grid_dim * grid_dim);

        unordered_set<int> visited{ grid_dim * grid_dim * grid_dim };
        int dummy = 0;
        FOR_MASKED(i, n, allow, dummy, neg, {
            p3f pt = p3f_set(x + 3 * i);
            p3f ptgrid = p3f_mul(p3f_sub(pt, p0), pf);
            int key = p3i_sum(p3i_mul(p3f_to_p3i(ptgrid), flatten));

            if (visited.insert(key).second)
                indices.push_back((int)i);
            });

        return num_allowed;
    }

    // Goes through the allowed vertices in x. For each cell (in grid_dim^3), finds the vertex
    // that is contained in that cell and is the closest to its center and marks the index in indices.
    int grid_select_central(vector<int>& indices, const float* x, size_t n, int grid_dim, const void* allow, bool neg)
    {
        float dims[6];
        int num_allowed = pcl_aabb(x, 3, (int)n, dims, dims + 3, allow, neg);

        p3f p0 = p3f_set(dims);
        p3f pf = p3f_div(p3f_set(grid_dim), p3f_sub(p3f_set(dims + 3), p0));
        p3f fdim = p3f_set(grid_dim);
        p3f half = p3f_set(0.5f);
        p3f pfr = p3f_recip(pf);
        p3i flatten = p3i_set(1, grid_dim, grid_dim * grid_dim);

        int num_cells = grid_dim * grid_dim * grid_dim;
        float* err = new float[num_cells];
        int* idx = new int[num_cells];
        for (int i = 0; i < num_cells; i++) {
            err[i] = FLT_MAX;
            idx[i] = -1;
        }

        int dummy = 0;
        FOR_MASKED(i, n, allow, dummy, neg, {
            p3f pt = p3f_set(x + 3 * i);
            p3f ptgrid = p3f_mul(p3f_sub(pt, p0), pf);
            p3f center = p3f_fma(pfr, p3f_add(p3f_floor(p3f_mul(ptgrid, fdim)), half), p0);
            int key = p3i_sum(p3i_mul(p3f_to_p3i(ptgrid), flatten));

            float dist = p3f_distsq(center, pt);
            if (dist < err[key]) {
                idx[key] = i;
                err[key] = dist;
            }
            });

        unordered_set<int> unique;
        for (int i = 0; i < num_cells; i++) {
            if (idx[i] != -1)
                unique.insert(idx[i]);
        }
        
        for (int x : unique)
            indices.push_back(x);

        sort(indices.begin(), indices.end());

        delete[] err;
        delete[] idx;
        return num_allowed;
    }
};