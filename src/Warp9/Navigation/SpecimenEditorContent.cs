using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Numerics;
using System.Reflection.Metadata;
using System.Text;
using Warp9.Data;
using Warp9.Model;

namespace Warp9.Navigation
{
    public class SpecimenEditorContent : INotifyPropertyChanged
    {
        public SpecimenEditorContent(long entryIndex, Project project)
        {
            if (entryIndex < 0)
                throw new ArgumentException(nameof(entryIndex));

            EntryIndex = entryIndex;
            Project = project;

            InitFromSpecimenTable();
        }

        public event EventHandler? RenderParametersChanged;
        public event EventHandler? RenderItemsChanged;
        public event PropertyChangedEventHandler? PropertyChanged;

        public bool RenderWireframe 
        { 
            get; 
            set { field = value; RenderParamsUpdated(); } 
        } = false;

        public bool RenderFill
        {
            get;
            set { field = value; RenderParamsUpdated(); }
        } = true;

        public bool RenderSmoothNormals
        {
            get;
            set { field = value; RenderParamsUpdated(); }
        } = true;

        public bool RenderDiffuse
        {
            get;
            set { field = value; RenderParamsUpdated(); }
        } = true;

        public bool RenderGrid
        {
            get;
            set { field = value; RenderParamsUpdated(); }
        } = true;

        public List<string> MeshColumns { get; set; }
        public List<string> LandmarkColumns { get; set; }
        public List<string> AttributeColumns { get; set; }
        public int MeshColumnIndex { get; set { field = value; SelectedItemUpdated(); } }
        public int LandmarkColumnIndex { get; set { field = value; SelectedItemUpdated(); } }
        public int AttributeColumnIndex { get; set { field = value; SelectedItemUpdated(); } }

        public string? MeshColumn => MeshColumnIndex == 0 ? null : MeshColumns[MeshColumnIndex];
        public string? LandmarkColumn => LandmarkColumnIndex == 0 ? null : LandmarkColumns[LandmarkColumnIndex];
        public string? AttributeColumn => AttributeColumnIndex == 0 ? null : AttributeColumns[AttributeColumnIndex];


        public long EntryIndex { get; private init; }
        public Project Project { get; private init; }
        public int SelectedSpecimenIndex { get; set { field = value; SelectedItemUpdated(); } } = 0;

        public Mesh? ActiveMesh { get; set; }
        public PointCloud? ActiveLandmarks { get; set; }
        public Vector3 ActiveTranslation { get; set; } = Vector3.Zero;

        public SpecimenTable Table
        {
            get
            {
                if (!Project.Entries.TryGetValue(EntryIndex, out ProjectEntry? entry))
                    throw new InvalidOperationException();

                return entry.Payload.Table ?? throw new InvalidOperationException();
            }
        }

        public void UpdateAll()
        {
            RenderParamsUpdated();
            UpdateUiElems();
        }

        private void RenderParamsUpdated()
        {
            RenderParametersChanged?.Invoke(this, EventArgs.Empty);
        }

        private void SelectedItemUpdated()
        {
            Mesh? mesh = null;
            PointCloud? landmarks = null;
            Vector3 offs = Vector3.Zero;
            bool gotMesh = false;

            int idx = SelectedSpecimenIndex;
            if (idx != -1)
            {
                SpecimenTableRow row = Table[idx];

                string? meshColumn = MeshColumn;
                if (meshColumn is not null &&
                    row[meshColumn] is long meshLnk &&
                    Project.TryGetReference(meshLnk, out Mesh? m) &&
                    m is not null)
                {
                    Aabb? box = MeshUtils.FindBoundingBox(m, MeshSegmentSemantic.Position);
                    if (box is not null)
                        offs = -box.Value.Center;

                    gotMesh = true;
                    mesh = m;
                }

                string? lmsColumn = LandmarkColumn;
                if (lmsColumn is not null &&
                    row[lmsColumn] is long lmsLnk &&
                    Project.TryGetReference(lmsLnk, out PointCloud? l) &&
                    l is not null)
                {
                    if (!gotMesh)
                    {
                        Aabb? box = MeshUtils.FindBoundingBox(l, MeshSegmentSemantic.Position);
                        if(box is not null)
                            offs = -box.Value.Center;
                    }

                    landmarks = l;
                }                
            }

            ActiveMesh = mesh;
            ActiveLandmarks = landmarks;
            ActiveTranslation = offs;

            RenderItemsChanged?.Invoke(this, EventArgs.Empty);
        }

        private void UpdateUiElems()
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(null));
        }

        private void InitFromSpecimenTable()
        {
            MeshColumns = EnumerateColumnsAndEmpty(SpecimenTableColumnType.Mesh);
            LandmarkColumns = EnumerateColumnsAndEmpty(SpecimenTableColumnType.PointCloud);
            AttributeColumns = EnumerateColumnsAndEmpty(SpecimenTableColumnType.Matrix);

            MeshColumnIndex = MeshColumns.Count > 1 ? 1 : 0;
            LandmarkColumnIndex = LandmarkColumns.Count > 1 ? 1 : 0;
            AttributeColumnIndex = AttributeColumns.Count > 1 ? 1 : 0;
        }

        private List<string> EnumerateColumnsAndEmpty(SpecimenTableColumnType ct)
        {
            List<string> ret = new List<string>();
            ret.Add("(nothing)");
            ret.AddRange(Table.Columns
                .Where((t) => t.Value.ColumnType == ct)
                .Select((t) => t.Key));
            return ret;
        }
    }
}
