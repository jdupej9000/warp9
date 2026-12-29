#include "../config.h"
#include "cpd_impl.h"
#include "vec_math.h"
#include "kmeans.h"
#include "utils.h"
#include <algorithm>
#include "cpu_info.h"
#include <omp.h>
#include <Eigen/Core>
#include <Eigen/Dense>
#include "debug.h"
#include "../p3f.h"
#include <Spectra/SymEigsSolver.h>

#if defined(WCORE_ARM64)
#include <arm64_neon.h>
#endif

using namespace Eigen;
using namespace Spectra;

namespace warpcore::impl
{
    void cpd_sample_g(const float* y, int m, int col, float beta, float* gi);
    void cpd_make_lambda(const float* y, int m, int k, float beta, const float* q, float* lambda);
    void cpd_sigmapart(int m, int n, const float* x, const float* t, float* si2partial);
    double cpd_error(int n, const float* psum, float sigma2);
    void cpd_recip(int n, float* x);

    void cpd_psumpt1(int i0, int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, float* psum, float* pt1);
    void cpd_p1px(int j0, int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, const float* psum, float* p1, float* px);

#if defined(WCORE_AVX2)
    void cpd_psumpt1_avx2(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, float* psum, float* pt1);
    void cpd_p1px_avx2(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, const float* psum, float* p1, float* px);
#endif

#if defined(WCORE_AVX512)
    void cpd_psumpt1_avx512(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, float* psum, float* pt1);
    void cpd_p1px_avx512(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, const float* psum, float* p1, float* px);
#endif

#if defined(WCORE_NEON)
    void cpd_psumpt1_neon(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, float* psum, float* pt1);
    void cpd_p1px_neon(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, const float* psum, float* p1, float* px);
#endif
    
    class GMulOp
    {
    public:
        using Scalar = float;

        GMulOp(const float* y, int m, float beta) :
            _y(y), _m(m), _beta(beta)
        {    
        }

        ~GMulOp(void)
        {         
        }

        Index rows() const { return _m; }
        Index cols() const { return _m; }

        void perform_op(const Scalar* xin, Scalar* yout) const
        {
            // TODO: vectorize the snot out of this
        #define ACCUM_SUM(idx)  p3f yj = p3f_set(_y + 3 * idx); \
                                    float d2 = p3f_distsq(yi, yj); \
                                    sum += expf(f * d2) * xin[idx];

            float f = -1.0f / (2.0f * _beta * _beta);

            if (has_feature(WCORE_OPTPATH::HYBRID))
                omp_set_schedule(omp_sched_dynamic, 16);
            else
                omp_set_schedule(omp_sched_static, 16);

            #pragma omp parallel for schedule(runtime)
            for (int i = 0; i < _m; i++) {
                p3f yi = p3f_set(_y + 3 * i);
                double sum = 0;

                for (int j = 0; j < i; j++) {
                    ACCUM_SUM(j);
                }

                sum += xin[i];

                for (int j = i + 1; j < _m; j++) {
                    ACCUM_SUM(j);
                }

                yout[i] = (float)sum;
            }
        }

    private:
        int _m;
        const float* _y;
        float _beta;
    };


    constexpr int TIER_SIZE = 256;

    // The scalar loops usually only process the few elements that are left after the vectorized
    // ones. They run in parallel if there are at least this many elements.
    constexpr int SCALAR_PARALLEL_MIN = 16;

    constexpr bool cpd_is_tier_complete(int x) 
    {
        return (x & (TIER_SIZE-1)) == 0;
    }

    int cpd_lowrank_numcols(int m) 
    {
        return std::min(100, (int)ceil(cbrt(m)));
    }

    int cpd_tmp_size(int m, int n, int k)
    {
        return 4 * m * k;
    }

    bool cpd_init_eigen(const float* y, int m, int k, float beta, float* q, float* lambda)
    {
        GMulOp op{ y, m, beta };
        int ncv = std::min(m, std::max(2 * k + 1, k + 2));

        SymEigsSolver<GMulOp> e{ op, k, ncv };
        e.init();
        int nconv = e.compute(SortRule::LargestMagn, 1000, 1e-10f, SortRule::LargestMagn);

        if (e.info() != CompInfo::Successful)
            return false;

        memcpy(lambda, e.eigenvalues().data(), nconv * sizeof(float));
        memcpy(q, e.eigenvectors().data(), m * nconv * sizeof(float));

        return true;
    }

    void cpd_init_clustered(const float* y, int m, int k, int kextra, float beta, float* q, float* lambda)
    {
        float* centers = new float[3*m];
        int* labels = new int[m+kextra];
        int* centerIdx = labels + m;
        float* tau = new float[m];

        set_denormals_to_zero();

        // Cluster points y and find points which are closest to cluster centers -> centerIdx.
        kmeans<3>(y, m, kextra, centers, labels, nullptr);
        for(int i = 0; i < kextra; i++) {
            const float* ci = centers + i * 3;
            centerIdx[i] = nearest<3>(y, m, ci);
        }

        for(int i = 0; i < kextra; i++)
            cpd_sample_g(y, m, centerIdx[i], beta, q + i * m);

        // Orthogonalize Q
        Map<MatrixXf> Q{ q, m, kextra };
        HouseholderQR<MatrixXf> qr(Q);
        MatrixXf Qortho = qr.householderQ();
        Q.noalias() = Qortho;

        // Compute lambda (eigenvalues).
        std::memset(lambda, 0, k * sizeof(float));
        cpd_make_lambda(y, m, k, beta, q, lambda);

        delete[] centers;
        delete[] labels;
        delete[] tau;
    }

    double cpd_estimate_sigma(const float* x, const float* y, int m, int n, float* tmp)
    {
        set_denormals_to_zero();

        cpd_sigmapart(m, n, x, y, tmp);
        return reduce_add2(tmp, n) / (3 * m * n);
    }

    double cpd_estep(const float* x, const float* t, int m, int n, float w, float sigma2, float denom, float* psum, float* pt1, float* p1, float* px)
    {
        set_denormals_to_zero();

        const float factor = -1.0f / (2.0f * sigma2);
        //const float thresh = std::max(0.0001f, 2.0f * sqrtf(sigma2));
        constexpr float AffinityThresh = 1e-6f;
        const float thresh = logf(AffinityThresh) / factor;

#if defined(WCORE_AVX512)
        cpd_psumpt1_avx512(m, n, thresh, factor, denom, x, t, psum, pt1);
#elif defined(WCORE_AVX2)
        cpd_psumpt1_avx2(m, n, thresh, factor, denom, x, t, psum, pt1);
#else defined(WCORE_NEON)
        cpd_psumpt1_neon(m, n, thresh, factor, denom, x, t, psum, pt1);
#endif
       
        double tol = cpd_error(n, psum, sigma2);
        cpd_recip(n, psum);

#if defined(WCORE_AVX512)
        cpd_p1px_avx512(m, n, thresh, factor, denom, x, t, psum, p1, px);
#elif defined(WCORE_AVX2)
        cpd_p1px_avx2(m, n, thresh, factor, denom, x, t, psum, p1, px);
#else defined(WCORE_NEON)
        cpd_p1px_neon(m, n, thresh, factor, denom, x, t, psum, p1, px);
#endif
  
        return tol;
    }

    double cpd_mstep(const float* y, const float* pt1, const float* p1, const float* px, const float* q, const float* l, const float* linv, int m, int n, int k, float sigma2, float lambda, float* t, float* tmp)
    {
        using MapMf = Map<Matrix<float, Dynamic, Dynamic, ColMajor>>;
        using CMapMf = Map<const Matrix<float, Dynamic, Dynamic, ColMajor>>;        
        using CMapVf = Map<const Matrix<float, Dynamic, 1>>;

        set_denormals_to_zero();

        // temporaries
        MapMf weightedQ(tmp, m, k);
        MapMf system(tmp + m * k, k, k);
        MapMf residual(system.data() + k * k, m, 3);
        MapMf coefficients(residual.data() + 3 * m, k, 3);

        CMapMf Y(y, m, 3);
        CMapMf PX(px, m, 3);
        CMapVf P1(p1, m);
        CMapMf Q(q, m, k);
        CMapVf L(l, k);
        CMapVf Linv(linv, k);
              
        residual.col(0) = P1.array().sqrt().matrix();
        weightedQ.array() = Q.array().colwise() * residual.col(0).array();
        system.setZero();
        system.selfadjointView<Lower>().rankUpdate(weightedQ.transpose());
        system.diagonal().array() += (sigma2 * lambda) * Linv.array();       
       
        residual.array() = PX.array() - Y.array().colwise() * P1.array();
        residual = residual.array().isNaN().select(0.0f, residual);
        coefficients.noalias() = Q.transpose() * residual;
        LDLT<Ref<MatrixXf>, Lower> ldlt(system);
        ldlt.solveInPlace(coefficients);
        coefficients.array().colwise() *= Linv.array();
        coefficients = coefficients.array().isNaN().select(0.0f, coefficients);

#if defined(WCORE_CPD_DOUBLE_ACCUM)
        const double quad =
            (coefficients.cast<double>().array().square().rowwise().sum()
                * L.cast<double>().array()).sum();
#else
        const float quadf =
            (coefficients.array().square().rowwise().sum() * L.array()).sum();
        const double quad = static_cast<double>(quadf);
#endif
        const double ret = 0.5 * static_cast<double>(lambda) * quad;

        coefficients.array().colwise() *= L.array();
        MapMf T(t, m, 3);
        T = Y;
        T.noalias() += Q * coefficients;

        return ret;
    }
    
    double cpd_update_sigma2(const float* x, const float* t, const float* pt1, const float* p1, const float* px, int m, int n)
    {
        set_denormals_to_zero();

#if defined(WCORE_CPD_DOUBLE_ACCUM)
        double ret = tratdba2(x, n, 3, pt1) + tratdba2(t, m, 3, p1);
        //ret -= 2 * cblas_sdot(m * 3, px, 1, t, 1); // -= 2 * Matrix.TraceOfProduct(PX, T, true);
        ret -= 2 * dot2(px, t, m * 3); // -= 2 * Matrix.TraceOfProduct(PX, T, true);
        return ret / (3 * reduce_add2(p1, m));
#else
        double ret = tratdba(x, n, 3, pt1) + tratdba(t, m, 3, p1);
        ret -= 2 * cblas_sdot(m * 3, px, 1, t, 1); // -= 2 * Matrix.TraceOfProduct(PX, T, true);       
        return (float)ret / (3 * reduce_add(p1, m));
#endif
    }

    void cpd_sample_g(const float* y, int m, int col, float beta, float* gi)
    {
        set_denormals_to_zero();

        const float ef = -0.5f / (beta * beta);

#if defined(WCORE_AVX2)
        const __m256 ef8 = _mm256_set1_ps(ef);
        const __m256 ycol0 = _mm256_broadcast_ss(y + 3 * col);
        const __m256 ycol1 = _mm256_broadcast_ss(y + 3 * col + 1);
        const __m256 ycol2 = _mm256_broadcast_ss(y + 3 * col + 2);

        const int mch = round_down(m, 8);
        for(int i = 0; i < mch; i += 8) {
            __m256 y0 = _mm256_loadu_ps(y + 3 * i);
            __m256 y1 = _mm256_loadu_ps(y + 3 * i + 8);
            __m256 y2 = _mm256_loadu_ps(y + 3 * i + 16);
            demux(y0, y1, y2);

            __m256 d0 = _mm256_sub_ps(y0, ycol0);
            __m256 d1 = _mm256_sub_ps(y1, ycol1);
            __m256 d2 = _mm256_sub_ps(y2, ycol2);
            __m256 d = _mm256_fmadd_ps(d0, d0, _mm256_fmadd_ps(d1, d1, _mm256_mul_ps(d2, d2)));          
            __m256 t = _mm256_exp_ps(_mm256_mul_ps(d, ef8));
            _mm256_storeu_ps(gi + i, t);
        }
#else
        const int mch = 0;
#endif

        for(int i = mch; i < m; i++) {
            float d = 0;
            for(int j = 0; j < 3; j++) {
                const float dj = y[j + i * 3] - y[j + col * 3];
                d += dj * dj;
            }

            gi[i] = expf(ef * d);
        }
    }

    void cpd_make_lambda(const float* y, int m, int k, float beta, const float* q, float* lambda)
    {
        set_denormals_to_zero();

        const float ef = -0.5f / (beta * beta);

#if defined(WCORE_AVX2)
        const __m256i order = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
        const __m256 ef8 = _mm256_set1_ps(ef);

        __m256* lambda8 = new __m256[k];
        memset(lambda8, 0, sizeof(__m256) * k);
      
        for (int i = 0; i < m; i++) {
            const __m256 yi0 = _mm256_broadcast_ss(y + 3 * i);
            const __m256 yi1 = _mm256_broadcast_ss(y + 3 * i + 1);
            const __m256 yi2 = _mm256_broadcast_ss(y + 3 * i + 2);
            const float* qi = q + i;

            for (int j = 0; j < m; j+=8) {
                const __m256 jmask = _mm256_castsi256_ps(_mm256_cmpgt_epi32(_mm256_set1_epi32(m - j), order));
                __m256 y0 = _mm256_loadu_ps(y + 3 * j);
                __m256 y1 = _mm256_loadu_ps(y + 3 * j + 8);
                __m256 y2 = _mm256_loadu_ps(y + 3 * j + 16);
                demux(y0, y1, y2);

                const __m256 d0 = _mm256_sub_ps(yi0, y0);
                const __m256 d1 = _mm256_sub_ps(yi1, y1);
                const __m256 d2 = _mm256_sub_ps(yi2, y2);

                __m256 dist = _mm256_add_ps(_mm256_mul_ps(d0, d0), _mm256_mul_ps(d1, d1));
                dist = _mm256_fmadd_ps(d2, d2, dist);

                __m256 g = expf_fast(_mm256_mul_ps(dist, ef8));
                g = _mm256_and_ps(g, jmask); // g[m..] := 0

                const float* qj = q + j;

                for (int l = 0; l < k; l++) {
                    lambda8[l] = _mm256_fmadd_ps(
                        _mm256_mul_ps(g, _mm256_loadu_ps(qj + l * m)), // TODO: fix split loads
                        _mm256_broadcast_ss(qi + l * m), 
                        lambda8[l]);
                }
            }
        }

        for (int l = 0; l < k; l++)
            lambda[l] = fabsf(reduce_add(lambda8[l]));

        delete[] lambda8;
#else
        float* g = new float[m];
        double* accum = new double[k];
        for (int l = 0; l < k; l++)
            accum[l] = 0;

        for (int i = 0; i < m; i++) {
            for (int j = 0; j < m; j++)
                g[j] = expf_fast(ef * distsq<3>(y, i, j));

            for (int l = 0; l < k; l++) {
                const float* ql = q + l * m;
                double gq = 0;
                for (int j = 0; j < m; j++)
                    gq += g[j] * ql[j];

                accum[l] += gq * ql[i];
            }
        }

        for (int l = 0; l < k; l++)
            lambda[l] = (float)fabs(accum[l]);

        delete[] accum;
        delete[] g;
#endif
    }

    void cpd_sigmapart(int m, int n, const float* x, const float* t, float* si2partial)
    {
#if defined(WCORE_AVX2)
        const int n8 = n >> 3;

        if (has_feature(WCORE_OPTPATH::HYBRID))
            omp_set_schedule(omp_sched_dynamic, 8);
        else
            omp_set_schedule(omp_sched_static, 8);

        #pragma omp parallel for schedule(runtime)
        for(int i8 = 0; i8 < n8; i8++) {
            int i = 8 * i8;
            __m256 accum = _mm256_setzero_ps();
            const __m256 x0 = _mm256_loadu_ps(x + i);
            const __m256 x1 = _mm256_loadu_ps(x + i + n);
            const __m256 x2 = _mm256_loadu_ps(x + i + 2*n);

            __m256 accumb = _mm256_setzero_ps();
            for(int j = 0; j < m; j++) {
                const __m256 d0 = _mm256_sub_ps(x0, _mm256_broadcast_ss(t + j));
                const __m256 d1 = _mm256_sub_ps(x1, _mm256_broadcast_ss(t + j + m));
                const __m256 d2 = _mm256_sub_ps(x2, _mm256_broadcast_ss(t + j + 2*m));

                __m256 a = _mm256_add_ps(_mm256_mul_ps(d0, d0), _mm256_mul_ps(d1, d1));
                a = _mm256_fmadd_ps(d2, d2, a);
                accumb = _mm256_add_ps(accumb, a);

                if (cpd_is_tier_complete(j)) {
                    accum = _mm256_add_ps(accum, accumb);
                    accumb = _mm256_setzero_ps();
                }
            }
            accum = _mm256_add_ps(accum, accumb);

            _mm256_storeu_ps(si2partial + i, accum);
        }
#else
        const int n8 = 0;
#endif

        #pragma omp parallel for schedule(dynamic, 8) if(n - 8 * n8 >= SCALAR_PARALLEL_MIN)
        for(int i = 8 * n8; i < n; i++) {
            float accum = 0, accumb = 0;
            for(int j = 0; j < m; j++) {
                const float d0 = x[i] - t[j];
                const float d1 = x[i+n] - t[j+m];
                const float d2 = x[i+2*n] - t[j+2*m];
                accumb += d0*d0 + d1*d1 + d2*d2;

                if (cpd_is_tier_complete(j)) {
                    accum += accumb;
                    accumb = 0;
                }
            }
            si2partial[i] = accum + accumb;
        }
    }

    void cpd_psumpt1(int i0, int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, float* psum, float* pt1)
    {
        #pragma omp parallel for schedule(dynamic, 8) if(n - i0 >= SCALAR_PARALLEL_MIN)
        for (int i = i0; i < n; i++) {
            float sumAccum = 0.0f;
            float sumAccumB = 0;
            for (int jj = 0; jj < m; jj += TIER_SIZE) {
                int mm = std::min(m, jj + TIER_SIZE);

                for (int j = jj; j < mm; j++) {
                    const float dd1 = x[0 * n + i] - t[0 * m + j];
                    const float dd2 = x[1 * n + i] - t[1 * m + j];
                    const float dd3 = x[2 * n + i] - t[2 * m + j];
                    float dist = dd1 * dd1 + dd2 * dd2 + dd3 * dd3;

                    if (dist < thresh)
                        sumAccumB += expf_fast(expFactor * dist);
                }

                sumAccum += sumAccumB;
                sumAccumB = 0;
            }

            const float sumCorr = sumAccum + denomAdd;           
            psum[i] = sumCorr;
            pt1[i] = 1.0f - denomAdd / sumAccum;
        }
    }

#if defined(WCORE_AVX2)
    void cpd_psumpt1_avx2(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, float* psum, float* pt1)
    {
        constexpr int BlockSize = 8;
        const __m256 factor8 = _mm256_broadcast_ss(&expFactor);
        const __m256 thresh8 = _mm256_broadcast_ss(&thresh);	
        const __m256 denomAdd8 = _mm256_broadcast_ss(&denomAdd);
        const int nb = round_down(n, BlockSize);

        // Intel hybrid architectures would usually be the ones where we fall back to avx2 code. Dynamic
        // scheduling results in beter utilization there.

        if (has_feature(WCORE_OPTPATH::HYBRID))
            omp_set_schedule(omp_sched_dynamic, 8);
        else
            omp_set_schedule(omp_sched_static, 8);

        #pragma omp parallel for schedule(runtime)
        for(int i = 0; i < nb; i += BlockSize) {	
            __m256 accum = _mm256_setzero_ps(), accumb = _mm256_setzero_ps();
            const __m256 x0 = _mm256_loadu_ps(x + i);
            const __m256 x1 = _mm256_loadu_ps(x + i + n);
            const __m256 x2 = _mm256_loadu_ps(x + i + 2*n);

            for(int jj = 0; jj < m; jj += TIER_SIZE) {
                int mm = std::min(m, jj + TIER_SIZE);

                for (int j = jj; j < mm; j++) {
                    const __m256 d0 = _mm256_sub_ps(_mm256_broadcast_ss(t + j), x0);
                    const __m256 d1 = _mm256_sub_ps(_mm256_broadcast_ss(t + j + m), x1);
                    const __m256 d2 = _mm256_sub_ps(_mm256_broadcast_ss(t + j + 2 * m), x2);

                    __m256 dist = _mm256_add_ps(_mm256_mul_ps(d0, d0), _mm256_mul_ps(d1, d1));
                    dist = _mm256_fmadd_ps(d2, d2, dist);

                    const __m256 compareMask = _mm256_cmp_ps(dist, thresh8, _CMP_LT_OQ);
                    int mask = _mm256_movemask_epi8(_mm256_castps_si256(compareMask));
                    if (mask != 0) {
                        __m256 affinity = _mm256_and_ps(expf_fast(_mm256_mul_ps(dist, factor8)), compareMask);
                        accumb = _mm256_add_ps(accumb, affinity);
                    }
                }

                accum = _mm256_add_ps(accum, accumb);
                accumb = _mm256_setzero_ps();
            }
            
            __m256 sumCorr = _mm256_add_ps(accum, denomAdd8);
            _mm256_storeu_ps(psum + i, sumCorr);
            _mm256_storeu_ps(pt1 + i, _mm256_sub_ps(_mm256_set1_ps(1.0f), _mm256_div_ps(denomAdd8, accum)));
        }

        cpd_psumpt1(nb, m, n, thresh, expFactor, denomAdd, x, t, psum, pt1);
    }
#endif

#if defined(WCORE_AVX512)
    void cpd_psumpt1_avx512(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, float* psum, float* pt1)
    {
        constexpr int BlockSize = 16;
        const __m512 factorb = _mm512_set1_ps(expFactor);
        const __m512 threshb = _mm512_set1_ps(thresh);
        const __m512 denomAddb = _mm512_set1_ps(denomAdd);
        const int nb = round_down(n, BlockSize);

        #pragma omp parallel for schedule(static, 8)
        for (int i = 0; i < nb; i += BlockSize) {
            __m512 accum = _mm512_setzero_ps(), accumb = _mm512_setzero_ps();
            const __m512 x0 = _mm512_loadu_ps(x + i);
            const __m512 x1 = _mm512_loadu_ps(x + i + n);
            const __m512 x2 = _mm512_loadu_ps(x + i + 2 * n);

            for (int jj = 0; jj < m; jj += TIER_SIZE) {
                int mm = std::min(m, jj + TIER_SIZE);

                for (int j = jj; j < mm; j++) {
                    const __m512 d0 = _mm512_sub_ps(x0, _mm512_set1_ps(t[j]));
                    const __m512 d1 = _mm512_sub_ps(x1, _mm512_set1_ps(t[j + m]));
                    const __m512 d2 = _mm512_sub_ps(x2, _mm512_set1_ps(t[j + 2 * m]));
                    __m512 dist = _mm512_mul_ps(d0, d0);
                    dist = _mm512_fmadd_ps(d1, d1, dist);
                    dist = _mm512_fmadd_ps(d2, d2, dist);

                    const __mmask16 compareMask = _mm512_cmplt_ps_mask(dist, threshb);
                    if (_cvtmask16_u32(compareMask) != 0) {
                        __m512 affinity = expf_fast(_mm512_mul_ps(dist, factorb));
                        accumb = _mm512_mask_add_ps(accumb, compareMask, accumb, affinity);
                    }
                }
                
                accum = _mm512_add_ps(accum, accumb);
                accumb = _mm512_setzero_ps();                
            }

            __m512 sumCorr = _mm512_add_ps(accum, denomAddb);
            _mm512_storeu_ps(psum + i, sumCorr);
            _mm512_storeu_ps(pt1 + i, _mm512_sub_ps(_mm512_set1_ps(1.0f), _mm512_div_ps(denomAddb, accum)));
        }

        cpd_psumpt1(nb, m, n, thresh, expFactor, denomAdd, x, t, psum, pt1);
    }
#endif

#if defined(WCORE_NEON)
    void cpd_psumpt1_neon(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, float* psum, float* pt1)
    {
        constexpr int BlockSize = 4;
        const float32x4_t factor8 = vdupq_n_f32(expFactor);
        const float32x4_t thresh8 = vdupq_n_f32(thresh);
        const float32x4_t denomAdd8 = vdupq_n_f32(denomAdd);
        const int nb = round_down(n, BlockSize);

        // Nearly all arm64 CPUs are hybrid. Use dynamic scheduling.
        omp_set_schedule(omp_sched_dynamic, 8);     

#pragma omp parallel for schedule(runtime)
        for (int i = 0; i < nb; i += BlockSize) {
            float32x4_t accum = vdupq_n_f32(0), accumb = vdupq_n_f32(0);
            const float32x4_t x0 = vld1q_f32(x + i);
            const float32x4_t x1 = vld1q_f32(x + i + n);
            const float32x4_t x2 = vld1q_f32(x + i + 2 * n);

            for (int jj = 0; jj < m; jj += TIER_SIZE) {
                int mm = std::min(m, jj + TIER_SIZE);

                for (int j = jj; j < mm; j++) {
                    const float32x4_t d0 = vsubq_f32(vdupq_n_f32(t[j]), x0);
                    const float32x4_t d1 = vsubq_f32(vdupq_n_f32(t[j + m]), x1);
                    const float32x4_t d2 = vsubq_f32(vdupq_n_f32(t[j + 2 * m]), x2);

                    float32x4_t dist = vaddq_f32(vmulq_f32(d0, d0), vmulq_f32(d1, d1));
                    dist = vfmaq_f32(dist, d2, d2);

                    const float32x4_t compareMask = vcltq_f32(dist, thresh8);
                    if (vget_lane_u64(vqmovn_u32(compareMask), 0) != 0) {
                        float32x4_t affinity = expf_fast(vmulq_f32(dist, factor8));
                        affinity = vreinterpret_s32_f32(vandq_s32(compareMask, vreinterpret_f32_s32(affinity)));
                        accumb = vaddq_f32(accumb, affinity);
                    }
                }

                accum = vaddq_f32(accum, accumb);
                accumb = vdupq_n_f32(0);
            }

            float32x4_t sumCorr = vaddq_f32(accum, denomAdd8);
            vst1q_f32(psum + i, sumCorr);
            vst1q_f32(pt1 + i, vsubq_f32(vdupq_n_f32(1), vdivq_f32(denomAdd8, accum)));
        }

        cpd_psumpt1(nb, m, n, thresh, expFactor, denomAdd, x, t, psum, pt1);
    }
#endif


    double cpd_error(int n, const float* psum, float sigma2)
    {
#if defined(WCORE_AVX2)
        constexpr int BlockSize = 8;
        const int nb = round_down(n, BlockSize);

#if defined(WCORE_CPD_DOUBLE_ACCUM)
        __m256d err4 = _mm256_setzero_pd();
        for (int i = 0; i < nb; i += BlockSize) {
            __m256 logx = _mm256_log_ps(_mm256_loadu_ps(psum + i));
            err4 = _mm256_add_pd(err4,
                _mm256_add_pd(
                    _mm256_cvtps_pd(_mm256_extractf128_ps(logx, 0)), 
                    _mm256_cvtps_pd(_mm256_extractf128_ps(logx, 1))));
        }

        double err = 0;
        for (int i = nb; i < n; i++)
            err += logf(psum[i]);

        err += reduce_add(err4);
#else
        __m256 err8 = _mm256_setzero_ps();
        for (int i = 0; i < nb; i += BlockSize) {
            const __m256 x = _mm256_loadu_ps(psum + i);
            err8 = _mm256_add_ps(err8, _mm256_log_ps(x));
        }

        float err = 0;
        for (int i = nb; i < n; i++)
            err += logf(psum[i]);

        err += reduce_add(err8);
#endif
#else
        double err = 0;
        for (int i = 0; i < n; i++)
            err += logf(psum[i]);
#endif

        return -err + 3 * n * log(sigma2) / 2;
    }

    void cpd_recip(int n, float* x)
    {
#if defined(WCORE_AVX2)
        constexpr int BlockSize = 8;        
        const int nb = round_down(n, BlockSize);

        __m256 one = _mm256_set1_ps(1);

        for (int i = 0; i < nb; i += BlockSize) {            
            const __m256 xx = _mm256_loadu_ps(x + i);
            _mm256_storeu_ps(x + i, _mm256_div_ps(one, xx));
        }
#else
        const int nb = 0;
#endif

        for (int i = nb; i < n; i++)
            x[i] = 1.0f / x[i];
    }

    void cpd_p1px(int j0, int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, const float* psum, float* p1, float* px)
    {
        #pragma omp parallel for schedule(dynamic, 8) if(m - j0 >= SCALAR_PARALLEL_MIN)
        for (int j = j0; j < m; j++) {
            float px0 = 0, px1 = 0, px2 = 0;
            float p1a = 0.0f;
            const float t0 = t[j],
                t1 = t[m + j],
                t2 = t[2 * m + j];

            for (int ii = 0; ii < n; ii += TIER_SIZE) {
                const int nn = std::min(ii + TIER_SIZE, n);
                float px0b = 0, px1b = 0, px2b = 0, p1ab = 0;

                for (int i = ii; i < nn; i++) {
                    const float dd1 = x[0 * n + i] - t0;
                    const float dd2 = x[1 * n + i] - t1;
                    const float dd3 = x[2 * n + i] - t2;
                    float dist = dd1 * dd1 + dd2 * dd2 + dd3 * dd3;

                    if (dist < thresh) {
                        const float pmn = expf_fast(expFactor * dist) * psum[i];
                        px0b += pmn * x[0 * n + i];
                        px1b += pmn * x[1 * n + i];
                        px2b += pmn * x[2 * n + i];
                        p1ab += pmn;
                    }
                }

                px0 += px0b;
                px1 += px1b;
                px2 += px2b;
                p1a += p1ab;
            }

            p1[j] = p1a;
            px[0 * m + j] = px0;
            px[1 * m + j] = px1;
            px[2 * m + j] = px2;
        }
    }

#if defined(WCORE_AVX2)
    void cpd_p1px_avx2(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, const float* psum, float* p1, float* px)
    {
        constexpr int BlockSize = 8;
        const __m256 factor8 = _mm256_broadcast_ss(&expFactor);
        const __m256 thresh8 = _mm256_broadcast_ss(&thresh);	
        const int mb = round_down(m, BlockSize);

        if (has_feature(WCORE_OPTPATH::HYBRID))
            omp_set_schedule(omp_sched_dynamic, 8);
        else
            omp_set_schedule(omp_sched_static, 8);

        #pragma omp parallel for schedule(runtime)
        for(int j = 0; j < mb; j += BlockSize) {	
            const __m256 t0 = _mm256_loadu_ps(t + j);
            const __m256 t1 = _mm256_loadu_ps(t + j + m);
            const __m256 t2 = _mm256_loadu_ps(t + j + 2*m);

            __m256 px0 = _mm256_setzero_ps(), px0b = _mm256_setzero_ps();
            __m256 px1 = _mm256_setzero_ps(), px1b = _mm256_setzero_ps();
            __m256 px2 = _mm256_setzero_ps(), px2b = _mm256_setzero_ps();
            __m256 p1a = _mm256_setzero_ps(), p1ab = _mm256_setzero_ps();

            for(int ii = 0; ii < n; ii += TIER_SIZE) {
                int nn = std::min(ii + TIER_SIZE, n);

                for (int i = ii; i < nn; i++) {
                    const __m256 x0 = _mm256_broadcast_ss(x + 0 * n + i);
                    const __m256 x1 = _mm256_broadcast_ss(x + 1 * n + i);
                    const __m256 x2 = _mm256_broadcast_ss(x + 2 * n + i);
                    const __m256 dd1 = _mm256_sub_ps(x0, t0);
                    const __m256 dd2 = _mm256_sub_ps(x1, t1);
                    const __m256 dd3 = _mm256_sub_ps(x2, t2);

                    __m256 dist = _mm256_add_ps(_mm256_mul_ps(dd1, dd1), _mm256_mul_ps(dd2, dd2));
                    dist = _mm256_fmadd_ps(dd3, dd3, dist);

                    const __m256 compareMask = _mm256_cmp_ps(dist, thresh8, _CMP_LT_OQ);
                    const int mask = _mm256_movemask_ps(compareMask);
                    if (mask != 0) {
                        __m256 pmn = expf_fast(_mm256_mul_ps(dist, factor8));
                        pmn = _mm256_mul_ps(pmn, _mm256_broadcast_ss(psum + i));
                        pmn = _mm256_and_ps(pmn, compareMask);

                        px0b = _mm256_fmadd_ps(x0, pmn, px0b);
                        px1b = _mm256_fmadd_ps(x1, pmn, px1b);
                        px2b = _mm256_fmadd_ps(x2, pmn, px2b);
                        p1ab = _mm256_add_ps(p1ab, pmn);
                    }
                }
                
                px0 = _mm256_add_ps(px0, px0b); px0b = _mm256_setzero_ps();
                px1 = _mm256_add_ps(px1, px1b); px1b = _mm256_setzero_ps();
                px2 = _mm256_add_ps(px2, px2b); px2b = _mm256_setzero_ps();
                p1a = _mm256_add_ps(p1a, p1ab); p1ab = _mm256_setzero_ps();                
            }
                        
            _mm256_storeu_ps(p1 + j, p1a);
            _mm256_storeu_ps(px + j, px0);
            _mm256_storeu_ps(px + j + m, px1);
            _mm256_storeu_ps(px + j + 2*m, px2);
        }

        cpd_p1px(mb, m, n, thresh, expFactor, denomAdd, x, t, psum, p1, px);
    }
#endif

#if defined(WCORE_AVX512)
    void cpd_p1px_avx512(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, const float* psum, float* p1, float* px)
    {
        constexpr int BlockSize = 16;
        const __m512 factorb = _mm512_set1_ps(expFactor);
        const __m512 threshb = _mm512_set1_ps(thresh);
        const int mb = round_down(m, BlockSize);

        #pragma omp parallel for schedule(dynamic, 8)
        for (int j = 0; j < mb; j += BlockSize) {
            const __m512 t0 = _mm512_loadu_ps(t + j);
            const __m512 t1 = _mm512_loadu_ps(t + j + m);
            const __m512 t2 = _mm512_loadu_ps(t + j + 2 * m);

            __m512 px0 = _mm512_setzero_ps(), px0b = _mm512_setzero_ps();
            __m512 px1 = _mm512_setzero_ps(), px1b = _mm512_setzero_ps();
            __m512 px2 = _mm512_setzero_ps(), px2b = _mm512_setzero_ps();
            __m512 p1a = _mm512_setzero_ps(), p1ab = _mm512_setzero_ps();

            for (int ii = 0; ii < n; ii += TIER_SIZE) {
                int nn = std::min(ii + TIER_SIZE, n);

                for (int i = ii; i < nn; i++) {
                    const __m512 x0 = _mm512_set1_ps(x[i]);
                    const __m512 x1 = _mm512_set1_ps(x[n + i]);
                    const __m512 x2 = _mm512_set1_ps(x[2 * n + i]);
                    const __m512 dd1 = _mm512_sub_ps(x0, t0);
                    const __m512 dd2 = _mm512_sub_ps(x1, t1);
                    const __m512 dd3 = _mm512_sub_ps(x2, t2);

                    __m512 dist = _mm512_mul_ps(dd1, dd1);
                    dist = _mm512_fmadd_ps(dd2, dd2, dist); // a*b + c, FMA3
                    dist = _mm512_fmadd_ps(dd3, dd3, dist);

                    const __mmask16 compareMask = _mm512_cmplt_ps_mask(dist, threshb);
                    if (_cvtmask16_u32(compareMask) != 0) {
                        __m512 pmn = expf_fast(_mm512_mul_ps(dist, factorb));
                        pmn = _mm512_mul_ps(pmn, _mm512_set1_ps(psum[i]));
                        pmn = _mm512_maskz_mov_ps(compareMask, pmn);

                        px0b = _mm512_fmadd_ps(x0, pmn, px0b);
                        px1b = _mm512_fmadd_ps(x1, pmn, px1b);
                        px2b = _mm512_fmadd_ps(x2, pmn, px2b);
                        p1ab = _mm512_add_ps(p1ab, pmn);
                    }
                }

                px0 = _mm512_add_ps(px0, px0b); px0b = _mm512_setzero_ps();
                px1 = _mm512_add_ps(px1, px1b); px1b = _mm512_setzero_ps();
                px2 = _mm512_add_ps(px2, px2b); px2b = _mm512_setzero_ps();
                p1a = _mm512_add_ps(p1a, p1ab); p1ab = _mm512_setzero_ps();
            }
            
            _mm512_storeu_ps(p1 + j, p1a);
            _mm512_storeu_ps(px + j, px0);
            _mm512_storeu_ps(px + j + m, px1);
            _mm512_storeu_ps(px + j + 2 * m, px2);
        }

        cpd_p1px(mb, m, n, thresh, expFactor, denomAdd, x, t, psum, p1, px);
    }
#endif

#if defined(WCORE_NEON)
    void cpd_p1px_neon(int m, int n, float thresh, float expFactor, float denomAdd, const float* x, const float* t, const float* psum, float* p1, float* px)
    {
        constexpr int BlockSize = 4;
        const float32x4_t factor8 = vdupq_n_f32(expFactor);
        const float32x4_t thresh8 = vdupq_n_f32(thresh);
        const int mb = round_down(m, BlockSize);

        // Nearly all arm64 CPUs are hybrid. Use dynamic scheduling.
        omp_set_schedule(omp_sched_dynamic, 8);

#pragma omp parallel for schedule(runtime)
        for (int j = 0; j < mb; j += BlockSize) {
            const float32x4_t t0 = vld1q_f32(t + j);
            const float32x4_t t1 = vld1q_f32(t + j + m);
            const float32x4_t t2 = vld1q_f32(t + j + 2 * m);

            float32x4_t px0 = vdupq_n_f32(0), px0b = vdupq_n_f32(0);
            float32x4_t px1 = vdupq_n_f32(0), px1b = vdupq_n_f32(0);
            float32x4_t px2 = vdupq_n_f32(0), px2b = vdupq_n_f32(0);
            float32x4_t p1a = vdupq_n_f32(0), p1ab = vdupq_n_f32(0);

            for (int ii = 0; ii < n; ii += TIER_SIZE) {
                int nn = std::min(ii + TIER_SIZE, n);

                for (int i = ii; i < nn; i++) {
                    const float32x4_t x0 = vdupq_n_f32(x[0 * n + i]);
                    const float32x4_t x1 = vdupq_n_f32(x[1 * n + i]);
                    const float32x4_t x2 = vdupq_n_f32(x[2 * n + i]);
                    const float32x4_t dd1 = vsubq_f32(x0, t0);
                    const float32x4_t dd2 = vsubq_f32(x1, t1);
                    const float32x4_t dd3 = vsubq_f32(x2, t2);

                    float32x4_t dist = vaddq_f32(vmulq_f32(dd1, dd1), vmulq_f32(dd2, dd2));
                    dist = vfmaq_f32(dist, dd3, dd3);

                    const float32x4_t compareMask = vcltq_f32(dist, thresh8);
                    if (vget_lane_u64(vqmovn_u32(compareMask), 0) != 0) {
                        float32x4_t pmn = expf_fast(vmulq_f32(dist, factor8));
                        pmn = vmulq_f32(pmn, vdupq_n_f32(psum[i]));
                        pmn = vreinterpret_s32_f32(vandq_s32(compareMask, vreinterpret_f32_s32(pmn)));

                        px0b = vfmaq_f32(px0b, x0, pmn);
                        px1b = vfmaq_f32(px1b, x1, pmn);
                        px2b = vfmaq_f32(px2b, x2, pmn);
                        p1ab = vaddq_f32(p1ab, pmn);
                    }
                }

                px0 = vaddq_f32(px0, px0b); px0b = vdupq_n_f32(0);
                px1 = vaddq_f32(px1, px1b); px1b = vdupq_n_f32(0);
                px2 = vaddq_f32(px2, px2b); px2b = vdupq_n_f32(0);
                p1a = vaddq_f32(p1a, p1ab); p1ab = vdupq_n_f32(0);
            }

            vst1q_f32(p1 + j, p1a);
            vst1q_f32(px + j, px0);
            vst1q_f32(px + j + m, px1);
            vst1q_f32(px + j + 2 * m, px2);
        }

        cpd_p1px(mb, m, n, thresh, expFactor, denomAdd, x, t, psum, p1, px);
    }
#endif

};