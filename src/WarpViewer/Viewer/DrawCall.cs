using SharpDX.Direct3D;
using SharpDX.Direct3D11;
using System.Collections.Generic;

namespace Warp9.Viewer
{
    public class DrawCall
    {
        public DrawCall()
        {
        }

        Dictionary<int, ConstantBufferPayload> cbuffPayloads = new Dictionary<int, ConstantBufferPayload>();

        public bool Enabled { get; set; } = true;
        public bool IsIndexed { get; set; }
        public bool IsInstanced { get; set; } = false;
        public PrimitiveTopology Topology { get; set; }
        public RasterizerMode RastMode { get; set; } = RasterizerMode.Solid | RasterizerMode.CullBack;
        public BlendMode BlendMode { get; set; } = BlendMode.NoBlend;
        public DepthMode DepthMode { get; set; } = DepthMode.UseDepth;
        public int FirstElem { get; set; }
        public int NumElems { get; set; }
        public int FirstInstance { get; set; } = 0;
        public int NumInstances { get; set; } = 0;
        public int FirstVertexIdx { get; set; }
        public Dictionary<int, ConstantBufferPayload> ConstBuffPayloads => cbuffPayloads;

        public void Execute(DeviceContext ctx, StateCache stateCache, RenderStats stats)
        {
            if (!Enabled) return;

            ctx.InputAssembler.PrimitiveTopology = Topology;

            if (stateCache.RasterizerStateCache.LastState != RastMode)
            {
                ctx.Rasterizer.State = stateCache.RasterizerStateCache.Get(RastMode);
                stats.NumRastStateChanges++;
            }

            if (stateCache.BlendStateCache.LastState != BlendMode)
            {
                ctx.OutputMerger.SetBlendState(stateCache.BlendStateCache.Get(BlendMode));
                stats.NumBlendStateChanges++;
            }

            if (stateCache.DepthStateCache.LastState != DepthMode)
            {
                ctx.OutputMerger.DepthStencilState = stateCache.DepthStateCache.Get(DepthMode);
                stats.NumRastStateChanges++;
            }
            
            if (IsInstanced)
            {
                if (IsIndexed)
                {
                    ctx.DrawIndexedInstanced(NumElems, NumInstances, 0, FirstVertexIdx, FirstInstance);
                    stats.NumPrimitivesDrawn += GetNumPrimitivesPerInstance() * NumInstances;
                }
                else
                {
                    ctx.DrawInstanced(NumElems, NumInstances, FirstVertexIdx, FirstInstance);
                    stats.NumPrimitivesDrawn += GetNumPrimitivesPerInstance() * NumInstances;
                }
            }
            else
            {
                if (IsIndexed)
                {
                    ctx.DrawIndexed(NumElems, FirstElem, FirstVertexIdx);
                    stats.NumPrimitivesDrawn += GetNumPrimitivesPerInstance();
                }
                else
                {
                    ctx.Draw(NumElems, FirstVertexIdx);
                    stats.NumPrimitivesDrawn += GetNumPrimitivesPerInstance();
                }
            }

            stats.NumDrawCalls++;
        }

        public int GetNumPrimitivesPerInstance()
        {
            return Topology switch
            {
                PrimitiveTopology.PointList => NumElems,
                PrimitiveTopology.LineList => NumElems / 2,
                PrimitiveTopology.LineStrip => NumElems - 1,
                PrimitiveTopology.TriangleList => NumElems / 3,
                PrimitiveTopology.TriangleStrip => NumElems - 2,
                _ => NumElems // not exactly true here
            };
        }

        public static DrawCall CreateIndexed(PrimitiveTopology topo, int first, int num, int offs = 0)
        {
            return new DrawCall { IsIndexed = true, Topology = topo, FirstElem = first, NumElems = num, FirstVertexIdx = offs };
        }

        public static DrawCall Create(PrimitiveTopology topo, int first, int num)
        {
            return new DrawCall { IsIndexed = false, Topology = topo, FirstElem = first, NumElems = num, FirstVertexIdx = 0 };
        }

        public static DrawCall CreateInstanced(PrimitiveTopology topo, int firstInst, int numInst, int numElems)
        {
            return new DrawCall
            {
                IsIndexed = false,
                IsInstanced = true,
                Topology = topo,
                FirstElem = 0,
                NumElems = numElems,
                FirstVertexIdx = 0,
                FirstInstance = firstInst,
                NumInstances = numInst
            };
        }

        public static DrawCall CreateIndexedInstanced(PrimitiveTopology topo, int firstInst, int numInst, int numElems)
        {
            return new DrawCall
            {
                IsIndexed = true,
                IsInstanced = true,
                Topology = topo,
                FirstElem = 0,
                NumElems = numElems,
                FirstVertexIdx = 0,
                FirstInstance = firstInst,
                NumInstances = numInst
            };
        }
    }
}
