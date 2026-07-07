using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;

namespace NfcAttendance.Services;

/// <summary>
/// 文本 → 单色位图渲染
/// 策略: 每个字符占等宽方块, N 个字符时每块宽 = 80/N,
///       若 N≤5 (块宽≥16) 则块高=16, 否则块为正方形 (80/N × 80/N)
/// </summary>
public static class BitmapRenderer
{
    private const string TextFontFamily = "SimHei";
    private const float AutoFitScale = 1.00f;
    private const byte BinaryWhiteThreshold = 220;
    private const float MinAutoFitPixelSize = 4f;
    private const float MaxAutoFitPixelSize = 64f;

    /// <summary>
    /// 将文本渲染为单色位图
    /// </summary>
    /// <param name="text">文本内容</param>
    /// <param name="width">位图宽度 (固定80)</param>
    /// <param name="height">位图高度 (固定16)</param>
    /// <param name="fontSize">字体大小 (传入 ≤0 则自动计算)</param>
    /// <param name="rawBytes">输出: 二值化原始字节</param>
    /// <returns>预览用 Bitmap</returns>
    public static Bitmap Render(string text, int width, int height, float fontSize, out byte[] rawBytes)
    {
        int byteCount = (width * height + 7) / 8;
        rawBytes = new byte[byteCount];

        if (string.IsNullOrEmpty(text))
        {
            var emptyBmp = new Bitmap(width, height, PixelFormat.Format32bppArgb);
            using var g = Graphics.FromImage(emptyBmp);
            g.Clear(Color.White);
            return emptyBmp;
        }

        var bmp = new Bitmap(width, height, PixelFormat.Format32bppArgb);
        bmp.SetResolution(96, 96);

        using (var g = Graphics.FromImage(bmp))
        {
            g.Clear(Color.White);
            g.SmoothingMode = SmoothingMode.HighQuality;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.TextRenderingHint = TextRenderingHint.AntiAlias;

            int n = text.Length;
            float blockW = width / (float)n;     // 每字符块宽度
            float blockH = (n <= 5) ? height     // N≤5: 用满高度16
                                    : Math.Min(height, blockW);
            float blockY = (height - blockH) / 2f;

            using var fontFamily = GetFontFamily();
            float emSize = fontSize > 0
                ? fontSize * g.DpiY / 72f
                : FindBestEmSize(text, fontFamily, blockW, blockH);

            // 逐字渲染, 各自居中于方块内
            for (int i = 0; i < n; i++)
            {
                string ch = text[i].ToString();

                // 方块左上角
                float blockX = i * blockW;

                using var path = CreateTextPath(ch, fontFamily, emSize);
                RectangleF bounds = path.GetBounds();

                // 在方块内居中
                float cx = blockX + (blockW - bounds.Width) / 2f - bounds.X;
                float cy = blockY + (blockH - bounds.Height) / 2f - bounds.Y;

                using var matrix = new Matrix();
                matrix.Translate(cx, cy);
                path.Transform(matrix);
                g.FillPath(Brushes.Black, path);
            }
        }

        // 二值化提取
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                var pixel = bmp.GetPixel(x, y);
                byte gray = (byte)(pixel.R * 0.299 + pixel.G * 0.587 + pixel.B * 0.114);
                byte bw = gray > BinaryWhiteThreshold ? (byte)255 : (byte)0;

                bmp.SetPixel(x, y, Color.FromArgb(bw, bw, bw));

                if (bw == 0)
                {
                    int bitIndex = y * width + x;
                    rawBytes[bitIndex / 8] |= (byte)(0x80 >> (bitIndex % 8));
                }
            }
        }

        return bmp;
    }

    private static FontFamily GetFontFamily()
    {
        try
        {
            return new FontFamily(TextFontFamily);
        }
        catch
        {
            return FontFamily.GenericSansSerif;
        }
    }

    private static float FindBestEmSize(string text, FontFamily fontFamily, float blockW, float blockH)
    {
        float targetW = Math.Max(1f, blockW * AutoFitScale);
        float targetH = Math.Max(1f, blockH * AutoFitScale);
        float low = MinAutoFitPixelSize;
        float high = MaxAutoFitPixelSize;

        for (int i = 0; i < 16; i++)
        {
            float mid = (low + high) / 2f;
            bool fits = true;

            foreach (char c in text)
            {
                using var path = CreateTextPath(c.ToString(), fontFamily, mid);
                RectangleF bounds = path.GetBounds();
                if (bounds.Width > targetW || bounds.Height > targetH)
                {
                    fits = false;
                    break;
                }
            }

            if (fits) low = mid;
            else high = mid;
        }

        return low;
    }

    private static GraphicsPath CreateTextPath(string text, FontFamily fontFamily, float emSize)
    {
        var path = new GraphicsPath();
        path.AddString(
            text,
            fontFamily,
            (int)FontStyle.Bold,
            emSize,
            PointF.Empty,
            StringFormat.GenericTypographic);
        return path;
    }
}
