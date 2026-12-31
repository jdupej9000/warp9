using System.Windows.Controls;
using Warp9.Model;
using Warp9.ProjectExplorer;

namespace Warp9.Navigation
{
    /// <summary>
    /// Interaction logic for ProjectSettingsPage.xaml
    /// </summary>
    public partial class ProjectSettingsPage : Page, IWarp9View
    {
        public ProjectSettingsPage()
        {
            InitializeComponent();
        }

        Warp9ViewModel? viewModel;

        public void AttachViewModel(Warp9ViewModel vm)
        {
            DataContext = vm.Project.Settings;
            viewModel = vm;
        }

        public void DetachViewModel()
        {
            viewModel = null;
        }

        private void Page_Loaded(object sender, System.Windows.RoutedEventArgs e)
        {
            if (viewModel is null)
                return;

            Warp9ViewModel vm = viewModel;

            if (vm.Project.Settings.ChangedDate == DateTime.MinValue)
                lblLastSaved.Text = "not saved yet";
            else
                lblLastSaved.Text = vm.Project.Settings.ChangedDate.ToString();

            lblW9Version.Text = vm.Project.Settings.W9Version ?? "unknown";
            lblFileName.Text = vm.Project.Archive?.FileName ?? string.Empty;
            lblProjectVersion.Text = vm.Project.ProjectVersion.ToString() + " " +
                (vm.Project.ProjectVersion == ProjectManifest.CurrentVersion ? "(latest)" : $"(will be upgraded to {ProjectManifest.CurrentVersion})");

            int numConnectedRefs = ProjectReferenceUtils.FindConnectedReferences(vm.Project).Count;
            lblRefCount.Text = $"{vm.Project.NumRefs} ({vm.Project.NumRefs - vm.Project.NumInternalRefs} external, {vm.Project.NumRefs - numConnectedRefs} extraneous)";
        }
    }
}
