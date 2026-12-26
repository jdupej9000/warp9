#include "eigs.h"
#include "../defs.h"
#include <algorithm>
#include <cmath>
#include <Eigen/Core>
#include <Eigen/Eigenvalues>

using namespace std;
using namespace Eigen;

namespace warpcore::impl
{
    // Loads nb rows of x (d x n) starting with r, centers them and scales them to unit length.
    // With all rows treated like this in Z, the correlation matrix is Z * Z'.
    static void load_standardized_rows(MatrixXd& z, const Map<const MatrixXf>& x, int r, int nb)
    {
        constexpr double eps = 1e-20;

        z = x.middleRows(r, nb).cast<double>();
        const VectorXd mean = z.rowwise().mean();
        z.colwise() -= mean;

        VectorXd scale = z.rowwise().squaredNorm();
        const double min_ss = eps * (double)(z.cols() - 1);
        for (int i = 0; i < nb; i++)
            scale(i) = (scale(i) <= min_ss) ? 0.0 : 1.0 / sqrt(scale(i)); // guard zero-variance rows

        z = scale.asDiagonal() * z;
    }

    int cormat_eigenvalues(const float* x, int d, int n, int k, float* eigs)
    {
        if (x == nullptr || eigs == nullptr || d < 1 || n < 2 || k < 1)
            return WCORE_INVALID_ARGUMENT;

        const Map<const MatrixXf> xm(x, d, n);

        // Z * Z' (d x d) and Z' * Z (n x n) have the same non-zero eigenvalues, use the smaller one.
        const int m = min(d, n);
        MatrixXd g = MatrixXd::Zero(m, m);
        MatrixXd z;

        if (d <= n) {
            load_standardized_rows(z, xm, 0, d);
            g.selfadjointView<Lower>().rankUpdate(z);
        } else {
            constexpr int B = 2048;
            for (int r = 0; r < d; r += B) {
                load_standardized_rows(z, xm, r, min(B, d - r));
                g.selfadjointView<Lower>().rankUpdate(z.transpose());
            }
        }

        if (!g.allFinite())
            return WCORE_INVALID_DATA;

        const SelfAdjointEigenSolver<MatrixXd> es(g, EigenvaluesOnly);
        if (es.info() != Success)
            return WCORE_NONCONVERGENCE;

        const int num = min(k, min(d, n - 1)); // centering takes away one rank
        for (int i = 0; i < num; i++)
            eigs[i] = (float)max(es.eigenvalues()(m - 1 - i), 0.0);

        fill(eigs + num, eigs + k, 0.0f);

        return num;
    }
};
