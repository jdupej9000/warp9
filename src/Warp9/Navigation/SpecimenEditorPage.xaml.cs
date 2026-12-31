using Microsoft.Win32;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Numerics;
using System.Reflection.Metadata;
using System.Text;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Data;
using System.Windows.Documents;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Navigation;
using System.Windows.Shapes;
using System.Xml.Linq;
using Warp9.Controls;
using Warp9.Data;
using Warp9.Forms;
using Warp9.IO;
using Warp9.Model;
using Warp9.ProjectExplorer;
using Warp9.Viewer;

namespace Warp9.Navigation
{
    /// <summary>
    /// Interaction logic for SpecimenEditorPage.xaml
    /// </summary>
    public partial class SpecimenEditorPage : Page, IWarp9View
    {
        public SpecimenEditorPage(Window owner)
        {
            InitializeComponent();
            this.owner = owner;

            using FileStream fontStream = new FileStream(
                System.IO.Path.Combine("Assets", "segoe-ui-minimal.fnt"),
                FileMode.Open, FileAccess.Read);

            font = FontDefinition.FromStream(fontStream, "Assets");
            itemHud = new RenderItemHud(font);

            ICameraControl ctl = Options.Instance.CameraControlIndex switch
            {
                0 => new EulerCameraControl(),
                1 => new ArcBallCameraControl(),
                2 => new PlaneCameraControl(),
                _ => new EulerCameraControl()
            };

            SetCameraControl(ctl);

            landmarkSymbols = new Mesh[]
            {
                MeshUtils.MakeCubeIndexed(1),
                MeshUtils.MakeIcosahedron(1),
                MeshUtils.MakeDoublePoint(12,2,0.5f)
            };

        }

        Window owner;
        Warp9ViewModel? viewModel;
        WpfInteropRenderer? renderer = null;
        RenderItemGrid? itemGrid = null;
        RenderItemMesh? itemMesh = null;
        RenderItemInstancedMesh? itemLms = null;
        RenderItemHud itemHud;
        FontDefinition font;
        ICameraControl cameraControl;
        ViewProjConst vpc = new ViewProjConst();
        CameraLightConst clp = new CameraLightConst();
        TimeSpan lastRender = TimeSpan.Zero;
        Vector2 viewportSize = Vector2.One;
        Vector3 sceneCenter = Vector3.Zero;
        DateTime lastHudUpdate = DateTime.MinValue;
        long lastFrameCount = 0;
        long entryIndex = -1;

        bool mustMakeTarget = false;
        int viewDirty = 1;

        readonly static float FovY = MathF.PI / 3;
        readonly static System.Drawing.Color hudColor = System.Drawing.Color.SlateGray;
        readonly static float hudSize = 14.0f;

        SpecimenEditorContent? content;
        RenderStatusLevel InfoLevel { get; set; } = RenderStatusLevel.Auto;

        Mesh[] landmarkSymbols;

        SpecimenTable Table
        {
            get
            {
                if (entryIndex < 0 ||
                    viewModel is null ||
                    !viewModel.Project.Entries.TryGetValue(entryIndex, out ProjectEntry? entry))
                    throw new InvalidOperationException();

                return entry.Payload.Table ?? throw new InvalidOperationException();
            }
        }
              

        public void SetCameraControl(ICameraControl cctl)
        {
            if (cameraControl is not null)
            {
                cameraControl.UpdateView -= CameraControl_UpdateView;
                cameraControl.Get(out Matrix4x4 mat);
                cctl.Set(mat);
            }

            cameraControl = cctl;
            cameraControl.ResizeViewport(new Vector2((float)Width, (float)Height));
            cameraControl.UpdateView += CameraControl_UpdateView;
        }

        public void AttachViewModel(Warp9ViewModel vm)
        {
            viewModel = vm;
            Themes.ThemesController.ThemeChanged += ThemesController_ThemeChanged;
        }

        public void DetachViewModel()
        {
            viewModel = null;
            Themes.ThemesController.ThemeChanged -= ThemesController_ThemeChanged;
        }

        private void ThemesController_ThemeChanged(object? sender, EventArgs e)
        {
            if (renderer is not null)
                renderer.CanvasColor = Themes.ThemesController.GetColor("Brush.Background");
        }

        public void ShowEntry(long idx)
        {
            content = new SpecimenEditorContent(idx, viewModel?.Project ?? throw new InvalidOperationException());
            content.RenderParametersChanged += Content_RenderParametersChanged;
            content.RenderItemsChanged += Content_RenderItemsChanged;
            content.LandmarkColorsChanged += Content_LandmarkColorsChanged;
            DataContext = content;
            content.UpdateAll();

            dataMain.Columns.Clear();

            entryIndex = idx;
            SpecimenTable table = Table;

            PopulateColumnsTable();
            PopulateSpecimenTable();
        }

        private void Content_LandmarkColorsChanged(object? sender, EventArgs e)
        {
            if (content is null || itemLms is null)
                return;

            uint[] colors = content.GetLandmarkColors();
            itemLms.UpdateInstanceData(new BufferSegment<uint>(colors), MeshSegmentSemantic.Color);
            InteropImage.RequestRender();
        }

        private void Content_RenderItemsChanged(object? sender, EventArgs e)
        {
            if (content is not null)
            {
                Matrix4x4 modelMat = Matrix4x4.CreateTranslation(content.ActiveTranslation);

                if (itemMesh is not null)
                {
                    itemMesh.ModelMatrix = modelMat;
                    itemMesh.Mesh = content.ActiveMesh;
                }

                if (itemLms is not null)
                {
                    itemLms.BaseModelMatrix = modelMat;
                    itemLms.Instances = content.ActiveLandmarks;
                }
            }
            else
            {
                itemMesh?.Mesh = null;
                itemLms?.Instances = null;
            }

            InteropImage.RequestRender();
        }

        private void Content_RenderParametersChanged(object? sender, EventArgs e)
        {
            if (content is null) return;

            if (itemLms is not null)
            {
                itemLms.InstanceScale = content.LandmarkSize;
                itemLms.Mesh = landmarkSymbols[content.LandmarkSymbolIndex];
            }

            if (itemMesh is not null)
            {
                itemMesh.RenderFace = content.RenderFill;
                itemMesh.RenderWireframe = content.RenderWireframe;

                MeshRenderStyle style = MeshRenderStyle.ColorFlat;
                if (content.RenderSmoothNormals) style |= MeshRenderStyle.EstimateNormals;
                if (content.RenderDiffuse) style |= MeshRenderStyle.DiffuseLighting;
                itemMesh.Style = style;
            }

            if (itemGrid is not null)
            {
                itemGrid.Visible = content.RenderGrid;    
            }

            InteropImage.RequestRender();
        }

        private void PopulateColumnsTable()
        {
            lvCols.ItemsSource = Table.Columns;
        }

        private void PopulateSpecimenTable()
        {
            if(content is null) return;

            dataMain.ItemsSource = content.Table;

            DataGridTextColumn colId = new DataGridTextColumn
            {
                Header = new SpecimenTableColumnInfo("ID", ""),
                Binding = new Binding("[!index]"),
                CanUserReorder = false,
                IsReadOnly = true
            };
            dataMain.Columns.Add(colId);

            foreach (var kvp in Table.Columns)
            {
                switch (kvp.Value.ColumnType)
                {
                    case SpecimenTableColumnType.Integer:
                    case SpecimenTableColumnType.Real:
                    case SpecimenTableColumnType.String:
                        {
                            DataGridTextColumn col = new DataGridTextColumn
                            {
                                Header = new SpecimenTableColumnInfo(kvp.Key, kvp.Value.ColumnType.ToString()),
                                Binding = new Binding("[" + kvp.Key + "]")
                            };
                            dataMain.Columns.Add(col);
                        }
                        break;

                    case SpecimenTableColumnType.Factor:
                        {
                            DataGridComboBoxColumn col = new DataGridComboBoxColumn
                            {
                                Header = new SpecimenTableColumnInfo(kvp.Key, kvp.Value.ColumnType.ToString()),
                                SelectedItemBinding = new Binding("[" + kvp.Key + "]"),
                                ItemsSource = kvp.Value.Names
                            };
                            dataMain.Columns.Add(col);
                        }
                        break;

                    case SpecimenTableColumnType.Boolean:
                        {
                            DataGridCheckBoxColumn col = new DataGridCheckBoxColumn
                            {
                                Header = new SpecimenTableColumnInfo(kvp.Key, kvp.Value.ColumnType.ToString()),
                                Binding = new Binding("[" + kvp.Key + "]")
                            };
                            dataMain.Columns.Add(col);
                        }
                        break;
                    case SpecimenTableColumnType.Image:
                    case SpecimenTableColumnType.Mesh:
                    case SpecimenTableColumnType.PointCloud:
                    case SpecimenTableColumnType.Matrix:
                        {
                            DataGridTextColumn col = new DataGridTextColumn
                            {
                                Header = new SpecimenTableColumnInfo(kvp.Key, kvp.Value.ColumnType.ToString()),
                                Binding = new Binding("[" + kvp.Key + "]"),
                                IsReadOnly = true
                            };
                            dataMain.Columns.Add(col);
                        }
                        break;
                    default:
                        throw new NotSupportedException();
                }
            }
        }

        private void btnSpecAdd_Click(object sender, RoutedEventArgs e)
        {
            SpecimenTable table = Table;
            table.Add(new SpecimenTableRow(table, table.Columns.Count));
        }

        private void btnSpecDelete_Click(object sender, RoutedEventArgs e)
        {
            int selected = dataMain.SelectedIndex;
            if (selected != -1)
                Table.RemoveAt(selected);
        }

        private void btnSpecExport_Click(object sender, RoutedEventArgs e)
        {

        }

        private void btnColAdd_Click(object sender, RoutedEventArgs e)
        {
        }

        private void btnColDelete_Click(object sender, RoutedEventArgs e)
        {
        }

        private void CameraControl_UpdateView(object? sender, CameraInfo e)
        {
            //content?.ViewChanged(e);
            Interlocked.Exchange(ref viewDirty, 1);
        }

        private void Grid_Loaded(object sender, RoutedEventArgs e)
        {
            EnsureRenderer();

            CompositionTarget.Rendering += CompositionTarget_Rendering;
            mustMakeTarget = true;
            InteropImage.RequestRender();

            content?.UpdateAll();
        }

        private void Grid_SizeChanged(object sender, SizeChangedEventArgs e)
        {
            // actual pixel size accounting for scaling
            Size size = WpfSizeToPixels(ImageGrid);
            InteropImage.SetPixelSize((int)size.Width, (int)size.Height);
            viewportSize = new Vector2((float)size.Width, (float)size.Height);

            // do not compensate for scaling
            cameraControl?.ResizeViewport(new Vector2((float)ImageGrid.ActualWidth, (float)ImageGrid.ActualHeight));
        }

        private void Page_Unloaded(object sender, RoutedEventArgs e)
        {
            CompositionTarget.Rendering -= CompositionTarget_Rendering;
        }

        void CompositionTarget_Rendering(object? sender, EventArgs e)
        {
            RenderingEventArgs args = (RenderingEventArgs)e;

            // It's possible for Rendering to call back twice in the same frame 
            // so only render when we haven't already rendered in this frame.
            // Also, limit to 60 fps
            if (Interlocked.Exchange(ref viewDirty, 0) != 0 ||
                (args.RenderingTime - lastRender).TotalSeconds >= 1.0)
            {
                InteropImage.RequestRender();
                lastRender = args.RenderingTime;
            }
        }

        void OnRender(IntPtr resourcePtr, bool isNewSurface)
        {
            if (renderer is null)
                throw new InvalidOperationException();

            if (isNewSurface || mustMakeTarget)
            {
                // a new surface has been created (e.g. after a resize)
                renderer.EnsureSharedBackBuffer(resourcePtr, WpfSizeToPixels(ImageGrid));
                mustMakeTarget = false;
            }

            cameraControl.Get(out Matrix4x4 viewMat);
            UpdateConstant(viewMat, viewportSize);
            RenderStats stats = renderer.Present();

            DateTime now = DateTime.Now;
            if ((now - lastHudUpdate).TotalSeconds > 1)
            {
                RenderStatusLevel infoLevel = (RenderStatusLevel)Options.Instance.ViewerInfoLevel;

                long curFrameCount = renderer.FrameIdx;
                string statusText = "";

                if (infoLevel != RenderStatusLevel.None)
                {
                    double fps = (curFrameCount - lastFrameCount) / (now - lastHudUpdate).TotalSeconds;
                    statusText = string.Format("{0}\n{1:F1}fps ({2:F1}ms frame)",
                       renderer.DeviceName,
                       fps,
                       renderer.LastFrameTime.TotalMilliseconds);
                }

                if (infoLevel == RenderStatusLevel.Detailed)
                {
                    statusText += "\n" + stats.ToString() + "\n" + renderer.DeviceInfo;
                }

                itemHud.SetSubText(0, statusText,
                    hudSize, hudColor,
                    new System.Drawing.RectangleF(0, 0, 500, 100),
                    false, Utils.TextRenderFlags.AlignLeft);

                lastHudUpdate = now;
                lastFrameCount = curFrameCount;
            }
        }

        private void EnsureRenderer()
        {
            if (renderer is null)
            {
                if (!WpfInteropRenderer.TryCreate(0, out renderer) || renderer is null)
                    throw new InvalidOperationException();

                renderer.CanvasColor = Themes.ThemesController.GetColor("Brush.Background");             

                renderer.Fussy = false;
                renderer.Shaders.AddShaders(StockShaders.AllShaders);

                cameraControl.Get(out Matrix4x4 viewMat);
                UpdateConstant(viewMat, viewportSize);

                itemGrid = new RenderItemGrid();
                renderer.AddRenderItem(itemGrid);

                itemLms = new RenderItemInstancedMesh
                {
                    Mesh = landmarkSymbols[1],
                    Style = MeshRenderStyle.ColorArray | MeshRenderStyle.EstimateNormals | MeshRenderStyle.DiffuseLighting,
                    FillColor = System.Drawing.Color.Lime,
                    UseInstanceColor = true
                };
                renderer.AddRenderItem(itemLms);

                itemMesh = new RenderItemMesh
                {
                    FillColor = System.Drawing.Color.White,
                    Style = MeshRenderStyle.ColorFlat | MeshRenderStyle.DiffuseLighting | MeshRenderStyle.EstimateNormals,
                    RenderFace = true,
                    RenderDepth = true,
                    RenderBlend = BlendMode.NoBlend,
                    RenderCull = false
                };
                renderer.AddRenderItem(itemMesh);

                itemHud.SetSubText(0, "HUD", 12, hudColor, new System.Drawing.RectangleF(0, 0, 100, 100));
                itemHud.Order = 1000;
                renderer.AddRenderItem(itemHud);

                InteropImage.WindowOwner = (new System.Windows.Interop.WindowInteropHelper(owner)).Handle;
                InteropImage.IsFrontBufferAvailableChanged += InteropImage_IsFrontBufferAvailableChanged;
                InteropImage.OnRender += OnRender;
            }
        }

        private void UpdateConstant(Matrix4x4 view, Vector2 viewport)
        {
            if (renderer is null)
                return;

            Matrix4x4.Invert(view, out Matrix4x4 viewInv);
            Vector3 camera = viewInv.Translation;
            float aspect = viewport.X / viewport.Y;

            ModelConst mc = new ModelConst
            {
                model = Matrix4x4.Identity
            };
            renderer.SetConstant(StockShaders.Name_ModelConst, mc);

            ViewProjConst vpc = new ViewProjConst
            {
                viewProj = Matrix4x4.Transpose(view *
                   Matrix4x4.CreatePerspectiveFieldOfViewLeftHanded(FovY, aspect, 0.01f, 1000.0f)),

                camera = new Vector4(camera, 1)
            };
            renderer.SetConstant(StockShaders.Name_ViewProjConst, vpc);

            CameraLightConst clp = new CameraLightConst
            {
                cameraPos = camera,
                lightPos = camera
            };
            renderer.SetConstant(StockShaders.Name_CameraLightConst, clp);

            PshConst pc = new PshConst
            {
                color = new Vector4(0, 1, 0, 1),
                ambStrength = 0.2f,
                flags = 0
            };
            renderer.SetConstant(StockShaders.Name_PshConst, pc);
        }


        /// <summary>
        /// Converts a point relative to the top left corner of ImageGrid, in WPF units (not pixels),
        /// to a world space ray. The direction is normalized.
        /// </summary>
        private (Vector3 origin, Vector3 direction) ScreenToRay(Vector2 pt)
        {
            cameraControl.Get(out Matrix4x4 view);
            Matrix4x4.Invert(view, out Matrix4x4 viewInv);

            // field of view and aspect must match the projection in UpdateConstant
            float tanHalfFov = MathF.Tan(FovY / 2);
            float aspect = viewportSize.X / viewportSize.Y;
            float x = 2.0f * pt.X / (float)ImageGrid.ActualWidth - 1.0f;
            float y = 1.0f - 2.0f * pt.Y / (float)ImageGrid.ActualHeight;

            // the view space is left-handed, the camera looks along +Z
            Vector3 dir = new Vector3(x * aspect * tanHalfFov, y * tanHalfFov, 1.0f);
            return (viewInv.Translation, Vector3.Normalize(Vector3.TransformNormal(dir, viewInv)));
        }

        private void InteropImage_IsFrontBufferAvailableChanged(object sender, DependencyPropertyChangedEventArgs e)
        {
            if ((bool)e.NewValue == false)
            {
                // force recreation of lost frontbuffer
                Size size = WpfSizeToPixels(ImageGrid);
                InteropImage.SetPixelSize((int)size.Width + 1, (int)size.Height + 1);
                InteropImage.SetPixelSize((int)size.Width, (int)size.Height);
                InteropImage.RequestRender();
            }
        }

        private static Size WpfSizeToPixels(FrameworkElement element)
        {
            var source = PresentationSource.FromVisual(element);
            System.Windows.Media.Matrix transformToDevice = source.CompositionTarget.TransformToDevice;

            return (Size)transformToDevice.Transform(new System.Windows.Vector(element.ActualWidth, element.ActualHeight));
        }


        private void InteropImage_MouseDown(object sender, MouseButtonEventArgs e)
        {
            Point pos = e.GetPosition(this);
            if (e.ChangedButton != MouseButton.Right) return;

            bool shiftPressed = (Keyboard.Modifiers & ModifierKeys.Shift) == ModifierKeys.Shift;

            cameraControl?.Grab(new Vector2((float)pos.X, (float)pos.Y), shiftPressed);
        }

        private void InteropImage_MouseUp(object sender, MouseButtonEventArgs e)
        {
            Point pos = e.GetPosition(this);
            if (e.ChangedButton != MouseButton.Right) return;

            cameraControl?.Release(new Vector2((float)pos.X, (float)pos.Y));
        }

        private void InteropImage_MouseMove(object sender, MouseEventArgs e)
        {
            Point pos = e.GetPosition(this);
            if (!e.RightButton.HasFlag(MouseButtonState.Pressed)) return;

            cameraControl?.Move(new Vector2((float)pos.X, (float)pos.Y));
        }

        private void InteropImage_MouseWheel(object sender, MouseWheelEventArgs e)
        {
            cameraControl?.Scroll(e.Delta);
        }

        private void lvCols_MouseDoubleClick(object sender, MouseButtonEventArgs e)
        {
            if (!(lvCols.SelectedItem is KeyValuePair<string, SpecimenTableColumn> kvp))
                return;

            ColumnEditWindow dlg = new ColumnEditWindow();
            dlg.ColumnName = kvp.Key;
            dlg.ColumnType = kvp.Value.ColumnType;
            dlg.ColumnLevels = kvp.Value.Names ?? Array.Empty<string>();

            dlg.Show();

            if (dlg.DialogResult ?? false != true)
                return;
        }

        private void btnLoadMesh_Click(object sender, RoutedEventArgs e)
        {
            if (content is null)
                return;

            OpenFileDialog dlg = new OpenFileDialog
            {
                Filter = "Mesh files (*.obj;*.ply;*.w9mesh)|*.obj;*.ply;*.w9mesh|All files|*.*"
            };

            if (dlg.ShowDialog() != true)
                return;

            if(!content.ReplaceActiveMesh(dlg.FileName))
                MessageBox.Show($"Cannot replace active mesh with '{dlg.FileName}'.", "Warp9", MessageBoxButton.OK, MessageBoxImage.Error);
        }

        private void btnClearMesh_Click(object sender, RoutedEventArgs e)
        {
            if (content is null)
                return;

            content.RemoveActiveMesh();
        }

        private void btnLoadLandmarks_Click(object sender, RoutedEventArgs e)
        {
            if (content is null)
                return;

            OpenFileDialog dlg = new OpenFileDialog
            {
                Filter = "Landmarks files (*.txt;*.w9pcl)|*.txt;*.w9pcl|All files|*.*"
            };

            if (dlg.ShowDialog() != true)
                return;

            if (!content.ReplaceActiveLandmarks(dlg.FileName))
                MessageBox.Show($"Cannot replace active landmarks with '{dlg.FileName}'.", "Warp9", MessageBoxButton.OK, MessageBoxImage.Error);
        }

        private void btnLoadAttr_Click(object sender, RoutedEventArgs e)
        {
            MessageBox.Show("Not supported yet.", "Warp9", MessageBoxButton.OK, MessageBoxImage.Error);
        }
    }
}
