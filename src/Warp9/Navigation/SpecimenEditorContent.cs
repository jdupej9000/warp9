using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.IO;
using System.Numerics;
using System.Reflection.Metadata;
using System.Text;
using System.Windows;
using Warp9.Data;
using Warp9.Model;
using Warp9.Native;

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

            IsLocked = project.FindEntryDirectDependents(entryIndex).Any();

            InitFromSpecimenTable();
        }

        public event EventHandler? RenderParametersChanged;
        public event EventHandler? RenderItemsChanged;
        public event EventHandler? LandmarkColorsChanged;
        public event PropertyChangedEventHandler? PropertyChanged;

        public bool IsLocked { get; private init; }
        public bool IsUnlocked => !IsLocked;
        public Visibility ReadOnlyTagVisibility => IsLocked ? Visibility.Visible : Visibility.Collapsed;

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

        public Color LandmarkColorNormal = Color.LimeGreen;
        public Color LandmarkColorHot = Color.Orange;

        public List<string> MeshColumns { get; set; }
        public List<string> LandmarkColumns { get; set; }
        public List<string> AttributeColumns { get; set; }
        public int MeshColumnIndex { get; set { field = value; SelectedItemUpdated(); } }
        public int LandmarkColumnIndex { get; set { field = value; SelectedItemUpdated(); } }
        public int AttributeColumnIndex { get; set { field = value; SelectedItemUpdated(); } }

        public string? MeshColumn => MeshColumnIndex == 0 ? null : MeshColumns[MeshColumnIndex];
        public string? LandmarkColumn => LandmarkColumnIndex == 0 ? null : LandmarkColumns[LandmarkColumnIndex];
        public string? AttributeColumn => AttributeColumnIndex == 0 ? null : AttributeColumns[AttributeColumnIndex];

        public List<string> LandmarkNames { get; set; } = new List<string>();
        public int SelectedLandmarkIndex { get; set { field = value; SelectedLandmarkIndexUpdated(); } } = -1;

        public List<string> LandmarkSymbols { get; init; } = [ "Cube", "Icosahedron", "Double point" ];
        public int LandmarkSymbolIndex { get; set { field = value; RenderParamsUpdated(); } } = 1;

        public long EntryIndex { get; private init; }
        public Project Project { get; private init; }
        public int SelectedSpecimenIndex { get; set { field = value; SelectedItemUpdated(); } } = 0;

        public Mesh? ActiveMesh { get; set; }
        public SearchContext? ActiveMeshSearch { get; set; }
        public PointCloud? ActiveLandmarks { get; set; }
        public Vector3 ActiveTranslation { get; set; } = Vector3.Zero;

        public int LandmarkSizeIndex { get; set { field = value; RenderParamsUpdated(); } } = 4;
        public float LandmarkSize => MathF.Pow(1.1f, LandmarkSizeIndex - 4);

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

        public uint[] GetLandmarkColors()
        {
            int numLm = LandmarkNames.Count;
            if(numLm == 0)
                return Array.Empty<uint>();

            uint colorNormal = (uint)LandmarkColorNormal.ToArgb();
            uint colorHot = (uint)LandmarkColorHot.ToArgb();

            uint[] ret = new uint[numLm];
            for (int i = 0; i < numLm; i++)
                ret[i] = colorNormal;

            if (SelectedLandmarkIndex >= 0 && SelectedLandmarkIndex < numLm)
                ret[SelectedLandmarkIndex] = colorHot;

            return ret;
        }

        public bool ReplaceActiveMesh(string referencePath)
        {
            return ReplaceReferencedItem(referencePath, MeshColumn);
        }

        public void RemoveActiveMesh()
        {
            if (MeshColumn is null)
                return;

            Table[SelectedSpecimenIndex][MeshColumn] = null;

            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Table)));
            SelectedItemUpdated();
        }

        public bool ReplaceActiveLandmarks(string referencePath)
        {
            return ReplaceReferencedItem(referencePath, LandmarkColumn);
        }

        private bool ReplaceReferencedItem(string referencePath, string? column)
        {
            if (column is null)
                return false;

            ProjectReferenceFormat fmt = ProjectReference.ExtensionToFormat(Path.GetExtension(referencePath));
            if (fmt == ProjectReferenceFormat.Invalid)
                return false;

            long referenceKey = Project.AddReferenceExternal(referencePath, fmt);
            Table[SelectedSpecimenIndex][column] = referenceKey;

            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Table)));
            SelectedItemUpdated();

            return true;
        }

        private void RenderParamsUpdated()
        {
            RenderParametersChanged?.Invoke(this, EventArgs.Empty);
        }

        private void SelectedLandmarkIndexUpdated()
        {
            LandmarkColorsChanged?.Invoke(this, EventArgs.Empty);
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
                        if (box is not null)
                            offs = -box.Value.Center;
                    }

                    landmarks = l;
                    UpdateLandmarkNames();
                }
                else
                {
                    ClearLandmarkNames();
                }
            }
            else
            {
                ClearLandmarkNames();
            }

            ActiveMesh = mesh;
            ActiveLandmarks = landmarks;
            ActiveTranslation = offs;

            if (mesh is not null)
            {
                SearchContext.TryInitTrigrid(mesh, 16, out SearchContext? search);
                ActiveMeshSearch = search;
            }
            else
            {
                ActiveMeshSearch = null;
            }

            RenderItemsChanged?.Invoke(this, EventArgs.Empty);
        }

        private void UpdateLandmarkNames()
        {
            if (LandmarkColumn is not null &&
                Table.Columns.TryGetValue(LandmarkColumn, out SpecimenTableColumn? col) &&
                col is not null)
            {
                LandmarkNames.Clear();

                if (col.Names is not null)
                {
                    LandmarkNames.AddRange(col.Names);
                }
                else if (ActiveLandmarks is not null)
                {
                    for (int i = 0; i < ActiveLandmarks.VertexCount; i++)
                        LandmarkNames.Add($"{i + 1}");
                }

                SelectedLandmarkIndex = -1;
                
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(LandmarkNames)));
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(SelectedLandmarkIndex)));
            }
            else
            {
                ClearLandmarkNames();
            }
        }

        private void ClearLandmarkNames()
        {
            LandmarkNames.Clear();      
            SelectedLandmarkIndex = -1;
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(LandmarkNames)));
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(SelectedLandmarkIndex)));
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
