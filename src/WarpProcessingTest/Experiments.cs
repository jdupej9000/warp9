using System;
using System.Collections.Generic;
using System.Data.Common;
using System.Drawing;
using System.Numerics;
using System.Security.Policy;
using System.Text;
using Warp9.Data;
using Warp9.Model;
using Warp9.Native;
using Warp9.Processing;

namespace Warp9.Test
{
    /*
    [TestClass]    
    public class Experiments
    {
        Warp9ProjectArchive archive;
        Project project;

        const long SpecimenTableKey = 21;
        const string LandmarkColumnName = "Landmarks";
        const string ModelColumnName = "Model";

        Mesh regMesh0, regMesh1;
        
        [TestInitialize]
        public void Setup()
        {
            string facesFile = ProcessingTestUtils.GetExternalDependency("faces.w9");

            archive = new Warp9ProjectArchive(facesFile, false);
            project = Project.Load(archive);

            (regMesh0, _, regMesh1, _) = LoadAlignMeshes(0, 2);

            TestUtils.Render($"Experiments\\TestCpd_orig.png",
              Matrix4x4.CreateScale(2.0f) * Matrix4x4.CreateTranslation(-1.5f, -3.0f, -3.0f),
              new Size(1536, 1536),
              new TestRenderItem(TriStyle.MeshWire, regMesh0, wireCol: Color.Green),
              new TestRenderItem(TriStyle.MeshFilled, regMesh1, wireCol: Color.White));
        }

        [TestCleanup]
        public void Teardown()
        {
            project.Dispose();
            archive.Dispose();
        }

        [TestMethod]
        [DataRow(1, 1, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(2, 1, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(4, 1, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(8, 1, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(1, 2, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(2, 2, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(4, 2, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(8, 2, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(1, 4, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(2, 4, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(4, 4, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(8, 4, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(1, 8, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(2, 8, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(4, 8, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(8, 8, CpdInitMethod.CPD_INIT_EIGENVECTORS)]
        [DataRow(1, 1, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(2, 1, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(4, 1, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(8, 1, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(1, 2, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(2, 2, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(4, 2, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(8, 2, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(1, 4, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(2, 4, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(4, 4, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(8, 4, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(1, 8, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(2, 8, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(4, 8, CpdInitMethod.CPD_INIT_CLUSTERED)]
        [DataRow(8, 8, CpdInitMethod.CPD_INIT_CLUSTERED)]
        public void TestCpd(float beta, float lambda, CpdInitMethod initmeth)
        {
            CpdConfiguration cfg = new CpdConfiguration()
            {
                Beta = beta,
                Lambda = lambda,
                InitMethod = initmeth
            };

            WarpCoreStatus stat = CpdContext.TryInitNonrigidCpd(out CpdContext? ctx, regMesh1, cfg);
            Assert.AreEqual(WarpCoreStatus.WCORE_OK, stat);
            Assert.IsNotNull(ctx);

            WarpCoreStatus regStat = ctx.Register(regMesh0, out PointCloud? bentPcl1, out CpdResult result);
            //Assert.AreEqual(WarpCoreStatus.WCORE_OK, regStat);
            Console.WriteLine(result.ToString());

            Mesh bentMesh1 = Mesh.FromPointCloud(bentPcl1, regMesh1);

            TestUtils.Render($"Experiments\\TestCpd_{beta}_{lambda}_{initmeth}.png",
                Matrix4x4.CreateScale(2.0f) * Matrix4x4.CreateTranslation(-1.5f, -3.0f, -3.0f),
                new Size(1536, 1536),
                new TestRenderItem(TriStyle.MeshWire, regMesh0, wireCol: Color.Green),
                new TestRenderItem(TriStyle.MeshFilled, bentMesh1, wireCol: Color.White));
        }

        public (Mesh, PointCloud, Mesh, PointCloud) LoadAlignMeshes(int idx0, int idx1)
        {
            SpecimenTableColumn<ProjectReferenceLink>? columnLms = ModelUtils.TryGetSpecimenTableColumn<ProjectReferenceLink>(
                project, SpecimenTableKey, LandmarkColumnName);
            IReadOnlyList<ProjectReferenceLink> colLinks = columnLms.GetData<ProjectReferenceLink>();

            if (!project.TryGetReference(colLinks[idx0].ReferenceIndex, out PointCloud lms0))
                throw new InvalidOperationException();

            if (!project.TryGetReference(colLinks[idx1].ReferenceIndex, out PointCloud lms1))
                throw new InvalidOperationException();

            PointCloud[] lms = new PointCloud[2] { lms0, lms1 };
            Gpa gpa = Gpa.Fit(lms, null);

            SpecimenTableColumn<ProjectReferenceLink>? columnMesh = ModelUtils.TryGetSpecimenTableColumn<ProjectReferenceLink>(
                project, SpecimenTableKey, ModelColumnName);
            IReadOnlyList<ProjectReferenceLink> colLinksMesh = columnMesh.GetData<ProjectReferenceLink>();

            if (!project.TryGetReference(colLinksMesh[idx0].ReferenceIndex, out Mesh model0))
                throw new InvalidOperationException();

            if (!project.TryGetReference(colLinksMesh[idx1].ReferenceIndex, out Mesh model1))
                throw new InvalidOperationException();

            PointCloud pcl0 = RigidTransform.TransformPosition(model0, gpa.GetTransform(0));
            model0 = Mesh.FromPointCloud(pcl0, model0);

            PointCloud pcl1 = RigidTransform.TransformPosition(model1, gpa.GetTransform(1));
            model1 = Mesh.FromPointCloud(pcl1, model1);

            return (model0, lms0, model1, lms1);
        }
    }*/
}
