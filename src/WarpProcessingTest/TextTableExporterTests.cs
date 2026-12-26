using System.IO;
using Warp9.Data;
using Warp9.IO;

namespace Warp9.Test
{
    [TestClass]
    public class TextTableExporterTests
    {
        [TestMethod]
        [DataRow(2, 3)]
        [DataRow(3, 2)]
        [DataRow(3, 3)]
        public void ExportMatrixTest(int cols, int rows)
        {
            Matrix<float> mat = new Matrix<float>(cols, rows);
            string want = string.Empty;
            for (int r = 0; r < rows; r++)
            {
                for (int c = 0; c < cols; c++)
                {
                    int value = 10 * r + c;
                    mat[r, c] = value;
                    want += (c == 0) ? $"{value}" : $",{value}";
                }

                want += "\n";
            }

            string fileName = Path.GetTempFileName();
            try
            {
                TextTableExporter exporter = new TextTableExporter(mat);
                exporter.ExportAs(fileName);
                Assert.AreEqual(want, File.ReadAllText(fileName));
            }
            finally
            {
                File.Delete(fileName);
            }
        }
    }
}
