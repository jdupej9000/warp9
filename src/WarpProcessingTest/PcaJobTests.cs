using System;
using System.Collections.Generic;
using System.Numerics;
using Warp9.Data;
using Warp9.Jobs;
using Warp9.Model;
using Warp9.Native;
using Warp9.Processing;

namespace Warp9.Test
{
    [TestClass]
    public class PcaJobTests
    {
        private static PointCloud MakeRandomPcl(Random rnd, int numVertices)
        {
            Vector3[] pos = new Vector3[numVertices];
            for (int i = 0; i < numVertices; i++)
                pos[i] = new Vector3(rnd.NextSingle(), rnd.NextSingle(), rnd.NextSingle());

            return TestUtils.MakePcl(pos);
        }

        private static long AddCorrespondence(Project proj, List<PointCloud> pcls)
        {
            SpecimenTable table = new SpecimenTable();
            SpecimenTableColumn<ProjectReferenceLink> col = table.AddColumn<ProjectReferenceLink>(
                ModelConstants.CorrespondencePclColumnName, SpecimenTableColumnType.PointCloud);

            foreach (PointCloud pcl in pcls)
                col.Add(new ProjectReferenceLink(proj.AddReferenceDirect(ProjectReferenceFormat.W9Pcl, pcl)));

            ProjectEntry entry = proj.AddNewEntry(ProjectEntryKind.MeshCorrespondence);
            entry.Payload.Table = table;
            entry.Payload.MeshCorrExtra = new MeshCorrespondenceExtraInfo() { DcaConfig = new DcaConfiguration() };
            return entry.Id;
        }

        [TestMethod]
        public void DcaPcaScoresMatchSerialTest()
        {
            // Specimens are transformed in parallel. There must be enough of them, and each must take
            // long enough to transform, for the worker threads to overlap.
            const int NumSpecimens = 200;
            const int NumVertices = 1000;

            Random rnd = new Random(1234);
            List<PointCloud> pcls = new List<PointCloud>();
            for (int i = 0; i < NumSpecimens; i++)
                pcls.Add(MakeRandomPcl(rnd, NumVertices));

            Project proj = Project.CreateEmpty();
            PcaConfiguration cfg = new PcaConfiguration()
            {
                ParentEntityKey = AddCorrespondence(proj, pcls),
                RejectionMode = PcaRejectionMode.None,
                ResultEntityName = "pca"
            };

            Job job = Job.Create(PcaJob.CreateDcaPca(cfg, proj), new ProjectJobContext(proj));
            JobEngine.RunImmediately(job);
            Assert.AreEqual(0, job.NumItemsFailed);

            ProjectEntry? pcaEntry = null;
            foreach (ProjectEntry entry in proj.Entries.Values)
            {
                if (entry.Kind == ProjectEntryKind.MeshPca)
                    pcaEntry = entry;
            }

            Assert.IsNotNull(pcaEntry);
            Assert.IsTrue(proj.TryGetReference(pcaEntry.Payload.PcaExtra!.DataKey, out MatrixCollection? mc));
            Assert.IsTrue(mc!.TryGetMatrix(Pca.KeyScores, out Matrix<float>? saved));
            Assert.AreEqual(NumSpecimens, saved!.Rows);

            // Transform the same specimens one by one using the saved PCA and expect the very same scores.
            Pca? pca = Pca.FromMatrixCollection(mc);
            Assert.IsNotNull(pca);

            // One score is written for each source specimen, regardless of NumPcs in a restored PCA.
            float[] want = new float[pca.NumSourceData];
            List<int> mismatched = new List<int>();
            for (int i = 0; i < NumSpecimens; i++)
            {
                Assert.IsTrue(pca.TryGetScores(pcls[i], want.AsSpan()));

                for (int j = 0; j < saved.Columns; j++)
                {
                    if (saved[i, j] != want[j])
                    {
                        mismatched.Add(i);
                        break;
                    }
                }
            }

            Assert.AreEqual(0, mismatched.Count, $"Specimens with wrong scores: {string.Join(", ", mismatched)}");
        }
    }
}
