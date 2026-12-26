using System;
using System.CodeDom;
using System.Collections.Generic;
using System.Text;

namespace Warp9.Processing
{
    public static class MultipleTestingCorrection
    {
        public static double Bonferonni(Span<float> pvals, float alpha = 0.05f, int numTests = -1)
        {
            float corr = (numTests < 0) ? pvals.Length : numTests;
            float thresh = alpha / corr;
            ApplyThreshold(pvals, thresh, 0, 1);
            for (int i = 0; i < pvals.Length; i++)
                pvals[i] *= corr;

            return thresh;
        }

        public static double Sidak(Span<float> pvals, float alpha = 0.05f, float numTests = -1)
        {
            float nt = (numTests < 0) ? pvals.Length : numTests;  
            float thr = 1 - (float)Math.Pow(1 - alpha, 1.0 / nt);
            ApplyThreshold(pvals, thr, 0, 1);
            return thr;
        }

        public static double Holm(Span<float> pvals, float alpha = 0.05f)
        {
            int n = pvals.Length;
            float[] sorted = new float[n];

            pvals.CopyTo(sorted.AsSpan());
            Array.Sort(sorted);

            // Step down from the smallest p-value. At zero-based rank i, there are n-i hypotheses
            // left to test. The first one that is not rejected stops the procedure and it is retained
            // along with everything that follows.
            for (int i = 0; i < n; i++)
            {
                if ((double)sorted[i] * (n - i) > alpha)
                {
                    ApplyThreshold(pvals, sorted[i], 0, 1);
                    return sorted[i];
                }
            }

            pvals.Clear(); // all hypotheses are rejected
            return alpha;
        }

        public static double BenjaminiHochberg1995(Span<float> pvals, float alpha)
        {
            int n = pvals.Length;
            float[] sorted = new float[n];

            pvals.CopyTo(sorted.AsSpan());
            Array.Sort(sorted);

            for (int i = n - 1; i >= 0; i--)
            {
                if (sorted[i] <= alpha * (i + 1) / n)
                {
                    ApplyThreshold(pvals, sorted[i], 0, 1);
                    return sorted[i];
                } 
            }

            ApplyThreshold(pvals, alpha, 0, 1); // set all to not rejected
            return alpha;
        }

        public static void ApplyThreshold(Span<float> x, float threshold, float below, float above)
        {
            for (int i = 0; i < x.Length; i++)
                x[i] = (x[i] >= threshold) ? above : below;
        }

        
    }
}
