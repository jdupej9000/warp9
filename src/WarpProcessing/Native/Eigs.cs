using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using static System.Runtime.InteropServices.JavaScript.JSType;

namespace Warp9.Native
{
    public static class Eigs
    {
        public static float[] CorMatrixEigenvalues(ReadOnlySpan<float> mat, int dim, int numObs, int maxEigs)
        {
            int numEigs = Math.Min(maxEigs, numObs - 1);
            float[] eigs = new float[numEigs];

            unsafe
            {
                fixed (float* pmat = &MemoryMarshal.GetReference(mat))
                fixed (float* peigs = &MemoryMarshal.GetReference(eigs))
                {
                    WarpCore.get_eigs_cormat((nint)pmat, dim, numObs, numEigs, (nint)peigs);
                }
            }

            return eigs;
        }
    }
}
