using System.Drawing;
using System.Drawing.Imaging;

namespace NfcAttendance.Services;

/// <summary>
/// 图像处理: 加载→缩放→肤色检测→连通域分析→二值化
/// 改进策略:
///   1. 肤色检测 (RGB规则) → 肤色区域强制为前景
///   2. Otsu 自适应阈值替代固定 128
///   3. 连通域分析: 大块暗色连通域判定为背景 → 抹白
/// </summary>
public static class ImageProcessor
{
    /// <summary>
    /// 加载图片 → 缩放到目标尺寸 → 智能二值化 → 返回 Bitmap 和原始字节
    /// </summary>
    public static Bitmap? Process(string filePath, int width, int height, out byte[]? rawBytes)
    {
        rawBytes = null;
        try
        {
            using var src = new Bitmap(filePath);
            using var scaled = new Bitmap(src, new Size(width, height));

            // ---- 步骤1: 读取像素 ----
            byte[] gray = new byte[width * height];
            bool[] skinMask = new bool[width * height];
            Color[] pixels = new Color[width * height];

            for (int y = 0; y < height; y++)
            {
                for (int x = 0; x < width; x++)
                {
                    int idx = y * width + x;
                    var p = scaled.GetPixel(x, y);
                    pixels[idx] = p;
                    gray[idx] = (byte)(p.R * 0.299 + p.G * 0.587 + p.B * 0.114);
                    skinMask[idx] = IsSkinPixel(p.R, p.G, p.B);
                }
            }

            // ---- 步骤2: Otsu 自适应阈值 ----
            int otsuThresh = OtsuThreshold(gray, width, height);

            // ---- 步骤3: 连通域分析 (基于 Otsu 二值化结果) ----
            // dark=true 表示 Otsu 判为暗色 (候选前景)
            bool[] otsuDark = new bool[width * height];
            for (int i = 0; i < gray.Length; i++)
                otsuDark[i] = gray[i] <= otsuThresh;

            int[] labels = new int[width * height];
            Array.Fill(labels, -1);
            List<int> componentSizes = new(); // label → pixel count

            // 连通域标记 (8邻域两遍扫描 + Union-Find)
            ConnectedComponents(otsuDark, width, height, labels, componentSizes);

            // 大块连通域阈值: 总像素的 8%
            int largeThreshold = Math.Max(width * height / 12, 20);

            // ---- 步骤4: 综合判定 ----
            var result = new Bitmap(width, height, PixelFormat.Format32bppArgb);
            int byteCount = (width * height + 7) / 8;
            rawBytes = new byte[byteCount];

            for (int y = 0; y < height; y++)
            {
                for (int x = 0; x < width; x++)
                {
                    int idx = y * width + x;
                    byte g = gray[idx];
                    bool isSkin = skinMask[idx];
                    int label = labels[idx];
                    int compSize = label >= 0 ? componentSizes[label] : 0;

                    // 判定逻辑:
                    // - 肤色像素 → 强制前景 (黑色)
                    // - 大块暗色连通域且非肤色 → 背景 (白色)
                    // - 小块暗色 → 前景 (五官/头发/衣领细节)
                    // - 其余用 Otsu + 局部对比增强
                    bool isForeground;
                    if (isSkin)
                    {
                        // 肤色区域: 根据灰度微调, 较亮肤色用局部阈值
                        isForeground = g <= otsuThresh + 20;
                    }
                    else if (label >= 0 && compSize >= largeThreshold && otsuDark[idx])
                    {
                        // 大块暗连通域 → 背景
                        isForeground = false;
                    }
                    else
                    {
                        // 正常 Otsu 判定
                        isForeground = otsuDark[idx];
                    }

                    byte bw = isForeground ? (byte)0 : (byte)255;
                    result.SetPixel(x, y, Color.FromArgb(bw, bw, bw));

                    if (isForeground) // 黑色 → bit=1
                    {
                        int bitIndex = y * width + x;
                        rawBytes[bitIndex / 8] |= (byte)(0x80 >> (bitIndex % 8));
                    }
                }
            }
            return result;
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"[图像处理] 错误: {ex.Message}");
            return null;
        }
    }

    /// <summary>
    /// 肤色检测 — 基于 RGB 色彩空间规则
    /// 来源: Kovac, Peer & Solina (2003) 等人脸肤色建模文献
    /// </summary>
    private static bool IsSkinPixel(byte r, byte g, byte b)
    {
        // 规则1: 在均匀日光/室内光照下
        bool rule1 = r > 95 && g > 40 && b > 20
            && Max3(r, g, b) - Min3(r, g, b) > 15
            && Math.Abs(r - g) > 15
            && r > g && r > b;

        // 规则2: 在闪光/强光下
        bool rule2 = r > 220 && g > 210 && b > 170
            && Math.Abs(r - g) <= 15
            && r > b && g > b;

        return rule1 || rule2;
    }

    private static byte Max3(byte a, byte b, byte c) =>
        a > b ? (a > c ? a : c) : (b > c ? b : c);

    private static byte Min3(byte a, byte b, byte c) =>
        a < b ? (a < c ? a : c) : (b < c ? b : c);

    /// <summary>Otsu 最大类间方差法求阈值</summary>
    private static int OtsuThreshold(byte[] gray, int w, int h)
    {
        int[] hist = new int[256];
        int total = w * h;
        for (int i = 0; i < total; i++)
            hist[gray[i]]++;

        long sumAll = 0;
        for (int i = 0; i < 256; i++)
            sumAll += (long)i * hist[i];

        long sumB = 0;
        int wB = 0;
        double maxVariance = 0;
        int threshold = 128;

        for (int t = 0; t < 256; t++)
        {
            wB += hist[t];
            if (wB == 0) continue;
            int wF = total - wB;
            if (wF == 0) break;

            sumB += (long)t * hist[t];
            double mB = (double)sumB / wB;
            double mF = (double)(sumAll - sumB) / wF;
            double variance = (double)wB * wF * (mB - mF) * (mB - mF);

            if (variance > maxVariance)
            {
                maxVariance = variance;
                threshold = t;
            }
        }
        return threshold;
    }

    /// <summary>
    /// 连通域标记 (8邻域, Union-Find 两遍扫描)
    /// labels[]: 每个像素所属的连通域标签 (输出)
    /// sizes[]:  每个标签的像素数量 (输出, 索引=标签)
    /// </summary>
    private static void ConnectedComponents(bool[] dark, int w, int h,
        int[] labels, List<int> sizes)
    {
        sizes.Clear();
        sizes.Add(0); // 占位, label 从 1 开始
        int total = w * h;
        // parent[l] = l 表示根节点
        List<int> parent = new() { 0 };
        int nextLabel = 1;

        // 第一遍: 扫描标记
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                int idx = y * w + x;
                if (!dark[idx]) continue;

                // 检查左、左上、上、右上四个已扫描邻居
                int left  = (x > 0)       ? labels[y * w + (x - 1)]     : 0;
                int up    = (y > 0)       ? labels[(y - 1) * w + x]     : 0;
                int upL   = (x > 0 && y > 0)       ? labels[(y - 1) * w + (x - 1)] : 0;
                int upR   = (x < w - 1 && y > 0)   ? labels[(y - 1) * w + (x + 1)] : 0;

                // 收集有效邻居标签
                var neighbors = new List<int>(4);
                if (left > 0) neighbors.Add(left);
                if (up > 0)   neighbors.Add(up);
                if (upL > 0)  neighbors.Add(upL);
                if (upR > 0)  neighbors.Add(upR);

                if (neighbors.Count == 0)
                {
                    // 新连通域
                    labels[idx] = nextLabel;
                    parent.Add(nextLabel);
                    sizes.Add(1);
                    nextLabel++;
                }
                else
                {
                    // 取最小邻居标签 (Union-Find 根)
                    int minRoot = FindRoot(neighbors[0], parent);
                    for (int k = 1; k < neighbors.Count; k++)
                    {
                        int nr = FindRoot(neighbors[k], parent);
                        if (nr < minRoot) minRoot = nr;
                    }
                    labels[idx] = minRoot;
                    sizes[minRoot]++;

                    // 合并其他邻居到 minRoot
                    for (int k = 0; k < neighbors.Count; k++)
                    {
                        int nr = FindRoot(neighbors[k], parent);
                        if (nr != minRoot)
                        {
                            parent[nr] = minRoot;
                            sizes[minRoot] += sizes[nr];
                            sizes[nr] = 0;
                        }
                    }
                }
            }
        }

        // 第二遍: 路径压缩 + 扁平化所有像素标签
        for (int i = 0; i < total; i++)
        {
            if (labels[i] > 0)
                labels[i] = FindRoot(labels[i], parent);
        }

        // 重新统计 (仅根标签有效)
        for (int i = 0; i < sizes.Count; i++)
            sizes[i] = 0;
        for (int i = 0; i < total; i++)
        {
            int lbl = labels[i];
            if (lbl > 0) sizes[lbl]++;
        }
    }

    private static int FindRoot(int label, List<int> parent)
    {
        // 路径压缩
        while (parent[label] != label)
        {
            parent[label] = parent[parent[label]];
            label = parent[label];
        }
        return label;
    }
}
