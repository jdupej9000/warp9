using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Text.Json.Serialization;
using System.Threading.Tasks;

namespace Warp9.Model
{    
    public class ReferencedData<T> where T : class
    {
        public ReferencedData() 
        {
            // for Json only
        }

        public ReferencedData(long key)
        {
            Key = key;
            Value = null;
        }

        public ReferencedData(T val, long key = -1)
        {
            Key = -1;
            Value = val;
        }

        [JsonPropertyName("key")]
        public long Key { get; set; } = -1;

        [JsonIgnore]
        public T? Value { get; set; }

        [JsonIgnore]
        public bool IsLoaded => Value is not null;

        [JsonIgnore]
        public bool HasReference => Key != -1;

        public ReferencedData<T> WithReference(long key)
        {
            if (Value is null)
                throw new NullReferenceException("Value cannot be null when saving to a project reference.");

            return new ReferencedData<T>(Value, key);
        }
    }
}
