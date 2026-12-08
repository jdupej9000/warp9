using System;
using System.Collections.Generic;
using System.Text;
using System.Windows.Forms;
using Warp9.Jobs;
using Warp9.Model;
using Warp9.Processing;
using Warp9.ProjectExplorer;

namespace Warp9.JobItems
{
    public static class SaveJob
    {
        public static IEnumerable<ProjectJobItem> Create(Project proj, string fileName, IWarp9Model model)
        {
            int index = 0;
            yield return new SaveJobItem(index++, fileName, model);
        }
    };

    public class SaveJobItem : ProjectJobItem, IProgressSink
    {
        public SaveJobItem(int index, string fileName, IWarp9Model model) :
            base(index, "Save w9 archive", JobItemFlags.RunsAlone | JobItemFlags.FailuesAreFatal)
        {
            FileName = fileName;
            Model = model;
        }

        public string FileName { get; init; }
        public IWarp9Model Model { get; init; }

        ProjectJobContext? context = null;
        int numTasks;

        public void FinishedJob()
        {            
        }

        public void FinishedTask()
        {         
        }

        public void StartingJob(int numTasks)
        {         
            this.numTasks = numTasks;
        }

        public void StartingTask(int taskIdx, string status)
        {
            context?.SetFineProgress(ItemIndex, (double)taskIdx / numTasks);

            if(taskIdx == numTasks - 1)
                context?.WriteLog(ItemIndex, MessageKind.Information, status);
        }

        public void TaskMessage(bool isError, string message)
        {
            context?.WriteLog(ItemIndex, MessageKind.Information, message);
        }
        
        protected override bool RunInternal(IJob job, ProjectJobContext ctx)
        {
            context = ctx;

            try
            {
                Model.Save(FileName, this);
            }
            catch (Exception ex)
            {
                ctx.WriteLog(ItemIndex, MessageKind.Error, $"Failed to save the project as '{FileName}'. " + ex.Message);
                return false;
            }

            ctx.WriteLog(ItemIndex, MessageKind.Information, $"Project saved as '{FileName}'. ");

            context = null;

            return true;
        }
    }
}
