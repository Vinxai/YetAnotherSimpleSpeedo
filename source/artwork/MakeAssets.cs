// Draws the speedo's symbols and digits at twice the size, shrinks them and packs them as text into lib\yass_art_<tenths>.luau, one file
// for each size: VISE does not load a script file over 256 KB. The script loads the one it needs and tints it.
// No PNG files: VISE looks a PNG up on disk each time it is
// drawn, which took 0.3 ms per picture and frame. The disc and the bars are computed by the script itself.
// Two sheets for each size, white on clear:
//   symbols: 8 columns of 18x16 units
//       0-7   left | right | wheel slip | check engine | low beam | high beam | R | 1
//       8-15  2 .. 9
//       16-23 10 | fuel pump | nitrous | battery | plate | plate while off | line around the plate | MPH
//       24-31 KPH | Square style: plate while off | inside of the plate | anchor | landing gear | underglow | KTS
//   digits: 0 .. 9, two rows of cells 22x32 units, each with its ink in the middle of the cell
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;
using System.Globalization;
using System.IO;
using System.Text;

internal static class MakeAssets
{
    const string Letters = "Bahnschrift SemiBold Condensed";

    // Text with its middle at (x, y). Heights are taken from a zero, so every number stands on the same line.
    static void Text(Graphics graphics, string text, float size, Color colour, float x, float y)
    {
        using (FontFamily family = new FontFamily(Letters))
        using (GraphicsPath shape = new GraphicsPath(FillMode.Winding))
        using (GraphicsPath zero = new GraphicsPath())
        using (Matrix move = new Matrix())
        using (Brush ink = new SolidBrush(colour))
        {
            shape.AddString(text, family, (int)FontStyle.Bold, size, PointF.Empty, StringFormat.GenericTypographic);
            zero.AddString("0", family, (int)FontStyle.Bold, size, PointF.Empty, StringFormat.GenericTypographic);
            RectangleF across = shape.GetBounds(), upright = zero.GetBounds();
            move.Translate(x - (across.Left + across.Right) / 2, y - (upright.Top + upright.Bottom) / 2);
            shape.Transform(move);
            graphics.FillPath(ink, shape);
        }
    }

    static PointF[] Points(params float[] xy)
    {
        PointF[] points = new PointF[xy.Length / 2];
        for (int i = 0; i < points.Length; ++i) points[i] = new PointF(xy[2 * i], xy[2 * i + 1]);
        return points;
    }

    // Symbols are drawn about 20 wide around the middle, then shrunk to fit their plate
    static void Symbol(Graphics graphics, int icon)
    {
        const float plate = 7.05f, inside = 6.1f;
        if (icon == 23 || icon == 24 || icon == 30)
        {
            Text(graphics, icon == 23 ? "MPH" : icon == 24 ? "KPH" : "KTS", 10.4f, Color.White, 0, 0);
            return;
        }
        if (icon >= 6 && icon <= 16)
        {
            Text(graphics, icon == 6 ? "R" : (icon - 6).ToString(CultureInfo.InvariantCulture), 16.2f, Color.White, 0, 0);
            return;
        }
        if (icon >= 20 && icon <= 26)
        {
            if (icon == 22) // as wide and as see-through as the line around the bars, see yass.luau
                using (Pen line = new Pen(Color.FromArgb(128, Color.White), .8f))
                    graphics.DrawEllipse(line, -plate + .4f, -plate + .4f, 2 * plate - .8f, 2 * plate - .8f);
            else if (icon == 25)
            {
                using (Brush solid = new SolidBrush(Color.FromArgb(153, Color.White)))
                    graphics.FillEllipse(solid, -plate, -plate, 2 * plate, 2 * plate);
                using (Pen ring = new Pen(Color.White, plate - inside))
                    graphics.DrawEllipse(ring, -(plate + inside) / 2, -(plate + inside) / 2, plate + inside, plate + inside);
            }
            else if (icon == 26)
                graphics.FillEllipse(Brushes.White, -inside, -inside, 2 * inside, 2 * inside);
            else
                using (Brush solid = new SolidBrush(icon == 21 ? Color.FromArgb(153, Color.White) : Color.White))
                    graphics.FillEllipse(solid, -plate, -plate, 2 * plate, 2 * plate);
            return;
        }
        graphics.ScaleTransform(.438f, .438f);
        using (Pen pen = new Pen(Color.White, 2))
        using (GraphicsPath shape = new GraphicsPath(FillMode.Alternate))
        {
            if (icon < 2) // arrow
            {
                if (icon == 1) graphics.ScaleTransform(-1, 1);
                shape.AddPolygon(Points(-8.5f, 0, .5f, -8, .5f, -3, 8.5f, -3, 8.5f, 3, .5f, 3, .5f, 8));
            }
            else if (icon == 2) // car from behind, and its skid marks
            {
                graphics.TranslateTransform(0, -1);
                shape.AddPolygon(Points(-7, -2, -5, -8, 5, -8, 7, -2, 7, 3, 4, 3, 4, 1, -4, 1, -4, 3, -7, 3));
                graphics.DrawBezier(pen, -5, 4, -1, 6, -8, 7, -4, 10);
                graphics.DrawBezier(pen, 4, 4, 8, 6, 1, 7, 5, 10);
            }
            else if (icon == 3) // engine
            {
                graphics.TranslateTransform(-.5f, 1.5f);
                shape.AddPolygon(Points(-6, -5, -3, -5, -3, -7, -5, -7, -5, -9, 3, -9, 3, -7, 1, -7, 1, -5, 4, -5, 7, -2, 9, -2, 9, -4, 11, -4,
                    11, 5, 9, 5, 9, 3, 7, 3, 4, 6, -3, 6, -6, 3, -8, 3, -8, 6, -10, 6, -10, -3, -8, -3, -8, 0, -6, 0));
            }
            else if (icon < 6) // headlight: low beams point down
            {
                shape.AddBezier(0, -8, 12, -8, 12, 8, 0, 8);
                shape.CloseFigure();
                float drop = icon == 4 ? 2 : 0;
                for (int i = -1; i <= 1; ++i) graphics.DrawLine(pen, -3, 5 * i - drop / 2, -9, 5 * i + drop / 2);
            }
            else if (icon == 17) // fuel pump
            {
                shape.AddRectangle(new RectangleF(-8, -9, 10, 18));
                shape.AddRectangle(new RectangleF(-6, -7, 6, 6));
                using (GraphicsPath hose = new GraphicsPath())
                {
                    pen.Width = 1.8f;
                    hose.AddLines(Points(3, -6, 7, -3, 7, 6));
                    hose.AddBezier(7, 6, 7, 8.2f, 4, 8.2f, 4, 6);
                    hose.AddLines(Points(4, 6, 4, 2, 2, 2));
                    graphics.DrawPath(pen, hose);
                }
            }
            else if (icon == 18) // nitrous
            {
                pen.Width = 3;
                graphics.DrawLines(pen, Points(-7, -.5f, 0, -6.5f, 7, -.5f));
                graphics.DrawLines(pen, Points(-7, 6.5f, 0, .5f, 7, 6.5f));
            }
            else if (icon == 27) // anchor
            {
                pen.Width = 2.2f;
                graphics.DrawEllipse(pen, -2.4f, -9.6f, 4.8f, 4.8f);
                graphics.DrawLine(pen, 0, -4.8f, 0, 8.5f);
                graphics.DrawLine(pen, -4.6f, -1.6f, 4.6f, -1.6f);
                graphics.DrawBezier(pen, -7.6f, 2.5f, -6.6f, 7.2f, -3, 8.8f, 0, 8.8f);
                graphics.DrawBezier(pen, 7.6f, 2.5f, 6.6f, 7.2f, 3, 8.8f, 0, 8.8f);
                shape.AddPolygon(Points(-8.6f, 0, -10.2f, 5, -5, 4));
                shape.AddPolygon(Points(8.6f, 0, 10.2f, 5, 5, 4));
            }
            else if (icon == 28) // landing gear: a leg with two wheels under the belly
            {
                pen.Width = 2.4f;
                graphics.DrawLine(pen, -8.5f, -8.2f, 8.5f, -8.2f);
                graphics.DrawLine(pen, 0, -8, 0, 5);
                graphics.DrawLine(pen, 0, -1, 5.4f, -7.4f);
                graphics.DrawLine(pen, -4, 5, 4, 5);
                shape.AddRectangle(new RectangleF(-7.4f, .6f, 4.4f, 8.8f));
                shape.AddRectangle(new RectangleF(3, .6f, 4.4f, 8.8f));
            }
            else if (icon == 29) // underglow: a hull with light below it
            {
                shape.AddPolygon(Points(-10, -5, 10, -5, 6, 1.5f, -7, 1.5f));
                shape.AddPolygon(Points(-4.5f, -5, -2.5f, -9, 3, -9, 5, -5));
                pen.Width = 2.1f;
                graphics.DrawLine(pen, -6, 4.2f, -8, 8.6f);
                graphics.DrawLine(pen, -.4f, 4.2f, -.4f, 9);
                graphics.DrawLine(pen, 5.2f, 4.2f, 7.2f, 8.6f);
            }
            else // battery, with the bolt cut out
            {
                shape.AddRectangle(new RectangleF(-3, -10, 6, 2.5f));
                shape.StartFigure();
                shape.AddRectangle(new RectangleF(-6.5f, -7.5f, 13, 17));
                shape.AddPolygon(Points(1.5f, -5, -4, 2, -.4f, 2, -1.5f, 7, 4, 0, .4f, 0));
            }
            using (Brush fill = new SolidBrush(Color.White)) graphics.FillPath(fill, shape);
        }
    }

    // One cell: `draw` works in units from the middle of the cell, which is (0, 0).
    static void Cell(Bitmap sheet, int column, int row, int width, int height, float scale, Action<Graphics> draw)
    {
        using (Bitmap big = new Bitmap(width * 2, height * 2, PixelFormat.Format32bppPArgb))
        {
            using (Graphics graphics = Graphics.FromImage(big))
            {
                graphics.Clear(Color.Transparent);
                graphics.TranslateTransform(width, height);
                graphics.ScaleTransform(scale * 2, scale * 2);
                graphics.SmoothingMode = SmoothingMode.AntiAlias;
                graphics.PixelOffsetMode = PixelOffsetMode.HighQuality;
                graphics.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
                draw(graphics);
            }
            using (Bitmap small = new Bitmap(width, height, PixelFormat.Format32bppPArgb))
            {
                using (Graphics graphics = Graphics.FromImage(small))
                {
                    graphics.CompositingMode = CompositingMode.SourceCopy;
                    graphics.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    graphics.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    graphics.DrawImage(big, new Rectangle(0, 0, width, height), 0, 0, width * 2, height * 2, GraphicsUnit.Pixel);
                }
                using (Graphics graphics = Graphics.FromImage(sheet))
                {
                    graphics.CompositingMode = CompositingMode.SourceCopy;
                    graphics.DrawImageUnscaled(small, column * width, row * height);
                }
            }
        }
    }

    static char Digit(int value) { return value == 57 ? 'c' : (char)(35 + value); } // 0..63, without the backslash

    // Two characters a pixel (opacity, then brightness, 0..63 each); '!' and a count stand for clear pixels.
    static string Pack(Bitmap sheet)
    {
        StringBuilder text = new StringBuilder();
        int clear = 0;
        for (int i = 0; i <= sheet.Width * sheet.Height; ++i)
        {
            Color c = i < sheet.Width * sheet.Height ? sheet.GetPixel(i % sheet.Width, i / sheet.Width) : Color.White;
            int alpha = (c.A * 63 + 127) / 255;
            if (alpha == 0 && clear < 63) { ++clear; continue; }
            if (clear > 0) { text.Append('!').Append(Digit(clear)); clear = 0; }
            if (i == sheet.Width * sheet.Height) break;
            if (alpha == 0) clear = 1;
            else text.Append(Digit(alpha)).Append(Digit((c.G * 63 + 127) / 255));
        }
        return text.ToString();
    }

    // One row of cells or more, packed as a Luau table
    static string Sheet(int count, int columns, float cellW, float cellH, float scale, string preview, Action<Graphics, int> draw)
    {
        int width = (int)Math.Ceiling(cellW * scale), height = (int)Math.Ceiling(cellH * scale), rows = (count + columns - 1) / columns;
        using (Bitmap sheet = new Bitmap(width * columns, height * rows, PixelFormat.Format32bppPArgb))
        {
            for (int i = 0; i < count; ++i)
            {
                int cell = i;
                Cell(sheet, i % columns, i / columns, width, height, scale, g => draw(g, cell));
            }
            using (Bitmap straight = sheet.Clone(new Rectangle(0, 0, sheet.Width, sheet.Height), PixelFormat.Format32bppArgb))
            {
                if (preview != null) straight.Save(preview, ImageFormat.Png);
                return string.Format(CultureInfo.InvariantCulture, "{{ w = {0}, h = {1}, columns = {2}, rows = {3}, data = [==[{4}]==] }}",
                    sheet.Width, sheet.Height, columns, rows, Pack(straight));
            }
        }
    }

    const float DigitSize = 38;

    // Where the ink of a digit starts and ends, and how far the next digit is, in units
    static string Spacing()
    {
        StringBuilder text = new StringBuilder("{ ");
        using (FontFamily family = new FontFamily(Letters))
            for (int digit = 0; digit <= 9; ++digit)
                using (GraphicsPath one = new GraphicsPath())
                using (GraphicsPath two = new GraphicsPath())
                {
                    string letter = digit.ToString(CultureInfo.InvariantCulture);
                    one.AddString(letter, family, (int)FontStyle.Bold, DigitSize, PointF.Empty, StringFormat.GenericTypographic);
                    two.AddString(letter + letter, family, (int)FontStyle.Bold, DigitSize, PointF.Empty, StringFormat.GenericTypographic);
                    RectangleF ink = one.GetBounds();
                    text.AppendFormat(CultureInfo.InvariantCulture, "{{ {0:0.00}, {1:0.00}, {2:0.00} }}, ", ink.Left, ink.Right, two.GetBounds().Right - ink.Right);
                }
        return text.Append("}").ToString();
    }

    // MakeAssets <scripts folder> [folder for a look at the sheets]
    static int Main(string[] args)
    {
        string look = args.Length > 1 ? args[1] : null;
        string spacing = Spacing(), folder = Path.Combine(args[0], "lib");
        Directory.CreateDirectory(folder);
        foreach (int tenths in new int[] { 18, 24, 30, 36, 42, 48 })
        {
            float scale = tenths / 10f;
            string symbols = Sheet(31, 8, 18, 16, scale, look == null ? null : Path.Combine(look, "symbols_" + tenths + ".png"), Symbol);
            string digits = Sheet(10, 5, 22, 32, scale, look == null ? null : Path.Combine(look, "digits_" + tenths + ".png"),
                (g, digit) => Text(g, digit.ToString(CultureInfo.InvariantCulture), DigitSize, Color.White, 0, 0));
            string text = "-- Made by source/artwork/MakeAssets.cs: the speedo's symbols and digits at " + scale.ToString(CultureInfo.InvariantCulture) +
                " pixels per unit, packed\nreturn {\n    spacing = " + spacing + ",\n    symbols = " + symbols + ",\n    digits = " + digits + ",\n}\n";
            if (text.Length > 250000) throw new Exception("yass_art_" + tenths + ".luau is too big for VISE");
            File.WriteAllText(Path.Combine(folder, "yass_art_" + tenths + ".luau"), text);
        }
        return 0;
    }
}
