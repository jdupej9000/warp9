using System;
using System.Text.Json.Serialization;

namespace Warp9.Model
{
    public enum ProjectExternalReferencePolicy
    {
        KeepExternalAbsolutePaths = 0,
        KeepExternalRelativePaths,
        ConvertToInternal
    }

    public class ProjectSettings
    {
        [JsonPropertyName("comment"), JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
        public string? Comment { get; set; } = "Write comment here.";

        [JsonPropertyName("w9-version"), JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
        public string? W9Version { get; set; }
        [JsonPropertyName("changed-date")]
        public DateTime ChangedDate { get; set; } = DateTime.MinValue;

        [JsonPropertyName("ext-reference-policy")]
        public ProjectExternalReferencePolicy ExternalReferencePolicy { get; set; } = ProjectExternalReferencePolicy.KeepExternalRelativePaths;

        [JsonPropertyName("trim-references")]
        public bool TrimUnusedReferences { get; set; } = true;

        [JsonIgnore]
        public int ExternalReferencePolicyIndex
        {
            get { return (int)ExternalReferencePolicy; }
            set { ExternalReferencePolicy = (ProjectExternalReferencePolicy)value; }
        }
    }
}
