using System;
using System.Collections.Generic;
using System.Text;
using System.Windows.Forms;
using Warp9.Scene;

namespace Warp9.Model
{
    public static class ProjectReferenceUtils
    {
        // TODO: Do we make the reference searches part of the respective objects?
        public static HashSet<long> FindConnectedReferences(Project proj)
        {
            HashSet<long> refs = new HashSet<long>();
            foreach (var kvp in proj.Entries)
            {
                ProjectEntry entry = kvp.Value;

                if (entry.Payload.Table is not null)
                    FindTableReferences(refs, entry.Payload.Table);

                if(entry.Payload.PcaExtra is not null)
                    FindPcaExtraReferences(refs, entry.Payload.PcaExtra);

                if(entry.Payload.MeshCorrExtra is not null)
                    FindMeshCorrReferences(refs, entry.Payload.MeshCorrExtra);
            }

            foreach (var kvp in proj.Snapshots)
            {
                FindSnapshotReferences(refs, kvp.Value);
            }

            return refs;
        }

        public static void FindTableReferences(HashSet<long> refs, SpecimenTable table)
        {
            foreach (var kvp in table.Columns)
            {
                if (kvp.Value is SpecimenTableColumn<ProjectReferenceLink> linkCol)
                {
                    foreach (ProjectReferenceLink link in linkCol.Data)
                        refs.Add(link.ReferenceIndex);
                }
            }
        }

        public static void FindPcaExtraReferences(HashSet<long> refs, PcaExtraInfo pei)
        {
            refs.Add(pei.DataKey);
            refs.Add(pei.TemplateKey);
        }

        public static void FindMeshCorrReferences(HashSet<long> refs, MeshCorrespondenceExtraInfo mcei)
        {
            refs.Add(mcei.BaseMeshCorrKey);
            refs.Add(mcei.VertexRejectionRatesKey);
            refs.Add(mcei.MeanLandmarksKey);
        }

        public static void FindSnapshotReferences(HashSet<long> refs, SnapshotInfo si)
        {
            refs.Add(si.ThumbnailKey);
            foreach (ISceneElement elem in si.Scene.EnumSceneElements())
            {
                foreach (long refKey in elem.EnumReferencedDataKeys())
                    refs.Add(refKey);
            }
        }
    }
}
