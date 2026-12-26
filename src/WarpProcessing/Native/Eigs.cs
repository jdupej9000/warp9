using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using static System.Runtime.InteropServices.JavaScript.JSType;

namespace Warp9.Native
{
    public static class Eigs
    {
        // Largest eigenvalues of the correlation matrix between dim variables, in descending order. Mat holds
        // numObs observations of dim values each, one observation after another. There are at most
        // min(dim, numObs - 1) non-zero eigenvalues. Returns an empty array if they cannot be calculated.
        public static float[] CorMatrixEigenvalues(ReadOnlySpan<float> mat, int dim, int numObs, int maxEigs)
        {
            if (mat.Length < (long)dim * numObs)
                throw new ArgumentException("The matrix is smaller than dim * numObs.", nameof(mat));

            int numEigs = Math.Min(maxEigs, Math.Min(dim, numObs - 1));
            if (numEigs < 1)
                return Array.Empty<float>();

            float[] eigs = new float[numEigs];

            unsafe
            {
                fixed (float* pmat = &MemoryMarshal.GetReference(mat))
                fixed (float* peigs = &MemoryMarshal.GetReference(eigs))
                {
                    if (WarpCore.get_eigs_cormat((nint)pmat, dim, numObs, numEigs, (nint)peigs) < 0)
                        return Array.Empty<float>();
                }
            }

            return eigs;
        }
    }
}
