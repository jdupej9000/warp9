using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Linq;
using System.Numerics;
using System.Text;
using System.Threading.Tasks;
using Warp9.Viewer;

namespace Warp9.Utils
{
    public class GalleryRenderSettings : INotifyPropertyChanged
    {
        // Render settings
        public string Directory { get; set { field = value; PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Directory))); } } = string.Empty;
        public int FormatIndex { get; set; } = 0;
        public IEnumerable<string> FormatList => Formats;
        public int BackgroundIndex { get; set; } = 0;
        public IEnumerable<string> BackgroundList => BackgroundColors.Select((t) => t.Item1);
        public Color BackgroundColor => BackgroundColors[BackgroundIndex].Item2;
        public int AdapterIndex { get; set; } = 0;
        public IEnumerable<string> AdapterList => HeadlessRenderer.EnumAdapters().Values;
        public bool OverwriteExistingFiles { get; set; } = true;
        public bool Autocrop { get; set; } = false;


        // Mods
        public bool ModResolution { get; set; } = false;
        public int ModResolutionWidth { get; set; } = 4096;
        public int ModResolutionHeight { get; set;} = 4096;
        public bool ModResolutionAspect { get; set; } = false;

       

        public bool ModView { get; set; } = false;
        public int ModViewIndex { get; set; } = 0;
        public Matrix4x4? ModViewMatrixActual { get; set; } = null;
        public List<string> ModViewList { get; set; } = new List<string>();

        public bool ModDisableGrid { get; set; } = true;


        static List<(string, Color)> BackgroundColors = new List<(string, Color)>
        {
            ("Transparent", Color.Transparent),
            ("White", Color.White),
            ("Black", Color.Black)
        };

        static List<string> Formats = new List<string>()
        {
            "PNG"
        };

        public event PropertyChangedEventHandler? PropertyChanged;
    }
}
