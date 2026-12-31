using System;
using System.Globalization;
using System.IO;
using Warp9.Data;

namespace Warp9.IO
{
    public static class IoUtils
    {

        public static int Skip(string s, int pos, char ch = ' ')
        {
            while (pos < s.Length)
            {
                if (s[pos] != ch) return pos;
                pos++;
            }

            return pos;
        }

        public static int SkipInt(string s, int pos)
        {
            while (pos < s.Length)
            {
                if (s[pos] < '0' || s[pos] > '9') return pos;
                pos++;
            }

            return pos;
        }

        public static int SkipNonInt(string s, int pos)
        {
            while (pos < s.Length)
            {
                if (s[pos] >= '0' && s[pos] <= '9') return pos;
                pos++;
            }

            return pos;
        }

        public static int SkipAllBut(string s, int pos, char ch)
        {
            while (pos < s.Length)
            {
                if (s[pos] == ch) return pos;
                pos++;
            }

            return pos;
        }

        public static int ParseSeparatedFloats(string line, int offset, char sep, Span<float> vec)
        {
            int len = line.Length;

            int num = 0;
            int pos = offset;
            while (pos < len)
            {
                pos = Skip(line, pos, sep);
                if (pos == len) 
                    break;

                int pos2 = SkipAllBut(line, pos, sep);
                if (!float.TryParse(line.AsSpan(pos, pos2 - pos), CultureInfo.InvariantCulture, out vec[num]))
                    break;

                num++;
                pos = pos2;

                if (num >= vec.Length || pos == len)
                    break;
            }

            return num;
        }

        public static Mesh? TryLoadMesh(string path, bool postprocess=true)
        {
            string ext = Path.GetExtension(path)?.ToLower() ?? string.Empty;
            
            try
            {
                using FileStream fs = new FileStream(path, FileMode.Open, FileAccess.Read);

                if (ext == ".obj")
                {
                    if (ObjImport.TryImport(fs, ObjImportMode.PositionsOnly, out Mesh m, out _))
                        return m;
                }
                else if (ext == ".ply")
                {
                    if (PlyImport.TryImport(fs, out Mesh m, out _))
                        return m;
                }
                else if (ext == ".w9mesh")
                {
                    if (WarpBinImport.TryImport(fs, out Mesh? m) && m is not null)
                        return m;
                }
            }
            catch (FileNotFoundException e)
            {
            }
            catch (UnauthorizedAccessException e)
            {
            }

            return null;
        }
    }
}
