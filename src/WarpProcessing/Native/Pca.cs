using System;
using System.Collections.Generic;
using System.Drawing.Drawing2D;
using System.Linq;
using System.Numerics;
using System.Reflection.Metadata;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading.Tasks;
using Warp9.Data;
using Warp9.Utils;

namespace Warp9.Native
{
    public enum PcaSourceDataKind
    {
        VertexPositions,
        General
    }

    public class Pca
    {
        private Pca(PcaSourceDataKind kind, float[] pcsMean, float[] variance, int[] allowBitfield, PcaInfo info)
        {
            SourceKind = kind;
            this.pcsMean = pcsMean;
            PcVariance = variance;
            allow = allowBitfield;
            this.info = info;
        }

        PcaInfo info;
        float[] pcsMean;
        int[]? allow;

        public PcaSourceDataKind SourceKind { get; }
        public float[] PcVariance { get; }
        public int NumPcs => info.npcs;
        public int Dimension => info.m;
        public int NumSourceData => info.n;

        public const int KeyPcsMean = 0;
        public const int KeyPcVariance = 1;
        public const int KeyAllow = 2;
        public const int KeyScores = 3;

        public ReadOnlySpan<float> GetMean()
        {
            return pcsMean.AsSpan().Slice(0, Dimension);
        }

        public ReadOnlySpan<float> GetPrincipalComponent(int index)
        {
            return pcsMean.AsSpan().Slice((index + 1) * Dimension, Dimension);
        }

        public void Synthesize(Span<float> result, params (int, float)[] scores)
        {
            int d = Math.Min(result.Length, Dimension);

            for (int i = 0; i < d; i++)
                result[i] = pcsMean[i]; // initialize with mean

            foreach ((int, float) s in scores)
            {
                int offs = (s.Item1 + 1) * Dimension;
                float v = s.Item2;

                for (int i = 0; i < d; i++)
                    result[i] += v * pcsMean[offs + i];
            }
        }

        public bool TryGetScores(ReadOnlySpan<float> data, Span<float> scores)
        {
            if (data.Length < Dimension || scores.Length < NumPcs)
                return false;

            WarpCoreStatus ret = WarpCoreStatus.WCORE_INVALID_ARGUMENT;
            unsafe
            {
                fixed (int* pallow = &MemoryMarshal.GetReference(allow.AsSpan()))
                fixed (float* pmeanpcs = &MemoryMarshal.GetReference(pcsMean.AsSpan()))
                fixed (float* pdata = &MemoryMarshal.GetReference(data))
                fixed (float* pscores = &MemoryMarshal.GetReference(scores))
                {
                    ret = (WarpCoreStatus)WarpCore.pca_data_to_scores(ref info, (nint)pdata, (nint)pmeanpcs, (nint)pallow, (nint)pscores);
                }
            }

            return ret == WarpCoreStatus.WCORE_OK;
        }

        public bool TryGetScores(PointCloud pcl, Span<float> scores)
        {
            if (pcl.VertexCount * 3 != Dimension || scores.Length < NumPcs)
                return false;

            if (!pcl.TryGetRawData(MeshSegmentSemantic.Position, out ReadOnlySpan<byte> raw, out _))
                return false;

            WarpCoreStatus ret = WarpCoreStatus.WCORE_INVALID_ARGUMENT;
            unsafe
            {
                fixed (int* pallow = &MemoryMarshal.GetReference(allow.AsSpan()))
                fixed (float* pmeanpcs = &MemoryMarshal.GetReference(pcsMean.AsSpan()))
                fixed (byte* pdata = &MemoryMarshal.GetReference(raw))
                fixed (float* pscores = &MemoryMarshal.GetReference(scores))
                {
                    ret = (WarpCoreStatus)WarpCore.pca_data_to_scores(ref info, (nint)pdata, (nint)pmeanpcs, (nint)pallow, (nint)pscores);
                }
            }

            return ret == WarpCoreStatus.WCORE_OK;
        }

        public bool TryPredict(ReadOnlySpan<float> scores, Span<float> pred)
        {
            if (scores.Length < NumPcs || pred.Length < Dimension)
                return false;

            WarpCoreStatus ret = WarpCoreStatus.WCORE_INVALID_ARGUMENT;
            unsafe
            {
                fixed (float* pmeanpcs = &MemoryMarshal.GetReference(pcsMean.AsSpan()))
                fixed (float* ppred = &MemoryMarshal.GetReference(pred))
                fixed (float* pscores = &MemoryMarshal.GetReference(scores))
                {
                    ret = (WarpCoreStatus)WarpCore.pca_scores_to_data(ref info, (nint)pscores, (nint)pmeanpcs, (nint)ppred);
                }
            }

            return ret == WarpCoreStatus.WCORE_OK;
        }

        public MatrixCollection ToMatrixCollection()
        {
            MatrixCollection ret = new MatrixCollection();
            ret[KeyPcsMean] = new Matrix<float>(pcsMean, info.n + 1, info.m);
            ret[KeyPcVariance] = new Matrix<float>(PcVariance);

            if (allow is not null)
                ret[KeyAllow] = new Matrix<int>(allow);

            return ret;
        }

        public override string ToString()
        {
            return $"PCA dim={info.m} obs={info.n} pcs.req={info.npcs} pcs.valid={info.num_valid} status={info.status}";
        }
       
        public static Pca? FromMatrixCollection(MatrixCollection mc)
        {
            if (mc.TryGetMatrix(KeyPcsMean, out Matrix<float>? matPcsMean) &&
                matPcsMean is not null &&
                mc.TryGetMatrix(KeyPcVariance, out Matrix<float>? matVar) &&
                matVar is not null)
            {
                PcaInfo info = new PcaInfo()
                {
                    m = matPcsMean.Rows,
                    n = matPcsMean.Columns - 1,
                    npcs = mc.Count
                };

                int[]? allow = null;
                if (mc.TryGetMatrix(KeyAllow, out Matrix<int>? matAllow) && matAllow is not null)
                    allow = matAllow.Data;

                if (allow is null)
                {
                    int numAllow = (matPcsMean.Rows + 31) / 32;
                    int[] allowBitField = new int[numAllow];
                    for (int i = 0; i < numAllow; i++)
                        allowBitField[i] = -1;
                    allow = allowBitField;
                }

                return new Pca(PcaSourceDataKind.VertexPositions, matPcsMean.Data, matVar.Data, allow, info);
            }

            return null;
        }

        public static Pca? Fit(IReadOnlyList<PointCloud> pcls, bool[] vertexAllow, bool scale = false)
        {
            int n = pcls.Count;
            int m = 3 * pcls[0].VertexCount;

            BufferSegment<Vector3>[] pins = new BufferSegment<Vector3>[n];
            nint[] handles = new nint[n];
            for (int i = 0; i < n; i++)
            {
                pcls[i].TryGetData(MeshSegmentSemantic.Position, out pins[i]);
                handles[i] = pins[i].Lock();
            }

            int[] allowBitField = BitMask.MakeBitMask(vertexAllow, 3);

            PcaInfo pcaInfo = new PcaInfo { m = m, n = n, npcs = n, flags = 0 };

            float[] pcsMean = new float[(n + 1) * m];
            float[] pcVar = new float[n];

            WarpCoreStatus ret = WarpCoreStatus.WCORE_INVALID_ARGUMENT;
            unsafe
            {
                fixed (nint* ppdata = &MemoryMarshal.GetReference(handles.AsSpan()))
                fixed (int* pallow = &MemoryMarshal.GetReference(allowBitField.AsSpan()))
                fixed (float* pmeanpcs = &MemoryMarshal.GetReference(pcsMean.AsSpan()))
                fixed (float* pvar = &MemoryMarshal.GetReference(pcVar.AsSpan()))
                {
                    ret = (WarpCoreStatus)WarpCore.pca_fit(ref pcaInfo, (nint)ppdata, (nint)pallow, (nint)pmeanpcs, (nint)pvar);
                }
            }

            for (int i = 0; i < n; i++)
                pins[i].Unlock();

            if (ret != WarpCoreStatus.WCORE_OK)
                return null;

            return new Pca(PcaSourceDataKind.VertexPositions, pcsMean, pcVar, allowBitField, pcaInfo);
        }

        public static Pca? Fit(float[] mat, int cols, bool scale = false)
        {
            int n = mat.Length / cols;
            int m = cols;

            GCHandle matPin = GCHandle.Alloc(mat, GCHandleType.Pinned);
            nint matPtr = matPin.AddrOfPinnedObject();

            nint[] handles = new nint[n];
            for (int i = 0; i < n; i++)
                handles[i] = matPtr + 4 * i * m;

            // Make a full whitelist until the native side can support that implicitly.
            int numAllow = (m + 31) / 32;
            int[] allowBitField = new int[numAllow];
            for (int i = 0; i < numAllow; i++)
                allowBitField[i] = -1;

            PcaInfo pcaInfo = new PcaInfo { m = m, n = n, npcs = n, flags = 0 };
            if (scale) pcaInfo.flags |= (int)PCA_FLAGS.PCA_SCALE_TO_UNITY;

            float[] pcsMean = new float[(n + 1) * m];
            float[] pcVar = new float[n];

            WarpCoreStatus ret = WarpCoreStatus.WCORE_INVALID_ARGUMENT;
            unsafe
            {
                fixed (nint* ppdata = &MemoryMarshal.GetReference(handles.AsSpan()))
                fixed (int* pallow = &MemoryMarshal.GetReference(allowBitField.AsSpan()))
                fixed (float* pmeanpcs = &MemoryMarshal.GetReference(pcsMean.AsSpan()))
                fixed (float* pvar = &MemoryMarshal.GetReference(pcVar.AsSpan()))
                {
                    ret = (WarpCoreStatus)WarpCore.pca_fit(ref pcaInfo, (nint)ppdata, (nint)pallow, (nint)pmeanpcs, (nint)pvar);
                }
            }

            if (ret != WarpCoreStatus.WCORE_OK)
                return null;

            return new Pca(PcaSourceDataKind.General, pcsMean, pcVar, allowBitField, pcaInfo);
        }
    }
}
