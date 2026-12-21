# Compares two pictures, or all pictures of the same name in two folders, pixel by pixel.
#   powershell -ExecutionPolicy Bypass -File compare.ps1 <before> <after>
# A change that must not alter the look: run source\tests\looks.sh before and after it (another folder each), then this.
param([Parameter(Mandatory)][string]$Before, [Parameter(Mandatory)][string]$After)
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing;
public static class Pictures {
    public static string Compare(string before, string after) {
        using (var a = new Bitmap(before)) using (var b = new Bitmap(after)) {
            if (a.Size != b.Size) return "different sizes";
            int most = 0, count = 0;
            for (int y = 0; y < a.Height; ++y) for (int x = 0; x < a.Width; ++x) {
                Color p = a.GetPixel(x, y), q = b.GetPixel(x, y);
                int d = Math.Max(Math.Abs(p.R - q.R), Math.Max(Math.Abs(p.G - q.G), Math.Abs(p.B - q.B)));
                if (d > 0) ++count;
                most = Math.Max(most, d);
            }
            return count == 0 ? "the same" : count + " pixels differ, by " + most + " of 255 at most";
        }
    }
}
'@
$Before = (Resolve-Path $Before).Path; $After = (Resolve-Path $After).Path
if (Test-Path $Before -PathType Leaf) { [Pictures]::Compare($Before, $After); exit }
foreach ($file in Get-ChildItem "$Before\*.png") {
    $other = Join-Path $After $file.Name
    "$($file.Name): " + $(if (Test-Path $other) { [Pictures]::Compare($file.FullName, $other) } else { 'missing' })
}
