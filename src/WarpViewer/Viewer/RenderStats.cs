using System;
using System.Collections.Generic;
using System.Text;

namespace Warp9.Viewer
{
    public class RenderStats
    {
        public RenderStats()
        {
            NumJobs = 0;
            NumDrawCalls = 0;
        }

        public int NumJobs;
        public int NumDrawCalls;
        public int NumRastStateChanges;
        public int NumBlendStateChanges;
        public int NumDepthStateChanges;
        public long NumPrimitivesDrawn;

        public override string ToString()
        {
            return $"J:{NumJobs} C:{NumDrawCalls} P:{NumPrimitivesDrawn} RS:{NumRastStateChanges} BL:{NumBlendStateChanges} DE:{NumDepthStateChanges}";
        }
    }
}
