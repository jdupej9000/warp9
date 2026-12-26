using System;
using Warp9.Processing;

namespace Warp9.Test
{
    [TestClass]
    public class MultipleTestingCorrectionTest
    {
        // The second array in each row is the output of p.adjust(p, method="holm") in R 4.3.3.
        [TestMethod]
        [DataRow(new double[] { 0.04 }, new double[] { 0.04 })]
        [DataRow(new double[] { 0.06 }, new double[] { 0.06 })]
        [DataRow(new double[] { 0.01, 0.04, 0.03, 0.005 },
            new double[] { 0.03, 0.06, 0.06, 0.02 })]
        [DataRow(new double[] { 0.001, 0.03, 0.035, 0.04, 0.2 }, // 0.04 < 0.05/1, but the procedure has stopped before
            new double[] { 0.005, 0.12, 0.12, 0.12, 0.2 })]
        [DataRow(new double[] { 0.0298, 0.0004, 0.3240, 0.0001, 0.0459, 0.0095, 0.0201, 0.0019, 0.0344, 0.0278 },
            new double[] { 0.139, 0.0036, 0.324, 0.001, 0.139, 0.0665, 0.1206, 0.0152, 0.139, 0.139 })]
        [DataRow(new double[] { 0.009, 0.2, 0.009, 0.009, 0.9 }, // ties
            new double[] { 0.045, 0.4, 0.045, 0.045, 0.9 })]
        [DataRow(new double[] { 0.02, 0.03, 0.04, 0.045 }, // nothing rejected at 0.05
            new double[] { 0.08, 0.09, 0.09, 0.09 })]
        [DataRow(new double[] { 0.012, 0.01, 0.02, 0.04 }, // everything rejected at 0.05
            new double[] { 0.04, 0.04, 0.04, 0.04 })]
        public void HolmMatchesRTest(double[] pvals, double[] adjusted)
        {
            float[] alphas = [0.01f, 0.05f, 0.1f];

            foreach (float alpha in alphas)
            {
                float[] field = Array.ConvertAll(pvals, (double p) => (float)p);
                MultipleTestingCorrection.Holm(field, alpha);

                for (int i = 0; i < pvals.Length; i++)
                {
                    float expected = (adjusted[i] <= alpha) ? 0 : 1; // 0 is rejected
                    Assert.AreEqual(expected, field[i], $"alpha={alpha}, i={i}, p={pvals[i]}");
                }
            }
        }

        [TestMethod]
        public void HolmRejectsAtExactlyAlphaTest()
        {
            float[] field = [0.05f];
            MultipleTestingCorrection.Holm(field, 0.05f);
            Assert.AreEqual(0.0f, field[0]);
        }

        [TestMethod]
        public void HolmReturnsThresholdTest()
        {
            // The result is the smallest retained p-value, or alpha if there is none.
            float[] some = [0.01f, 0.04f, 0.03f, 0.005f];
            Assert.AreEqual((double)0.03f, MultipleTestingCorrection.Holm(some, 0.05f));

            float[] all = [0.012f, 0.01f, 0.02f, 0.04f];
            Assert.AreEqual((double)0.05f, MultipleTestingCorrection.Holm(all, 0.05f));
        }

        [TestMethod]
        public void HolmUniformPvaluesTest()
        {
            // Evenly spaced p-values, as expected when no effect is present. Nothing may be rejected.
            const int n = 15000;
            float[] field = new float[n];
            for (int i = 0; i < n; i++)
                field[i] = (i + 0.5f) / n;

            MultipleTestingCorrection.Holm(field, 0.05f);

            for (int i = 0; i < n; i++)
                Assert.AreEqual(1.0f, field[i]);
        }
    }
}
