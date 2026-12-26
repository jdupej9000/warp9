#pragma once

#include "../config.h"

namespace warpcore::impl
{
    // Finds the k largest eigenvalues, in descending order, of the d x d correlation matrix
    // between the rows (variables) of x, a column-major d x n matrix with observations in columns.
    // Rows with zero variance are ignored, i.e. they only contribute zero eigenvalues. All values
    // past the rank of the correlation matrix, which is at most min(d, n-1), are set to zero.
    // Returns the number of eigenvalues that were calculated, or a negative WCORE_STATUS.
    int cormat_eigenvalues(const float* x, int d, int n, int k, float* eigs);
};
