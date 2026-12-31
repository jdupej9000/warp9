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
    }
}
