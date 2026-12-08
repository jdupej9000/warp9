using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using Warp9.Jobs;
using Warp9.Model;

namespace Warp9.ProjectExplorer
{
    public interface IWarp9Model
    {
        public void StartJob(IEnumerable<IJobItem> items, string? title=null);
        public void Save(string path, IProgressSink? sink=null);
    }
}
