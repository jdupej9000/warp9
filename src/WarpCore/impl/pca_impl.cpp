#include "pca_impl.h"
#include "vec_math.h"
#include "cpu_info.h"
#include "utils.h"
#include "math.h"
#include <algorithm>
#include <iterator>
#include <Eigen/Core>
#include <Eigen/Dense>

#include <Eigen/Dense>
#include <Spectra/SymEigsSolver.h>
#include <Spectra/MatOp/DenseSymMatProd.h>
#include <algorithm>
#include <cmath>
#include <limits>

using namespace Eigen;
using namespace Spectra;
using namespace std;

namespace warpcore::impl
{
    // PCA for high-dimensional data
    // see Bishop CM: Pattern Recognition and Machine Learning, 2007 -  section 12.1.4
    // Notation: n = datapoint count, m = datapoint dimension

    int pca_make_pcs(const float** data, int dim, int obs, int k, float* variance, float* loadings, float* center, int& status)
    {
        if (!data || dim <= 0 || obs < 2 || k <= 0) return -1;
        k = min(k, obs - 1);                 // centering leaves at most obs-1 PCs

        // Accumulate the mean in double.
        VectorXd mean = VectorXd::Zero(dim);
        for (int i = 0; i < obs; i++)
            mean += Map<const VectorXf>(data[i], dim).cast<double>();
        
        mean /= obs;

        Map<VectorXf>(center, dim) = mean.cast<float>();

        // Centered row-block loader: rows [r, r+nb) of X(dim x obs)
        const int B = 2048;
        MatrixXd Xb;
        auto loadBlock = [&](int r, int nb) {
            Xb.resize(nb, obs);
            for (int i = 0; i < obs; i++)
                Xb.col(i) = Map<const VectorXf>(data[i] + r, nb).cast<double>() - mean.segment(r, nb);
            };

        // Compute lower triangle of Gram matrix G = X' X
        MatrixXd G = MatrixXd::Zero(obs, obs);
        for (int r = 0; r < dim; r += B) {
            const int nb = min(B, dim - r);
            loadBlock(r, nb);
            G.selfadjointView<Lower>().rankUpdate(Xb.transpose());
        }

        const double total = G.diagonal().sum();  // total variance (unscaled)

        // Compute k eigenpairs.
        VectorXd evals(k);
        MatrixXd evecs(obs, k);
        const int ncv = max(2 * k + 1, k + 20);   // Krylov subspace size

        if (ncv >= obs) {
            status = 1;
            // Small problem. Spectra needs ncv < n, use dense solver
            SelfAdjointEigenSolver<MatrixXd> es(G);
            if (es.info() != Success) 
                return -1;

            for (int j = 0; j < k; j++) {
                evals(j) = es.eigenvalues()(obs - 1 - j);
                evecs.col(j) = es.eigenvectors().col(obs - 1 - j);
            }           
        } else {
            status = 2;
            DenseSymMatProd<double> op(G);    // uses lower triangle
            SymEigsSolver<DenseSymMatProd<double>> eigs(op, k, ncv);
            eigs.init();
            eigs.compute(SortRule::LargestAlge, 1000,1e-10);

            if (eigs.info() != CompInfo::Successful) 
                return -1;

            evals = eigs.eigenvalues();                // already descending
            evecs = eigs.eigenvectors();
        }

        // Proportion of explained variance W = V * Lambda^{-1/2}.
        const double tol = max(evals.maxCoeff(), 0.0) * obs * numeric_limits<double>::epsilon();
        MatrixXd W = MatrixXd::Zero(obs, k);
        int nvalid = 0;
        for (int j = 0; j < k; ++j) {
            const double lambda = max(evals(j), 0.0);
            variance[j] = (total > 0.0) ? (float)(lambda / total) : 0.0f;
            if (lambda > tol) {
                W.col(j) = evecs.col(j) / sqrt(lambda);
                nvalid++; 
            }
        }

        // Compute loadings U = X W (dim x k)
        Map<MatrixXf> L(loadings, dim, k);
        for (int r = 0; r < dim; r += B) {
            const int nb = min(B, dim - r);
            loadBlock(r, nb);
            L.middleRows(r, nb) = (Xb * W).cast<float>();
        }

        // Deterministic sign: largest-|entry| positive
        for (int j = 0; j < k; ++j) {
            Index imax;
            L.col(j).cwiseAbs().maxCoeff(&imax);

            if (L(imax, j) < 0.0f) 
                L.col(j) *= -1.0f;
        }

        return nvalid;
    }

    float dot_centered_pred(const float* x, const float* y, const float* x0, const void* allow, int n)
    {
        // TODO: avx512 after proving the following is correct
        const int* allowq = (const int*)allow;
        float ret = 0;
        for (int i = 0; i < n; i++) {
            if ((allowq[i >> 5] >> (i & 0x1f)) & 0x1) // HOT
                ret += (x[i] - x0[i]) * y[i];
        }

        return ret;
    }

    void pca_make_scores(const float* x, const float* mean, const float* pcs, const void* allow, int n, int m, float* sc)
    {
        // sc := pcs * (x - mean) with rows predicated on allow
        for (int i = 0; i < n; i++)
            sc[i] = dot_centered_pred(x, pcs + i * m, mean, allow, m);
    }

    void pca_predict(const float* scores, const float* mean, const float* pcs, int n, int m, float* x)
    {
        // x := scores * pcs + mean
        Map<const MatrixXf> P{pcs, m, n}; // m*n (col-major)
        Map<const VectorXf> s{ scores, n };
        Map<const VectorXf> mu{ mean, m };
        Map<VectorXf> out{ x, m };
        out.noalias() = P * s + mu;
    }
};