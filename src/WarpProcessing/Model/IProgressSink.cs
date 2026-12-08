using System;
using System.Collections.Generic;
using System.Security.Policy;
using System.Text;

namespace Warp9.Model
{
    public interface IProgressSink
    {
        public void StartingJob(int numTasks);
        public void StartingTask(int taskIdx, string status);
        public void FinishedTask();
        public void TaskMessage(bool isError, string message);
        public void FinishedJob();
        
    }
}
