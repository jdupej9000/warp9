using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Text;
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

        public event EventHandler RenderParametersChanged;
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
        public int MeshColumnIndex { get; set; }
        public int LandmarkColumnIndex { get; set; }
        public int AttributeColumnIndex { get; set; }


        public long EntryIndex { get; private init; }
        public Project Project { get; private init; }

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

        private void UpdateUiElems()
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(null));
        }

        private void InitFromSpecimenTable()
        {
            MeshColumns = EnumerateColumnsAndEmpty(SpecimenTableColumnType.Mesh);
            LandmarkColumns = EnumerateColumnsAndEmpty(SpecimenTableColumnType.PointCloud);
            AttributeColumns = EnumerateColumnsAndEmpty(SpecimenTableColumnType.Matrix);

            MeshColumnIndex = MeshColumns.Count > 1 ? 2 : 1;
            LandmarkColumnIndex = LandmarkColumns.Count > 1 ? 2 : 1;
            AttributeColumnIndex = AttributeColumns.Count > 1 ? 2 : 1;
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
