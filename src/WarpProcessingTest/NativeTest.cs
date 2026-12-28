using SharpDX.Direct3D11;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.Numerics;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Runtime.Intrinsics.X86;
using System.Text;
using System.Windows.Forms.Design;
using Warp9.Data;
using Warp9.Native;
using Warp9.Processing;
using Warp9.Utils;
using Warp9.Viewer;

namespace Warp9.Test
{
    [TestClass]
    public class NativeTest
    {
        private static void SetOptPath(WarpCoreOptimizationPath p)
        {
            WarpCoreOptimizationPath ret = WarpCore.LimitOptimizationPath(p);

            if (p != WarpCoreOptimizationPath.Maximum && (((int)ret & (int)p) != (int)p))
                Assert.Inconclusive("This platform is incapable of executing the optimization path " + p.ToString());
        }

        private static void RestoreOptPath()
        {
            WarpCore.LimitOptimizationPath();
        }

        private static void AssertMatrixEqual(Matrix4x4 expected, Matrix4x4 got, float tol = 1e-6f)
        {
            Matrix4x4 d = expected - got;

            if (d.FrobeniusNorm() > tol)
            {
                Console.WriteLine("Wanted: " + expected.ToString());
                Console.WriteLine("Got   : " + got.ToString());
                Assert.Fail(string.Format("Matrices are not equal within {0}.", tol));
            }
        }

        private static PointCloud DistortPcl(PointCloud pcl, Vector3 t, float scale, float noise)
        {
            MeshBuilder mb = pcl.ToBuilder();
            List<Vector3> pos = mb.GetSegmentForEditing<Vector3>(MeshSegmentSemantic.Position, true).Data;

            Random rand = new Random(74656);
            for (int i = 0; i < pos.Count; i++)
            {
                Vector3 gn = new Vector3(rand.NextSingle() * noise, rand.NextSingle() * noise, rand.NextSingle() * noise);
                pos[i] = scale * pos[i] + t + gn;
            }

            return mb.ToPointCloud();
        }

        private static PointCloud TranslateTwistPcl(PointCloud pcl, Vector3 t, float twist)
        {
            MeshBuilder mb = pcl.ToBuilder();
            List<Vector3> pos = mb.GetSegmentForEditing<Vector3>(MeshSegmentSemantic.Position, true).Data;

            Random rand = new Random(74656);
            for (int i = 0; i < pos.Count; i++)
            {
                Vector3 pt = pos[i];

                float angle = twist * pt.X;
                float s = MathF.Sin(angle);
                float c = MathF.Cos(angle);

                Vector3 twisted = new Vector3(
                    pt.X,
                    c * pt.Y - s * pt.Z,
                    s * pt.Y + c * pt.Z);

                pos[i] = twisted + t;                
            }

            return mb.ToPointCloud();
        }

        private static void ComparePcls(PointCloud pcl1, PointCloud pcl2)
        {
            Assert.IsTrue(pcl1.TryGetData(MeshSegmentSemantic.Position, out ReadOnlySpan<Vector3> v1));
            Assert.IsTrue(pcl2.TryGetData(MeshSegmentSemantic.Position, out ReadOnlySpan<Vector3> v2));
           
            float dmin = float.MaxValue;
            float dmax = float.MinValue;
            float dsum = 0;
            for (int i = 0; i < v1.Length; i++)
            {
                float d = Vector3.Distance(v1[i], v2[i]);
                dsum += d;
                if (d < dmin) dmin = d;
                if (d > dmax) dmax = d;
            }
            float davg = dsum / v1.Length;

            Console.WriteLine(string.Format("d={0}..{1} dmean={2}",
                dmin, dmax, davg));
        }

        [TestMethod]
        public void InfoTest()
        {
            const int MaxDataLen = 1024;
            Span<byte> sb = stackalloc byte[MaxDataLen];
            
            foreach (WarpCoreInfoIndex idx in Enum.GetValues(typeof(WarpCoreInfoIndex)))
            {
                Console.WriteLine(idx.ToString() + ": " + WarpCore.GetInfoString(idx));
            }
        }

        [TestMethod]
        public void LibrarySelectionTest()
        {
            WarpCore.GetInfoString(WarpCoreInfoIndex.VERSION); // force the library to be loaded

            List<string> loaded = new List<string>();
            foreach (ProcessModule module in Process.GetCurrentProcess().Modules)
            {
                if (module.ModuleName.StartsWith("WarpCore", StringComparison.OrdinalIgnoreCase))
                    loaded.Add(module.ModuleName.ToLowerInvariant());
            }

            if (RuntimeInformation.ProcessArchitecture == Architecture.Arm64)
            {
                CollectionAssert.AreEqual(new string[] { "warpcore-arm64.dll" }, loaded);
                return;
            }

            bool avx512 = Avx512F.IsSupported && Avx512F.VL.IsSupported && Avx512BW.IsSupported &&
                Avx512CD.IsSupported && Avx512DQ.IsSupported;

            CollectionAssert.AreEqual(new string[] { avx512 ? "warpcore-avx512.dll" : "warpcore-avx2.dll" }, loaded);
            StringAssert.Contains(WarpCore.GetInfoString(WarpCoreInfoIndex.EIGEN_VERSION), avx512 ? "avx512" : "avx2");
        }

        [TestMethod]
        [DataRow(CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(CpdInitMethod.CPD_INIT_CLUSTERED)]
        public void CpdInitDefaultTest(CpdInitMethod initmeth)
        {
            Mesh mesh = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            PointCloud pcl = mesh;
            CpdConfiguration cfg = new CpdConfiguration()
            {
                InitMethod = initmeth,
                Beta = 4
            };

            Stopwatch sw = Stopwatch.StartNew();
            WarpCoreStatus stat = CpdContext.TryInitNonrigidCpd(out CpdContext? ctx, pcl, cfg);
            sw.Stop();
            Console.WriteLine($"Done in {sw.Elapsed.TotalMilliseconds:F1}ms");

            Assert.AreEqual(WarpCoreStatus.WCORE_OK, stat);
            Assert.IsNotNull(ctx);

            Console.WriteLine(ctx.ToString());

            int neig = ctx.NumEigenvectors;
            int m = pcl.VertexCount;
            ReadOnlySpan<float> initData = MemoryMarshal.Cast<byte, float>(ctx.NativeInitData);
            ReadOnlySpan<float> lambda = initData.Slice(0, neig);
            ReadOnlySpan<float> q = initData.Slice(m * 2);

            Console.WriteLine("Eigenvalues: " +
                string.Join(", ", lambda.ToArray().Select((l) => l.ToString())));

            Console.WriteLine("Q: " + q.Length + " Bytes.");

            Bitmap bmpEigenvectors = VisualizeEigenvectors(mesh, new Size(128, 128), neig, q);
            bmpEigenvectors.Save(Path.Combine(BitmapAsserts.ResultPath, $"CpdInitDefaultTest_{initmeth}.png"));

            TestEigenvectors(q, m, neig);
        }

        public static Bitmap VisualizeEigenvectors(Mesh m, Size frameSize, int neigs, ReadOnlySpan<float> d)
        {
            HeadlessRenderer rend = ComplexTests.CreateRenderer();
            RenderItemMesh rim = new RenderItemMesh
            {
                Mesh = m,
                Lut = Lut.Create(256, Lut.JetColors),
                Style = MeshRenderStyle.ColorLut,// | MeshRenderStyle.ShowValueLevel;
                ModelMatrix = Matrix4x4.CreateTranslation(-1.4f, -2.0f, -2.0f),
                ValueMax = 0.02f,
                ValueMin = -0.02f,
                LevelValue = 0,
                FillColor = Color.Black
            };
            rend.AddRenderItem(rim);

            int nv = m.VertexCount;

            Bitmap ret = new Bitmap(frameSize.Width, frameSize.Height * neigs, PixelFormat.Format32bppArgb);
            BitmapData bmp = ret.LockBits(new Rectangle(0, 0, frameSize.Width, frameSize.Height * neigs),
                ImageLockMode.ReadWrite, PixelFormat.Format32bppArgb);

            float[] attr = new float[nv];

            unsafe
            {
                int numBytesFrame = bmp.Stride * frameSize.Height;

                for (int i = 0; i < neigs; i++)
                {
                    d.Slice(i * nv, nv).CopyTo(attr.AsSpan());
                    rim.SetValueField(new BufferSegment<float>(attr));

                    rend.Present();
                    Span<byte> s = new Span<byte>((void*)(bmp.Scan0 + i * numBytesFrame), numBytesFrame);
                    rend.ExtractColor(s);
                }
            }

            ret.UnlockBits(bmp);
            return ret;
        }

        private static void TestEigenvectors(ReadOnlySpan<float> d, int nv, int neigs)
        {
            bool fail = false;
            for (int i = 0; i < neigs - 1; i++)
            {
                for (int j = i + 1; j < neigs; j++)
                {
                    double dot = 0;

                    for (int k = 0; k < nv; k++)
                        dot += (double)d[k + i * nv] * d[k + j * nv];

                    if (dot > 1e-6)
                    {
                        Console.WriteLine($"Q{i} . Q{j} = {dot}");
                        fail = true;
                    }
                }
            }

            for (int i = 0; i < neigs - 1; i++)
            {
                double dot = 0;

                for (int k = 0; k < nv; k++)
                    dot += (double)d[k + i * nv] * d[k + i * nv];

                if (Math.Abs(dot - 1) > 1e-4)
                {
                    Console.WriteLine($"| Q{i} | = {Math.Sqrt(dot)}");
                    fail = true;
                }              
            }

            Assert.IsFalse(fail);
        }

        [DoNotParallelize]
        [TestMethod]
        [DataRow(false, WarpCoreOptimizationPath.Avx2)]
        [DataRow(false, WarpCoreOptimizationPath.Avx512)]
        [DataRow(false, WarpCoreOptimizationPath.Neon)]
        [DataRow(true)]
        public void CpdRegDefaultTest(bool useGpu, WarpCoreOptimizationPath opt=WarpCoreOptimizationPath.Maximum)
        {
            SetOptPath(opt);
            Mesh pcl = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            PointCloud pclTarget = DistortPcl(pcl, Vector3.Zero, 1.10f, 0.25f);

            CpdConfiguration cpdCfg = new CpdConfiguration();
            cpdCfg.UseGpu = useGpu;
            WarpCoreStatus stat = CpdContext.TryInitNonrigidCpd(out CpdContext? ctx, pcl, cpdCfg);
            Assert.AreEqual(WarpCoreStatus.WCORE_OK, stat);
            Assert.IsNotNull(ctx);
            Console.WriteLine(ctx.ToString());

            WarpCoreStatus regStat = ctx.Register(pclTarget, out PointCloud? pclBent, out CpdResult result);
            RestoreOptPath();
            Console.WriteLine(result.ToString());
            Assert.IsNotNull(pclBent);
            //Assert.AreEqual(regStat, WarpCoreStatus.WCORE_OK);
            Assert.AreEqual(pcl.VertexCount, pclBent.VertexCount);

            Console.WriteLine("Y-X:");
            ComparePcls(pcl, pclTarget);
            Console.WriteLine();
            Console.WriteLine("T-X:");
            ComparePcls(pclBent, pclTarget);
            Console.WriteLine();
            Console.WriteLine("T-Y:");
            ComparePcls(pclBent, pcl);

            TestUtils.Render(string.Format("CpdRegDefaultTest_{0}_{1}_0.png", useGpu ? "cuda" : "cpu", opt.ToString()),
                new TestRenderItem(TriStyle.PointCloud, pcl, wireCol:Color.Red),
                new TestRenderItem(TriStyle.PointCloud, pclTarget, wireCol:Color.Green),
                new TestRenderItem(TriStyle.PointCloud, pclBent, wireCol:Color.White));
        }

        [TestMethod]
        public void GpaTeapotsTest()
        {   
            Mesh pcl1 = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            PointCloud pcl2 = DistortPcl(pcl1, new Vector3(0.5f, 0.2f, -0.1f), 0.80f, 0.25f);
            PointCloud pcl3 = DistortPcl(pcl1, Vector3.Zero, 1.10f, 0.1f);

            PointCloud[] pcls = new PointCloud[3] { pcl1, pcl2, pcl3 };

            Gpa gpa = Gpa.Fit(pcls);
            Console.WriteLine(gpa.ToString());

            HeadlessRenderer rend = TestUtils.CreateRenderer();
            rend.RasterFormat = new RasterInfo(512, 512);
            Matrix4x4 modelMat = Matrix4x4.CreateTranslation(-0.5f, 0f, -0.5f);
            TestUtils.Render(rend, "GpaTeapotsTest_0.png", modelMat,
               new TestRenderItem(TriStyle.PointCloud, gpa.Mean, wireCol: Color.White),
               new TestRenderItem(TriStyle.PointCloud, gpa.GetTransformed(0), wireCol: Color.DarkRed),
               new TestRenderItem(TriStyle.PointCloud, gpa.GetTransformed(1), wireCol: Color.DarkGreen),
               new TestRenderItem(TriStyle.PointCloud, gpa.GetTransformed(2), wireCol: Color.DarkBlue));
        }

        [TestMethod]
        public void OpaTeapotsTest()
        {
            //Mesh pcl1 = TestUtils.MakeCubeIndexed(1);
            Mesh pcl1 = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            PointCloud pcl2 = DistortPcl(pcl1, new Vector3(1.0f, 0.0f, 0.0f), 1.1f, 0.0f);

            Rigid3 rigid = RigidTransform.FitOpa(pcl2, pcl1); // rigid transforms pcl1 -> pcl2
            PointCloud? pcl2a = RigidTransform.TransformPosition(pcl1, rigid);
            Assert.IsNotNull(pcl2a);
            
            PclStat3 stat1 = RigidTransform.MakePclStats(pcl2);
            Console.WriteLine(string.Format("Target: x0={0}, x1={1}, center={2}, cs={3}",
                stat1.x0.ToString(), stat1.x1.ToString(), stat1.Center.ToString(), stat1.size));
            
            PclStat3 stat2a = RigidTransform.MakePclStats(pcl2a);
            Console.WriteLine(string.Format("Result: x0={0}, x1={1}, center={2}, cs={3}",
                stat2a.x0.ToString(), stat2a.x1.ToString(), stat2a.Center.ToString(), stat2a.size));


            ComparePcls(pcl2a, pcl2);

            HeadlessRenderer rend = TestUtils.CreateRenderer();
            rend.RasterFormat = new RasterInfo(512, 512);
            Matrix4x4 modelMat = Matrix4x4.CreateTranslation(-2.5f, -2.5f, -2.5f);
            TestUtils.Render(rend, "OpaTeapotsTest_0.png", modelMat,
               new TestRenderItem(TriStyle.PointCloud, pcl1, wireCol: Color.FromArgb(40, 40, 40)),
               new TestRenderItem(TriStyle.PointCloud, pcl2, wireCol: Color.LightGreen),
               new TestRenderItem(TriStyle.PointCloud, pcl2a, wireCol: Color.Red));
        }

        [DoNotParallelize]
        [TestMethod]
        [DataRow(PCL_IMPUTE_METHOD.TPS_GRIDSEL, 2)]
        [DataRow(PCL_IMPUTE_METHOD.TPS_GRIDSEL, 6)]
        [DataRow(PCL_IMPUTE_METHOD.LSTPS_GRIDSEL, 6)]
        public void ImputeTest(PCL_IMPUTE_METHOD method, int q)
        {
            Mesh teapot = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            PointCloud twisted = TranslateTwistPcl(teapot, new Vector3(0.5f, -0.2f, 0.1f), 0.25f);

            twisted.TryGetData(MeshSegmentSemantic.Position, out BufferSegment<Vector3> pos);

            MeshBuilder mb = new MeshBuilder();
            List<Vector3> damagedPos = mb.GetSegmentForEditing<Vector3>(MeshSegmentSemantic.Position, false).Data;

            int nv = teapot.VertexCount;
            int nvgood = nv / 3;
            bool[] allow = new bool[nv];

            for (int i = 0; i < nvgood; i++)
            {
                allow[i] = true;
                damagedPos.Add(pos.Data[i]);
            }

            for (int i = nvgood; i < nv; i++)
            {
                allow[i] = false;
                damagedPos.Add(0.2f * pos.Data[i]);
            }

            PointCloud damaged = mb.ToPointCloud();
            int[] allowbit = BitMask.MakeBitMask(allow);

            PointCloud? imputed = MeshImputation.ImputePositions(teapot, damaged, allowbit, quality: q, method: method);
            Assert.IsNotNull(imputed);

            imputed.TryGetData(MeshSegmentSemantic.Position, out BufferSegment<Vector3> pos2);
            twisted.TryGetData(MeshSegmentSemantic.Position, out BufferSegment<Vector3> pos3);

            float rmse = 0;
            int numImputed = 0;
            for (int i = 0; i < nv; i++)
            {
                if (!allow[i])
                {
                    rmse += Vector3.DistanceSquared(pos2.Data[i], pos3.Data[i]);
                    numImputed++;
                }
            }
            rmse = MathF.Sqrt(rmse / numImputed);

            Console.WriteLine($"Error: {rmse}");

            TestUtils.Render($"ImputeTest_{method}_{q}_0.png",
               new TestRenderItem(TriStyle.MeshFilled, Mesh.FromPointCloud(twisted, teapot), col: Color.DarkCyan),
               new TestRenderItem(TriStyle.MeshFilled, Mesh.FromPointCloud(imputed, teapot), col: Color.White));
        }

        [TestMethod]
        public void TpsTest()
        {
            PointCloud pcl = TestUtils.MakeRegularGridLines(new Vector3(-3, -3, -3), new Vector3(3, 3, 3), 8, 6);

            PointCloud pclFrom = TestUtils.MakePcl(
                new Vector3(-3, -3, -3), new Vector3(-3, -3, 3), new Vector3(-3, 3, -3), new Vector3(-3, 3, 3),
                new Vector3(3, -3, -3), new Vector3(3, -3, 3), new Vector3(3, 3, -3), new Vector3(3, 3, 3),
                new Vector3(0, 0, 0));

            PointCloud pclTo = TestUtils.MakePcl(
                new Vector3(-3, -3, -3), new Vector3(-3, -3, 3), new Vector3(-3, 3, -3), new Vector3(-3, 3, 3),
                 new Vector3(2, -2, -2), new Vector3(2, -2, 2), new Vector3(2, 2, -2), new Vector3(2, 2, 2),
                 new Vector3(-3, 0, 0));

            using TransformContext tps = TransformContext.FitTps(pclFrom, pclTo);
            PointCloud twisted = tps.TransformPosition(pcl);

            TestUtils.Render("TpsTest_0.png",
                new TestRenderItem(TriStyle.Landmarks, pclFrom, col: Color.Red, lmScale: 0.04f),
                new TestRenderItem(TriStyle.Landmarks, pclTo, col: Color.Green, lmScale: 0.04f),
                new TestRenderItem(TriStyle.LineSegments, twisted, wireCol: Color.FromArgb(32, Color.White), bm: BlendMode.Additive));
        }

        [TestMethod]
        public void TpsTrivialTest()
        {
            // TPS should transform the initial points exactly to the destination points

            PointCloud pclFrom = TestUtils.MakePcl(
                new Vector3(-3, -3, -3), new Vector3(-3, -3, 3), new Vector3(-3, 3, -3), new Vector3(-3, 3, 3),
                new Vector3(3, -3, -3), new Vector3(3, -3, 3), new Vector3(3, 3, -3), new Vector3(3, 3, 3),
                new Vector3(0, 0, 0));

            PointCloud pclTo = TestUtils.MakePcl(
                new Vector3(-3, -3, -3), new Vector3(-3, -3, 3), new Vector3(-3, 3, -3), new Vector3(-3, 3, 3),
                 new Vector3(2, -2, -2), new Vector3(2, -2, 2), new Vector3(2, 2, -2), new Vector3(2, 2, 2),
                 new Vector3(-3, 0, 0));

            using TransformContext tps = TransformContext.FitTps(pclFrom, pclTo);
            PointCloud twisted = tps.TransformPosition(pclFrom);

            Assert.IsTrue(pclTo.TryGetData(MeshSegmentSemantic.Position, out ReadOnlySpan<Vector3> pos0));
            Assert.IsTrue(twisted.TryGetData(MeshSegmentSemantic.Position, out ReadOnlySpan<Vector3> pos1));

            for (int i = 0; i < pclFrom.VertexCount; i++)
            {
                float d = Vector3.Distance(pos0[i], pos1[i]);
                Assert.IsLessThan(1e-5f, d);
            }
        }

        public static void TrigridRaycastTestCase(string referenceFileName, int gridCells, int bitmapSize)
        {
            Mesh mesh = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            SearchContext.TryInitTrigrid(mesh, gridCells, out SearchContext? ctx);
            Assert.IsNotNull(ctx);

            Vector3 camera = new Vector3(2.0f, 3.5f, 0.5f);

            TestUtils.GenerateRays(camera, bitmapSize, bitmapSize, out Vector3[] p0, out Vector3[] d);
            int n = bitmapSize * bitmapSize;
            int[] hit = new int[n];
            float[] t = new float[n];

            for (int i = 0; i < n; i++)
                p0[i] += 1.5f * camera;

            DateTime t0 = DateTime.Now;
            ctx.Raycast(p0.AsSpan(), d.AsSpan(), n, hit.AsSpan(), t.AsSpan());
            DateTime t1 = DateTime.Now;
            double seconds = (t1 - t0).TotalSeconds;

            Console.WriteLine(string.Format("{0} rays in {1:F3} seconds, {2:F1} rays per second",
                bitmapSize * bitmapSize, seconds, bitmapSize * bitmapSize / seconds));

            Bitmap bmp = TestUtils.RenderAsHeatmap(bitmapSize, bitmapSize, 6, 10,
               (i, j) => (hit[j * bitmapSize + i] < 0) ? -1 : t[j * bitmapSize + i]);

            BitmapAsserts.AssertEqual(referenceFileName, bmp);

            ctx.Dispose();
        }

        [TestMethod]
        public void Trigrid16RaycastTest()
        {
            TrigridRaycastTestCase("TrigridRaycast16Test_0.png", 16, 128);
        }

        [TestMethod]
        public void Trigrid1RaycastTest()
        {
            TrigridRaycastTestCase("TrigridRaycast1Test_0.png", 1, 128);
        }

        [TestMethod]
        public void TrigridNnBarycentricTest()
        {
            (int[] hit, ResultInfoDPtBary[] res, Mesh m) = TrigridNnTestCase(string.Empty, 1, 32, false);
            m.TryGetData(MeshSegmentSemantic.Position, out ReadOnlySpan<Vector3> pos);
            m.TryGetIndexData(out ReadOnlySpan<FaceIndices> indices);

            int nv = m.VertexCount;
            int nh = hit.Length;
            int numTested = 0;
            for (int i = 0; i < nh; i++)
            {
                if (hit[i] < 0) continue;
                FaceIndices fi = indices[hit[i]];
                Vector3 posStraight = new Vector3(res[i].x, res[i].y, res[i].z);
                Vector3 posFromBary = MiscUtils.SampleTriangleBarycentric(pos, fi, nv, res[i].u, res[i].v);
                float d = Vector3.Distance(posStraight, posFromBary);

                if (d > 1e-6f)
                {
                    Console.WriteLine($"idx = {i}, hit = {hit[i]}, nt = {numTested}");
                    Console.WriteLine("a = " + pos[fi.I0].ToString());
                    Console.WriteLine("b = " + pos[fi.I1].ToString());
                    Console.WriteLine("c = " + pos[fi.I2].ToString());
                    Console.WriteLine($"u = {res[i].u}, v={res[i].v}");
                    Console.WriteLine($"d = {res[i].d}");
                    Console.WriteLine("want: " + posStraight.ToString());
                    Console.WriteLine("got : " + posFromBary.ToString());
                    Console.WriteLine("err = " + d.ToString());
                    Assert.Fail();
                }
                numTested++;
            }
        }
        
        [TestMethod]
        public void WideTrigridNnTestCase()
        {
            const int bitmapSize = 128;
            const float scale = 3;
            Mesh mesh = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            SearchContext.TryInitTrigrid(mesh, 16, out SearchContext? ctx);
            Assert.IsNotNull(ctx);

            Aabb bbox = ctx.GetSpan();
            Assert.IsFalse(bbox.IsInvalid);
            Console.WriteLine(bbox.ToString());

            // x0=<-3, 0, -2>, x1=<3.434, 3.15, 2>, center=<0.053937342, 1.7241387, -0.00024491842>, cs=2.0256174
            TestUtils.GenerateGrid(bitmapSize, bitmapSize,
                scale * new Vector3(-3.5f, 5.2f, 0f), scale * new Vector3(3.5f, 5.2f, 0f), scale * new Vector3(-3.5f, -1.8f, 0f),
                out Vector3[] pts);

            int[] hit = new int[bitmapSize * bitmapSize];
            ResultInfoDPtBary[] res = new ResultInfoDPtBary[bitmapSize * bitmapSize];

            Stopwatch sw = new Stopwatch();
            sw.Start();
            ctx.Nearest(pts.AsSpan(), bitmapSize * bitmapSize, 100.0f, hit.AsSpan(), res.AsSpan());
            sw.Stop();

            Console.WriteLine("{0:F1} queries per second",
                bitmapSize * bitmapSize / sw.Elapsed.TotalSeconds);

           
            Bitmap bmp = TestUtils.RenderAsHeatmap(bitmapSize, bitmapSize, 0, scale * 1.5f,
                (i, j) => MathF.Sqrt(res[j * bitmapSize + i].d));

            BitmapAsserts.AssertEqual("WideTrigridNnTestCase_0.png", bmp);
           
            ctx.Dispose();
        }

        public (int[], ResultInfoDPtBary[], Mesh) TrigridNnTestCase(string referenceFileName, int gridCells, int bitmapSize, bool render=true)
        {
            Mesh mesh = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            SearchContext.TryInitTrigrid(mesh, gridCells, out SearchContext? ctx);
            Assert.IsNotNull(ctx);

            Aabb bbox = ctx.GetSpan();
            Assert.IsFalse(bbox.IsInvalid);
            Console.WriteLine(bbox.ToString());

            // x0=<-3, 0, -2>, x1=<3.434, 3.15, 2>, center=<0.053937342, 1.7241387, -0.00024491842>, cs=2.0256174
            TestUtils.GenerateGrid(bitmapSize, bitmapSize,
                new Vector3(-3.5f, 5.2f, 0f), new Vector3(3.5f, 5.2f, 0f), new Vector3(-3.5f, -1.8f, 0f),
                out Vector3[] pts);

            int[] hit = new int[bitmapSize * bitmapSize];
            ResultInfoDPtBary[] res = new ResultInfoDPtBary[bitmapSize * bitmapSize];

            Stopwatch sw = new Stopwatch();
            sw.Start();
            ctx.Nearest(pts.AsSpan(), bitmapSize * bitmapSize, 1.0f, hit.AsSpan(), res.AsSpan());           
            sw.Stop();

            Console.WriteLine("{0:F1} queries per second",
                bitmapSize * bitmapSize / sw.Elapsed.TotalSeconds);

            if (render)
            {
                Bitmap bmp = TestUtils.RenderAsHeatmap(bitmapSize, bitmapSize, 0, 2,
                    (i, j) => MathF.Sqrt(res[j * bitmapSize + i].d));

                BitmapAsserts.AssertEqual(referenceFileName, bmp);
            }

            ctx.Dispose();

            return (hit, res, mesh);
        }

        [TestMethod]
        public void Trigrid16NnTest()
        {
            TrigridNnTestCase("Trigrid16NnTest_0.png", 16, 128);
        }

        [TestMethod]
        public void Trigrid1NnTest()
        {
            TrigridNnTestCase("Trigrid1NnTest_0.png", 1, 128);
        }

        [TestMethod]
        [DataRow(1)]
        [DataRow(12)]
        [DataRow(16)]
        public void TrigridNnBaryTest(int gridCells)
        {
            const int bitmapSize = 512;         

            Mesh mesh = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            SearchContext.TryInitTrigrid(mesh, gridCells, out SearchContext? ctx);
            Assert.IsNotNull(ctx);

            Aabb bbox = ctx.GetSpan();
            Assert.IsFalse(bbox.IsInvalid);
            Console.WriteLine(bbox.ToString());

            // The grid is offset 0.01 along z, to stop fighting artifacts.
            // x0=<-3, 0, -2>, x1=<3.434, 3.15, 2>, center=<0.053937342, 1.7241387, -0.00024491842>, cs=2.0256174
            TestUtils.GenerateGrid(bitmapSize, bitmapSize,
                new Vector3(-3.5f, 5.2f, 0.01f), new Vector3(3.5f, 5.2f, 0.01f), new Vector3(-3.5f, -1.8f, 0.01f),
                out Vector3[] pts);

            int[] hit = new int[bitmapSize * bitmapSize];
            ResultInfoDPtBary[] res = new ResultInfoDPtBary[bitmapSize * bitmapSize];

            Stopwatch sw = new Stopwatch();
            sw.Start();
            ctx.Nearest(pts.AsSpan(), bitmapSize * bitmapSize, 1.0f, hit.AsSpan(), res.AsSpan());
            sw.Stop();

            Console.WriteLine("{0:F1} queries per second",
                bitmapSize * bitmapSize / sw.Elapsed.TotalSeconds);

            Bitmap bmp = TestUtils.RenderAsColors(bitmapSize, bitmapSize,
                (i, j) =>
                {
                    int idx = i + j * bitmapSize;
                    if (res[idx].u < 0 || res[idx].u > 1 || res[idx].v < 0 || res[idx].v > 1)
                        return new Vector3(1, 1, 1);

                    return new Vector3(res[idx].u, res[idx].v, 0);
                });

            BitmapAsserts.AssertEqual($"TrigridNnBaryTest_{gridCells}.png", bmp);

            ctx.Dispose();
        }

        [TestMethod]
        [DataRow(1)]
        [DataRow(2)]
        [DataRow(12)]
        public void TrigridRaycastBaryTest(int gridCells)
        {
            const int bitmapSize = 512;
                       
            Mesh mesh = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            SearchContext.TryInitTrigrid(mesh, gridCells, out SearchContext? ctx);
            Assert.IsNotNull(ctx);

            Vector3 camera = new Vector3(2.0f, 3.5f, 0.5f);

            TestUtils.GenerateRays(camera, bitmapSize, bitmapSize, out Vector3[] p0, out Vector3[] d);
            int n = bitmapSize * bitmapSize;
            int[] hit = new int[n];
            ResultInfoTBary[] t = new ResultInfoTBary[n];

            for (int i = 0; i < n; i++)
                p0[i] += 1.5f * camera;

            DateTime t0 = DateTime.Now;
            ctx.Raycast(p0.AsSpan(), d.AsSpan(), n, hit.AsSpan(), t.AsSpan());
            DateTime t1 = DateTime.Now;
            double seconds = (t1 - t0).TotalSeconds;

            Console.WriteLine(string.Format("{0} rays in {1:F3} seconds, {2:F1} rays per second",
                bitmapSize * bitmapSize, seconds, bitmapSize * bitmapSize / seconds));

            Bitmap bmp = TestUtils.RenderAsColors(bitmapSize, bitmapSize,
                 (i, j) =>
                 {
                     int idx = i + j * bitmapSize;
                     if (hit[idx] >= 0)
                     {
                         if (t[idx].u < 0 || t[idx].u > 1 || t[idx].v < 0 || t[idx].v > 1)
                             return new Vector3(1, 1, 1);
                         
                         return new Vector3(t[idx].u, t[idx].v, 0);
                     }
                     else
                     {
                         return Vector3.UnitZ;
                     }
                 });

            BitmapAsserts.AssertEqual($"TrigridRaycastBaryTest_{gridCells}.png", bmp);

            ctx.Dispose();
            ctx.Dispose();
        }

        [TestMethod]
        public void PclStatsTest()
        {
            Mesh mesh = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            PclStat3 stat = RigidTransform.MakePclStats(mesh);

            Aabb aabb = new Aabb(stat.Min, stat.Max);
            mesh.TryGetData(MeshSegmentSemantic.Position, out BufferSegment<Vector3>? seg);
            Assert.IsNotNull(seg);
            for (int i = 0; i < seg.Count; i++)
                Assert.IsTrue(aabb.Contains(seg[i]));

            Console.WriteLine(string.Format("x0={0}, x1={1}, center={2}, cs={3}",
                stat.x0.ToString(), stat.x1.ToString(), stat.Center.ToString(), stat.size));
        }

        [TestMethod]
        public void RigidToMatrixTest()
        {
            AssertMatrixEqual(Matrix4x4.Identity, Rigid3.Identity.ToMatrix());

            Rigid3 scale2 = new Rigid3(Vector3.Zero, 0.5f, Vector3.UnitX, Vector3.UnitY, Vector3.UnitZ);
            AssertMatrixEqual(Matrix4x4.CreateScale(2.0f), scale2.ToMatrix());

            Rigid3 shift124 = new Rigid3(new Vector3(-1, -2, -4), 1, Vector3.UnitX, Vector3.UnitY, Vector3.UnitZ);
            AssertMatrixEqual(Matrix4x4.CreateTranslation(1,2,4), shift124.ToMatrix());

            // TODO: more complex cases
        }

        [TestMethod]
        public void TeapotKMeansTest()
        {
            PointCloud pcl = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            Clustering.FitKMeans(pcl, 100, out int[] labels, out Vector3[] centers);

            int n = pcl.VertexCount;
            for (int i = 0; i < n; i++)
                Assert.IsTrue(labels[i] >= 0 && labels[i] < n);

            MeshBuilder builder = new MeshBuilder();
            List<Vector3> verts = builder.GetSegmentForEditing<Vector3>(MeshSegmentSemantic.Position, false).Data;
            verts.AddRange(centers);
            PointCloud pclK = builder.ToPointCloud();

            TestUtils.Render("TeapotKMeansTest_0.png",
              new TestRenderItem(TriStyle.PointCloud, pcl, wireCol:Color.White),
              new TestRenderItem(TriStyle.Landmarks, pclK, col:Color.Red, lmScale:0.05f));
        }

        [TestMethod]
        [DataRow(2, false)]
        [DataRow(2, true)]
        [DataRow(4, false)]
        [DataRow(4, true)]
        public void TeapotGridSelTest(int dim, bool central)
        {
            PointCloud pcl = TestUtils.LoadObjAsset("teapot.obj", IO.ObjImportMode.PositionsOnly);
            Clustering.FitGridSel(pcl, dim, central, out Vector3[] centers);

            MeshBuilder builder = new MeshBuilder();
            List<Vector3> verts = builder.GetSegmentForEditing<Vector3>(MeshSegmentSemantic.Position, false).Data;
            verts.AddRange(centers);
            PointCloud pclK = builder.ToPointCloud();

            string method = central ? "central" : "fast";

            TestUtils.Render($"TeapotKMeansTest_{method}_{dim}.png",
              new TestRenderItem(TriStyle.PointCloud, pcl, wireCol: Color.White),
              new TestRenderItem(TriStyle.Landmarks, pclK, col: Color.Red, lmScale: 0.05f));
        }

        [TestMethod]
        public void PcaTest()
        {
            TestUtils.LoadBitmapAsFloatGrey("_lena256.png", out float[] bmpData, out int bmpHeight, out int bmpWidth);

            Pca? pca = Pca.Fit(bmpData, bmpWidth, true);
            Assert.IsNotNull(pca);

            Console.WriteLine(pca.ToString());
            Console.WriteLine("Explained variance: " + string.Join(", ", pca.PcVariance.Select((f) => f.ToString("F3"))));

            Bitmap bmpPcs = TestUtils.RenderAsHeatmap(bmpWidth, bmpHeight, 0, 0.2f,
                (c, r) => MathF.Min(0.2f, MathF.Max(0, pca.GetPrincipalComponent(r)[c] + 0.1f)),
                Lut.Create(256, Lut.JetColors));
          

            TestUtils.SaveTestResult("PcaTest_1.png",
                RoundtripPcaTrim(pca, bmpData, bmpHeight, bmpWidth, 100));

            TestUtils.SaveTestResult("PcaTest_2.png",
                RoundtripPcaTrim(pca, bmpData, bmpHeight, bmpWidth, 10));

            //for(int i = 2; i < 150; i++)
            //    TestUtils.SaveTestResult($"PcaTest_X{i:D3}.png",
             //   RoundtripPcaTrim(pca, bmpData, bmpHeight, bmpWidth, i));

            BitmapAsserts.AssertEqual("PcaTest_0.png", bmpPcs);
        }

        [TestMethod]
        public void CorrMatrixEigenvaluesTest()
        {
            //See: test\scripts\cor-mat-eigs.r
            float[] expected = new float[40] { 
                55.701423f, 38.316478f, 23.046215f, 20.318639f, 16.183421f, 12.275957f, 10.678961f, 6.316815f, 4.916583f, 4.478784f, 
                4.110710f, 3.195433f, 3.110023f, 2.872290f, 2.698683f, 2.250760f, 2.101297f, 2.050639f, 1.900717f, 1.645317f, 
                1.521731f, 1.443889f, 1.355204f, 1.218633f, 1.200472f, 1.139819f, 1.094387f, 1.017031f, 0.919515f, 0.907774f, 
                0.900669f, 0.857401f, 0.824264f, 0.766107f, 0.727878f, 0.702464f, 0.663460f, 0.646874f, 0.638331f, 0.610885f };

            TestUtils.LoadBitmapAsFloatGrey("_lena256.png", out float[] bmpData, out int bmpHeight, out int bmpWidth);
            float[] eigs = Eigs.CorMatrixEigenvalues(bmpData.AsSpan(), bmpHeight, bmpWidth, 40);
            Console.WriteLine(string.Join(", ", eigs.Select((t) => t.ToString("F3"))));

            TestUtils.AssertFloatSequence(expected, eigs, 1e-4f);
        }

        // Makes observations of sum(groupSizes) variables. Variables in the same group are perfectly correlated,
        // those in different groups are uncorrelated. The non-zero eigenvalues of the correlation matrix
        // are exactly groupSizes.
        private static float[] MakeGroupedVariables(int[] groupSizes, int numObs)
        {
            int dim = groupSizes.Sum();
            float[] ret = new float[dim * numObs];

            for (int j = 0; j < numObs; j++)
            {
                int idx = 0;
                for (int g = 0; g < groupSizes.Length; g++)
                {
                    double x = Math.Cos(2 * Math.PI * (g + 1) * j / numObs);
                    for (int i = 0; i < groupSizes[g]; i++, idx++)
                        ret[j * dim + idx] = (float)((1 + idx % 7) * x + idx % 5); // scale and offset must not matter
                }
            }

            return ret;
        }

        [TestMethod]
        [DataRow(new int[] { 1000, 500, 300, 200 }, 60)] // more variables than observations
        [DataRow(new int[] { 3000, 1500, 1 }, 9)]
        [DataRow(new int[] { 20, 10, 6, 4 }, 300)] // fewer variables than observations
        [DataRow(new int[] { 7 }, 3)]
        public void CorrMatrixEigenvaluesNonSquareTest(int[] groupSizes, int numObs)
        {
            int dim = groupSizes.Sum();
            float[] data = MakeGroupedVariables(groupSizes, numObs);
            float[] eigs = Eigs.CorMatrixEigenvalues(data, dim, numObs, numObs - 1);
            Console.WriteLine(string.Join(", ", eigs.Select((t) => t.ToString("F3"))));

            Assert.AreEqual(Math.Min(dim, numObs - 1), eigs.Length);
            for (int i = 0; i < eigs.Length; i++)
                Assert.AreEqual(i < groupSizes.Length ? groupSizes[i] : 0, eigs[i], 1e-5f * dim);
        }

        [TestMethod]
        public void CorrMatrixEigenvaluesConstantVariablesTest()
        {
            const int NumObs = 12;
            const int NumConst = 50;
            float[] data = MakeGroupedVariables(new int[] { 100 + NumConst }, NumObs);
            for (int j = 0; j < NumObs; j++)
                data.AsSpan(j * (100 + NumConst), NumConst).Fill(3.3f);

            float[] eigs = Eigs.CorMatrixEigenvalues(data, 100 + NumConst, NumObs, 3);
            Assert.AreEqual(3, eigs.Length);
            Assert.AreEqual(100, eigs[0], 1e-3f);
            Assert.AreEqual(0, eigs[1], 1e-3f);
            Assert.AreEqual(0, eigs[2], 1e-3f);
        }

        [TestMethod]
        public void CorrMatrixEigenvaluesDegenerateTest()
        {
            Assert.AreEqual(0, Eigs.CorMatrixEigenvalues(new float[100], 100, 1, 20).Length);

            float[] twoObs = MakeGroupedVariables(new int[] { 100 }, 2);
            float[] eigs = Eigs.CorMatrixEigenvalues(twoObs, 100, 2, 20);
            Assert.AreEqual(1, eigs.Length);
            Assert.AreEqual(100, eigs[0], 1e-3f);

            twoObs[5] = float.NaN;
            Assert.AreEqual(0, Eigs.CorMatrixEigenvalues(twoObs, 100, 2, 20).Length);
        }

        [TestMethod]
        [DataRow(false)]
        [DataRow(true)]
        public void GalweyEffectiveTestsTest(bool surfaceDist)
        {
            // Vertices of a flat mesh move along their normals in 29 equally large, mutually uncorrelated groups.
            const int NumGroups = 29;
            const int GroupSize = 70;
            const int NumSamples = 60;
            const int NumVertices = NumGroups * GroupSize;

            float[] dist = MakeGroupedVariables(Enumerable.Repeat(GroupSize, NumGroups).ToArray(), NumSamples);

            MeshBuilder mbMean = new MeshBuilder();
            List<Vector3> meanPos = mbMean.GetSegmentForEditing<Vector3>(MeshSegmentSemantic.Position, false).Data;
            List<Vector3> meanNorm = mbMean.GetSegmentForEditing<Vector3>(MeshSegmentSemantic.Normal, false).Data;
            for (int i = 0; i < NumVertices; i++)
            {
                meanPos.Add(new Vector3(i % 50, i / 50, 1));
                meanNorm.Add(Vector3.UnitZ);
            }
            Mesh mean = mbMean.ToMesh();

            PointCloud[] samples = new PointCloud[NumSamples];
            for (int j = 0; j < NumSamples; j++)
            {
                MeshBuilder mb = new MeshBuilder();
                List<Vector3> pos = mb.GetSegmentForEditing<Vector3>(MeshSegmentSemantic.Position, false).Data;
                for (int i = 0; i < NumVertices; i++)
                    pos.Add(meanPos[i] + dist[j * NumVertices + i] * Vector3.UnitZ);
                samples[j] = mb.ToPointCloud();
            }

            float[] mat = surfaceDist ?
                HomoMeshDiff.SignedSurfaceDistanceFullMatrix(mean, samples) :
                HomoMeshDiff.SignedVertexDistanceFullMatrix(mean, samples);

            Assert.AreEqual(dist.Length, mat.Length);
            for (int i = 0; i < dist.Length; i++)
                Assert.AreEqual(dist[i], mat[i], 1e-5f);

            float[] eigs = Eigs.CorMatrixEigenvalues(mat, NumVertices, NumSamples, NumSamples - 1);
            Assert.AreEqual(NumGroups, MathUtils.GalweyEffectiveTests(eigs, eigs.Length), 0.05);
        }

        private static Bitmap RoundtripPcaTrim(Pca pca, float[] bmpSrc, int height, int width, int numPcsKeep)
        {
            Lut lut = Lut.Create(256, Lut.GreyColors);

            int numScores = pca.NumPcs;
            int dimension = pca.Dimension;

            float[] scores = new float[numScores];
            float[] pred = new float[dimension];
            double rms = 0;

            Bitmap bmp = new Bitmap(width, height);
            unsafe
            {
                BitmapData bmpData = bmp.LockBits(
                    new Rectangle(0, 0, width, height),
                    ImageLockMode.ReadWrite, PixelFormat.Format32bppRgb);

                for (int i = 0; i < height; i++)
                {
                    ReadOnlySpan<float> orig = bmpSrc.AsSpan().Slice(i * width, width);
                    pca.TryGetScores(orig, scores.AsSpan());
                    
                    for (int j = numPcsKeep; j < numScores; j++)
                        scores[j] = 0;

                    pca.TryPredict(scores, pred);

                    nint ptr = bmpData.Scan0 + i * bmpData.Stride;
                    Span<int> ptrSpan = new Span<int>((void*)ptr, bmpData.Stride);
                    for (int j = 0; j < width; j++)
                    {
                        ptrSpan[j] = lut.Sample(pred[j]).ToArgb();

                        double err = pred[j] - orig[j];
                        rms += err * err;
                    }
                }

                bmp.UnlockBits(bmpData);
            }

            rms = Math.Sqrt(rms / (width * height));
            Console.WriteLine(string.Format("rmse = {0}", rms));

            return bmp;
        }
    }
}
