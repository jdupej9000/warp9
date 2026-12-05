using System;
using System.Collections.Generic;
using System.Text;
using Warp9.Data;
using Warp9.Model;
using Warp9.Processing;
using Warp9.Utils;

namespace Warp9.Viewer
{
    public class GroupColormapMeshViewerContentBase : ColormapMeshViewerContentBase
    {
        public GroupColormapMeshViewerContentBase(Project proj, long dcaEntityKey, string name) :
            base(proj, name)
        {
            entityKey = dcaEntityKey;

            if (!proj.Entries.TryGetValue(entityKey, out ProjectEntry? entry) ||
                entry is null ||
                entry.Kind != ProjectEntryKind.MeshCorrespondence)
            {
                throw new InvalidOperationException();
            }

            long specTableKey = entry.Payload.MeshCorrExtra!.DcaConfig.SpecimenTableKey;
            if (!project.Entries.TryGetValue(specTableKey, out ProjectEntry? stEntry) ||
                stEntry is null ||
                stEntry.Kind != ProjectEntryKind.Specimens ||
                stEntry.Payload.Table is null)
            {
                throw new InvalidOperationException();
            }

            long rejectKey = entry.Payload.MeshCorrExtra.VertexRejectionRatesKey;
            if (proj.TryGetReference(rejectKey, out MatrixCollection? rejectRatesCol) &&
                rejectRatesCol is not null &&
                rejectRatesCol.TryGetMatrix(ModelConstants.VertexRejectionRatesKey, out Matrix<float>? rejectRates) &&
                rejectRates is not null)
            {
                float rejectThresh = 0.01f * entry.Payload.MeshCorrExtra.DcaConfig.RejectCountPercent;
                allowBitMask = BitMask.MakeBitMask(rejectRates.Data.AsSpan(), rejectThresh, 1);
            }

            specTableEntry = stEntry;
            dcaEntry = entry;
        }

        protected ProjectEntry dcaEntry;
        protected ProjectEntry specTableEntry;
        protected readonly long entityKey;
        protected int mappedFieldIndex = 0;
        protected bool compareForm = false;
        protected Mesh? meshMean = null;
        protected float[]? field = null;
        protected int[]? allowBitMask = null;

        protected static readonly List<string> mappedFieldsList = new List<string>
        {
            "Normalwise dispersion (A)", 
            "Tangential dispersion (A)",
            "Vertex distance (B-A)",
            "Signed vertex distance (B-A)",
            "Surface distance (B-A)", 
            "Signed surface distance (B-A)",
            "Triangle expansion (B-A)", 
            "Log10 triangle expansion (B-A)",
            "Sgn. vertex distance t-test (B-A)", 
            "Sgn. surface distance t-test (B-A)"
        };

        protected static readonly List<string> mcCorrectionsList = new List<string>()
        {
            "No correction", 
            "Bonferonni",
            "Šidák (alpha=0.05)", 
            "Holm", 
            "Benjamini-Hochberg",
            "Effective test count (Galwey + Šidák)"
        };

        public List<string> MappedFieldsList => mappedFieldsList;
        public List<string> McCorrectionsList => mcCorrectionsList;

        public int MappedFieldIndex
        {
            get { return mappedFieldIndex; }
            set { mappedFieldIndex = value; UpdateMappedField(true); OnPropertyChanged("MappedFieldIndex"); OnPropertyChanged("McCorrectionEnabled"); }
        }

        public bool ModelsForm
        {
            get { return compareForm; }
            set { compareForm = value; UpdateGroups(true, true); OnPropertyChanged("ModelsForm"); }
        }

        public int McCorrectionIndex
        {
            get { return mcCorrectionIndex; }
            set { mcCorrectionIndex = value; UpdateMappedField(true); OnPropertyChanged("McCorrectionIndex"); }
        }

        public bool McCorrectionEnabled
        {
            get { return MappedFieldIndex == 8 || MappedFieldIndex == 9; }
        }

        protected Mesh? GetVisibleMesh()
        {
            if (!dcaEntry.Payload.Table!.Columns.TryGetValue(ModelConstants.CorrespondencePclColumnName, out SpecimenTableColumn? col) ||
                col is not SpecimenTableColumn<ProjectReferenceLink> pclCol)
                throw new InvalidOperationException();

            PointCloud? meanPcl = MeshBlend.Mean(ModelUtils.LoadSpecimenTableRefs<PointCloud>(project, pclCol));
            if (meanPcl is null)
                return null;

            if (!project.TryGetReference(dcaEntry.Payload.MeshCorrExtra!.BaseMeshCorrKey, out Mesh? baseMesh) || baseMesh is null)
                throw new InvalidOperationException();

            return MeshNormals.MakeNormals(Mesh.FromPointCloud(meanPcl, baseMesh));
        }

        public virtual void UpdateGroups(bool a, bool b)
        {
        }
    }
}
