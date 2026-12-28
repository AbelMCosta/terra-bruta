# Paints the skin masks on the MetaHuman head UV layout (2048 x 2048). Only System.Drawing, no downloads.
# T_Skin_Mask: R redness, G lips, B beard area, A scalp.  T_Skin_Detail: R mottling, G man's brows, B woman's brows, A freckles/pores.
param([string]$Out = "$PSScriptRoot\tex")
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public static class SkinPaint
{
    const int N = 2048;

    // Points measured on a 1600 px crop (424..1624 x 500..1700) of the layout guide.
    static PointF C(float x, float y) { return new PointF(424 + x * 0.75f, 500 + y * 0.75f); }

    static float[] Plane() { return new float[N * N]; }

    static void Blob(float[] p, PointF c, float rx, float ry, float amount)
    {
        for (int y = Math.Max(0, (int)(c.Y - ry)); y < Math.Min(N, (int)(c.Y + ry) + 1); ++y)
        for (int x = Math.Max(0, (int)(c.X - rx)); x < Math.Min(N, (int)(c.X + rx) + 1); ++x)
        {
            float dx = (x - c.X) / rx, dy = (y - c.Y) / ry, d = 1 - dx * dx - dy * dy;
            if (d > 0) p[y * N + x] = Math.Min(1, p[y * N + x] + amount * d * d * (3 - 2 * d));
        }
    }

    static float[] Fill(PointF[] poly, bool curve)
    {
        var p = Plane();
        using (var b = new Bitmap(N, N, PixelFormat.Format32bppArgb))
        using (var g = Graphics.FromImage(b))
        {
            g.Clear(Color.Black);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            if (curve) g.FillClosedCurve(Brushes.White, poly, FillMode.Winding, 0.35f);
            else g.FillPolygon(Brushes.White, poly);
            Read(b, p);
        }
        return p;
    }

    static void Read(Bitmap b, float[] p)
    {
        var d = b.LockBits(new Rectangle(0, 0, N, N), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        var raw = new byte[N * N * 4];
        Marshal.Copy(d.Scan0, raw, 0, raw.Length);
        b.UnlockBits(d);
        for (int i = 0; i < N * N; ++i) p[i] = raw[i * 4 + 1] / 255f;
    }

    static void Blur(float[] p, int r, int times)
    {
        var t = new float[N];
        for (int k = 0; k < times; ++k)
        for (int pass = 0; pass < 2; ++pass)
        for (int a = 0; a < N; ++a)
        {
            int step = pass == 0 ? 1 : N, start = pass == 0 ? a * N : a;
            float sum = 0;
            for (int i = -r; i <= r; ++i) sum += p[start + step * Math.Min(N - 1, Math.Max(0, i))];
            for (int i = 0; i < N; ++i)
            {
                t[i] = sum / (2 * r + 1);
                sum += p[start + step * Math.Min(N - 1, i + r + 1)] - p[start + step * Math.Max(0, i - r)];
            }
            for (int i = 0; i < N; ++i) p[start + step * i] = t[i];
        }
    }

    static PointF Along(PointF[] s, float t, out PointF dir)
    {
        float f = t * (s.Length - 1);
        int i = Math.Min(s.Length - 2, (int)f);
        f -= i;
        PointF p0 = s[Math.Max(0, i - 1)], p1 = s[i], p2 = s[i + 1], p3 = s[Math.Min(s.Length - 1, i + 2)];
        Func<float, float, float, float, float> at = (a, b, c, d) =>
            0.5f * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f * f + (3 * b - a - 3 * c + d) * f * f * f);
        dir = new PointF(p2.X - p1.X, p2.Y - p1.Y);
        float l = (float)Math.Sqrt(dir.X * dir.X + dir.Y * dir.Y);
        dir = new PointF(dir.X / l, dir.Y / l);
        return new PointF(at(p0.X, p1.X, p2.X, p3.X), at(p0.Y, p1.Y, p2.Y, p3.Y));
    }

    // Individual hairs along the brow line, inner end first. side: +1 when the outer end is to the left.
    static float[] Brows(float thick, int hairs, float density, int seed)
    {
        var p = Plane();
        var rnd = new Random(seed);
        using (var b = new Bitmap(N, N, PixelFormat.Format32bppArgb))
        using (var g = Graphics.FromImage(b))
        {
            g.Clear(Color.Black);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            var left = new[] { C(668, 246), C(575, 214), C(465, 204), C(355, 224), C(272, 276) };
            for (int side = 0; side < 2; ++side)
            {
                var line = new PointF[left.Length];
                for (int i = 0; i < left.Length; ++i)
                    line[i] = side == 0 ? left[i] : new PointF(2 * C(800, 0).X - left[i].X, left[i].Y);
                for (int h = 0; h < hairs; ++h)
                {
                    float t = (float)rnd.NextDouble();
                    PointF d;
                    PointF at = Along(line, t, out d);
                    float taper = t < 0.12f ? 0.75f : 1 - 0.72f * Math.Max(0, (t - 0.45f) / 0.55f);
                    PointF n = new PointF(-d.Y, d.X);
                    if (n.Y > 0) n = new PointF(-n.X, -n.Y); // up
                    float v = (float)(rnd.NextDouble() + rnd.NextDouble() - 1) * thick * 0.5f * taper;
                    var from = new PointF(at.X + n.X * v, at.Y + n.Y * v);
                    // Hairs stand up at the inner end and lie along the brow further out, converging to its middle.
                    float up = Math.Max(0, 1 - t * 3.2f) * 0.85f - v / thick * 0.9f * (1 - Math.Max(0, 1 - t * 3.2f));
                    var dir = new PointF(d.X * (1 - Math.Abs(up) * 0.5f) + n.X * up, d.Y * (1 - Math.Abs(up) * 0.5f) + n.Y * up);
                    float len = (16 + 22 * (float)rnd.NextDouble()) * (0.55f + 0.45f * taper);
                    int a = (int)(255 * density * (0.45 + 0.55 * rnd.NextDouble()) * (t < 0.08f ? 0.55 : 1));
                    using (var pen = new Pen(Color.FromArgb(Math.Min(255, a), 255, 255, 255), 1.4f + 0.8f * (float)rnd.NextDouble()))
                    {
                        pen.EndCap = LineCap.Triangle;
                        pen.StartCap = LineCap.Round;
                        g.DrawBezier(pen, from,
                            new PointF(from.X + dir.X * len * 0.4f, from.Y + dir.Y * len * 0.4f),
                            new PointF(from.X + dir.X * len * 0.75f, from.Y + dir.Y * len * 0.75f + 2),
                            new PointF(from.X + dir.X * len, from.Y + dir.Y * len + 4));
                    }
                }
                // A soft bed under the hairs, so that the brow reads at two metres.
                using (var pen = new Pen(Color.FromArgb((int)(70 * density), 255, 255, 255), thick * 0.55f))
                {
                    pen.StartCap = pen.EndCap = LineCap.Round;
                    for (int i = 0; i < 24; ++i)
                    {
                        PointF d; float t0 = 0.04f + i * 0.035f;
                        PointF a0 = Along(line, t0, out d), a1 = Along(line, t0 + 0.035f, out d);
                        pen.Width = thick * 0.55f * (1 - 0.7f * Math.Max(0, (t0 - 0.45f) / 0.55f));
                        g.DrawLine(pen, a0, a1);
                    }
                }
            }
            Read(b, p);
        }
        Blur(p, 1, 1);
        return p;
    }

    static float[] Noise(int cell, int seed)
    {
        var rnd = new Random(seed);
        int m = N / cell + 2;
        var g = new float[m * m];
        for (int i = 0; i < g.Length; ++i) g[i] = (float)rnd.NextDouble();
        var p = Plane();
        for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
        {
            float fx = (float)x / cell, fy = (float)y / cell;
            int ix = (int)fx, iy = (int)fy;
            fx -= ix; fy -= iy;
            fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
            float a = g[iy * m + ix] + (g[iy * m + ix + 1] - g[iy * m + ix]) * fx;
            float b = g[(iy + 1) * m + ix] + (g[(iy + 1) * m + ix + 1] - g[(iy + 1) * m + ix]) * fx;
            p[y * N + x] = a + (b - a) * fy;
        }
        return p;
    }

    static void Save(string path, float[] r, float[] g, float[] b, float[] a)
    {
        var raw = new byte[N * N * 4];
        for (int i = 0; i < N * N; ++i)
        {
            raw[i * 4] = (byte)(b[i] * 255); raw[i * 4 + 1] = (byte)(g[i] * 255);
            raw[i * 4 + 2] = (byte)(r[i] * 255); raw[i * 4 + 3] = (byte)(a[i] * 255);
        }
        using (var bmp = new Bitmap(N, N, PixelFormat.Format32bppArgb))
        {
            var d = bmp.LockBits(new Rectangle(0, 0, N, N), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            Marshal.Copy(raw, 0, d.Scan0, raw.Length);
            bmp.UnlockBits(d);
            bmp.Save(path, ImageFormat.Png);
        }
    }

    public static void Run(string folder)
    {
        // Redness: cheeks, nose, ears, chin, a little around the eyes and on the forehead.
        var red = Plane();
        foreach (float x in new[] { 420f, 1180f }) Blob(red, C(x, 640), 185, 135, 0.75f);
        Blob(red, C(800, 655), 130, 90, 0.85f);
        Blob(red, C(800, 520), 60, 130, 0.3f);
        Blob(red, C(800, 1170), 120, 80, 0.4f);
        Blob(red, C(800, 120), 420, 110, 0.25f);
        foreach (float x in new[] { 475f, 1125f }) Blob(red, C(x, 420), 170, 90, 0.35f);
        foreach (float x in new[] { 290f, 1758f }) Blob(red, new PointF(x, 890), 120, 160, 0.9f);

        var lips = Fill(new[] { C(578, 933), C(642, 880), C(722, 838), C(770, 832), C(800, 846), C(830, 832), C(878, 838), C(958, 880),
                                C(1022, 933), C(958, 990), C(880, 1022), C(800, 1030), C(720, 1022), C(642, 990) }, true);
        Blur(lips, 3, 2);

        var beard = Fill(new[] { C(60, 930), C(200, 900), C(380, 930), C(520, 850), C(560, 775), C(700, 745), C(800, 775),
                                 C(900, 745), C(1040, 775), C(1080, 850), C(1220, 930), C(1400, 900), C(1540, 930),
                                 C(1500, 1230), C(1220, 1480), C(800, 1560), C(380, 1480), C(100, 1230) }, false);
        Blur(beard, 16, 3);
        for (int i = 0; i < N * N; ++i) beard[i] *= 1 - Math.Min(1, lips[i] * 1.6f);

        // Everything above and behind the hairline.
        var face = Fill(new[] { new PointF(1024, 318), new PointF(860, 330), new PointF(700, 385), new PointF(610, 470), new PointF(560, 590),
                                new PointF(470, 650), new PointF(420, 800), new PointF(440, 1000), new PointF(380, 1110), new PointF(300, 1100),
                                new PointF(150, 1250), new PointF(100, 2048), new PointF(1948, 2048), new PointF(1898, 1250), new PointF(1748, 1100),
                                new PointF(1668, 1110), new PointF(1608, 1000), new PointF(1628, 800), new PointF(1578, 650), new PointF(1488, 590),
                                new PointF(1438, 470), new PointF(1348, 385), new PointF(1188, 330) }, false);
        var scalp = Plane();
        for (int i = 0; i < N * N; ++i) scalp[i] = 1 - face[i];
        foreach (float x in new[] { 290f, 1758f })
        {
            var ear = Plane(); Blob(ear, new PointF(x, 890), 150, 200, 3f);
            for (int i = 0; i < N * N; ++i) scalp[i] *= 1 - ear[i];
        }
        Blur(scalp, 9, 3);

        var n1 = Noise(48, 1); var n2 = Noise(14, 2); var n3 = Noise(5, 3); var n4 = Noise(3, 4);
        var mottle = Plane(); var spots = Plane();
        for (int i = 0; i < N * N; ++i)
        {
            mottle[i] = Math.Max(0, Math.Min(1, 0.5f + (n1[i] - 0.5f) * 0.6f + (n2[i] - 0.5f) * 0.45f + (n3[i] - 0.5f) * 0.3f));
            spots[i] = Math.Max(0, Math.Min(1, (n3[i] * 0.55f + n4[i] * 0.45f - 0.66f) * 5f));
        }
        Save(folder + "\\T_Skin_Mask.png", red, lips, beard, scalp);
        Save(folder + "\\T_Skin_Detail.png", mottle, Brows(58, 900, 0.9f, 7), Brows(33, 520, 0.8f, 11), spots);
    }
}
'@
[SkinPaint]::Run($Out)
