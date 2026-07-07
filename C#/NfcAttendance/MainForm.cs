using System.ComponentModel;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using NfcAttendance.Models;
using NfcAttendance.Services;

namespace NfcAttendance;

public class MainForm : Form
{
    // ============== 串口通信 ==============
    private SerialPortService? _serial;
    private CardProtocol? _protocol;

    // ============== 图像数据缓存 ==============
    private byte[]? _avatarBytes;
    private byte[]? _nameImgBytes;
    private byte[]? _deptImgBytes;

    // ============== JSON 导入数据 ==============
    private List<EmployeeInfo> _importedEmployees = new();
    private ComboBox cmbEmployee = null!;

    // ============== UI 控件 ==============
    // 串口面板
    private ComboBox cmbPort = null!;
    private ComboBox cmbBaud = null!;
    private Button btnConnect = null!;

    // 人员信息面板
    private TextBox txtEmpId = null!;
    private ComboBox cmbCardType = null!;
    private TextBox txtName = null!;
    private TextBox txtDept = null!;

    // 图像预览
    private PictureBox picAvatar = null!;
    private PictureBox picName = null!;
    private PictureBox picDept = null!;

    // 操作按钮
    private Button btnLoadAvatar = null!;
    private Button btnWriteCard = null!;
    private Button btnClearCard = null!;

    // 日志
    private RichTextBox rtbLog = null!;
    private Button btnClearLog = null!;

    // 进度
    private ProgressBar progressBar = null!;

    // 预览错误提示
    private Label lblPreviewError = null!;

    public MainForm()
    {
        InitializeComponent();
        RefreshPortList();
    }

    #region 窗体初始化 (布局)
    private void InitializeComponent()
    {
        Font baseFont = new("Microsoft YaHei", 9F);
        Font monoFont = new("Consolas", 9F);
        Font smallFont = new("Microsoft YaHei", 8F);
        Font boldFont = new("Microsoft YaHei", 10F, FontStyle.Bold);
        Font h1Font = new("Microsoft YaHei", 11F, FontStyle.Bold);

        Text = "NFC 考勤发卡工具 V1.0";
        Size = new Size(1100, 780);
        MinimumSize = new Size(1100, 780);
        StartPosition = FormStartPosition.CenterScreen;
        FormBorderStyle = FormBorderStyle.Sizable;
        MaximizeBox = true;
        Font = baseFont;
        Padding = new Padding(12);
        BackColor = Color.FromArgb(245, 245, 248);

        // ========== 串口栏 ==========
        var bar = new Panel
        {
            Dock = DockStyle.Top, Height = 54,
            BackColor = Color.White,
            BorderStyle = BorderStyle.FixedSingle
        };

        var lblPort = new Label { Text = "串口", Location = new Point(16, 18), AutoSize = true };
        cmbPort = new ComboBox
        {
            Location = new Point(55, 14), Width = 340,
            DropDownStyle = ComboBoxStyle.DropDownList, DropDownWidth = 520,
            Font = baseFont
        };
        var btnRef = new Button
        {
            Text = "⟳", Location = new Point(402, 14), Size = new Size(28, 26),
            Font = new Font("Segoe UI Symbol", 10F), FlatStyle = FlatStyle.Flat
        };
        btnRef.Click += (s, e) => RefreshPortList();

        var lblBaud = new Label { Text = "波特率", Location = new Point(430, 18), AutoSize = true };
        cmbBaud = new ComboBox
        {
            Location = new Point(488, 14), Width = 140,
            DropDownStyle = ComboBoxStyle.DropDownList, Font = baseFont
        };
        cmbBaud.Items.AddRange(["9600", "19200", "38400", "57600", "115200"]);
        cmbBaud.SelectedIndex = 4;

        btnConnect = new Button
        {
            Text = "连接", Location = new Point(585, 13),
            Size = new Size(150, 30),
            FlatStyle = FlatStyle.Flat,
            BackColor = Color.FromArgb(70, 160, 255),
            ForeColor = Color.White,
            Font = new Font("Microsoft YaHei", 10F, FontStyle.Bold)
        };
        btnConnect.Click += BtnConnect_Click;

        bar.Controls.AddRange([lblPort, cmbPort, btnRef, lblBaud, cmbBaud, btnConnect]);
        Controls.Add(bar);

        // ========== 三栏主体 ==========
        int top = 72, h = 310;
        int colW = 340, gap = 12;
        int left1 = 12;
        int left2 = left1 + colW + gap;
        int left3 = left2 + colW + gap;

        // --- 左: 人员信息 ---
        var gbInfo = new GroupBox
            { Text = "人员信息", Location = new Point(left1, top), Size = new Size(colW, h) };

        int y = 28;
        AddLabelInput(gbInfo, "工号", 16, y, out txtEmpId, 125, 8);
        gbInfo.Controls.Add(new Label
        {
            Text = "≤8位", Location = new Point(135, y + 21), AutoSize = true,
            ForeColor = Color.DarkGray, Font = smallFont
        });

        y += 42;
        // 卡类别下拉框
        gbInfo.Controls.Add(new Label
            { Text = "类别", Location = new Point(16, y + 3), AutoSize = true });
        cmbCardType = new ComboBox
        {
            Location = new Point(58, y), Width = 140,
            DropDownStyle = ComboBoxStyle.DropDownList, Font = baseFont
        };
        cmbCardType.Items.AddRange(["普通卡", "图像卡", "管理员卡"]);
        cmbCardType.SelectedIndex = 0;
        gbInfo.Controls.Add(cmbCardType);

        y += 42;
        AddLabelInput(gbInfo, "姓名", 16, y, out txtName, 170, 0);

        y += 42;
        AddLabelInput(gbInfo, "部门", 16, y, out txtDept, 220, 0);

        btnLoadAvatar = new Button
        {
            Text = "选择头像", Location = new Point(16, 230),
            Size = new Size(100, 32), Font = baseFont,
            FlatStyle = FlatStyle.Flat
        };
        btnLoadAvatar.Click += BtnLoadAvatar_Click;
        gbInfo.Controls.Add(btnLoadAvatar);

        picAvatar = new PictureBox
        {
            Location = new Point(132, 198), Size = new Size(128, 100),
            BorderStyle = BorderStyle.FixedSingle, BackColor = Color.White,
            SizeMode = PictureBoxSizeMode.Zoom
        };
        gbInfo.Controls.Add(picAvatar);

        lblPreviewError = new Label
        {
            Location = new Point(16, 280), AutoSize = true,
            ForeColor = Color.Red, Font = smallFont, Visible = false
        };
        gbInfo.Controls.Add(lblPreviewError);
        Controls.Add(gbInfo);

        // --- 中: 位图预览 ---
        var gbPreview = new GroupBox
            { Text = "位图预览", Location = new Point(left2, top), Size = new Size(colW, h) };

        gbPreview.Controls.Add(new Label
            { Text = "姓名位图 (80×16)", Location = new Point(14, 24), AutoSize = true });
        picName = new PictureBox
        {
            Location = new Point(14, 44), Size = new Size(312, 76),
            BorderStyle = BorderStyle.FixedSingle, BackColor = Color.White,
            SizeMode = PictureBoxSizeMode.CenterImage
        };
        gbPreview.Controls.Add(picName);

        gbPreview.Controls.Add(new Label
            { Text = "部门位图 (80×16)", Location = new Point(14, 132), AutoSize = true });
        picDept = new PictureBox
        {
            Location = new Point(14, 152), Size = new Size(312, 76),
            BorderStyle = BorderStyle.FixedSingle, BackColor = Color.White,
            SizeMode = PictureBoxSizeMode.CenterImage
        };
        gbPreview.Controls.Add(picDept);

        gbPreview.Controls.Add(new Label
        {
            Text = "预览为放大显示, 写卡仍为80×16",
            Location = new Point(14, 240), AutoSize = true,
            ForeColor = Color.DarkGray, Font = smallFont
        });
        Controls.Add(gbPreview);

        // --- 右: 发卡操作 ---
        var gbAction = new GroupBox
            { Text = "发卡操作", Location = new Point(left3, top), Size = new Size(colW, h) };

        var btnDef = new Button
        {
            Text = "📥 导入默认JSON", Location = new Point(14, 24),
            Size = new Size(150, 32), Font = baseFont, FlatStyle = FlatStyle.Flat
        };
        btnDef.Click += BtnImportDefault_Click;

        var btnCus = new Button
        {
            Text = "📂 打开JSON文件…", Location = new Point(172, 24),
            Size = new Size(150, 32), Font = baseFont, FlatStyle = FlatStyle.Flat
        };
        btnCus.Click += BtnImportCustom_Click;

        cmbEmployee = new ComboBox
        {
            Location = new Point(14, 66), Width = 308,
            DropDownStyle = ComboBoxStyle.DropDownList, Font = baseFont
        };
        cmbEmployee.SelectedIndexChanged += CmbEmployee_Changed;

        btnWriteCard = new Button
        {
            Text = "📇  发 卡 写 入", Location = new Point(14, 110),
            Size = new Size(308, 56), Font = h1Font,
            BackColor = Color.FromArgb(129, 199, 132), Enabled = false,
            FlatStyle = FlatStyle.Flat
        };
        btnWriteCard.Click += BtnWriteCard_Click;

        btnClearCard = new Button
        {
            Text = "🗑  清 卡", Location = new Point(14, 178),
            Size = new Size(308, 42), Font = boldFont,
            BackColor = Color.FromArgb(239, 154, 154), Enabled = false,
            FlatStyle = FlatStyle.Flat
        };
        btnClearCard.Click += BtnClearCard_Click;

        progressBar = new ProgressBar
        {
            Location = new Point(14, 234), Width = 308, Height = 22,
            Style = ProgressBarStyle.Continuous, Visible = false
        };

        var lb1 = new Label
        {
            Text = "① 导入JSON → ② 选择人员",
            Location = new Point(14, 264), AutoSize = true,
            ForeColor = Color.DimGray, Font = baseFont
        };
        var lb2 = new Label
        {
            Text = "③ 放卡 → ④ 发卡写入",
            Location = new Point(14, 284), AutoSize = true,
            ForeColor = Color.DimGray, Font = baseFont
        };

        gbAction.Controls.AddRange([btnDef, btnCus, cmbEmployee, btnWriteCard, btnClearCard,
            progressBar, lb1, lb2]);
        Controls.Add(gbAction);

        // ========== 日志 ==========
        var gbLog = new GroupBox
        {
            Text = "通信日志", Location = new Point(12, top + h + 10),
            Size = new Size(1060, 340)
        };
        rtbLog = new RichTextBox
        {
            Location = new Point(10, 22), Size = new Size(950, 306),
            Font = monoFont, ReadOnly = true,
            BackColor = Color.FromArgb(30, 30, 30), ForeColor = Color.LightGray,
            BorderStyle = BorderStyle.None, DetectUrls = false, WordWrap = false,
            ScrollBars = RichTextBoxScrollBars.Both
        };
        gbLog.Controls.Add(rtbLog);

        btnClearLog = new Button
        {
            Text = "清空日志", Location = new Point(968, 20),
            Size = new Size(80, 28), Font = baseFont, FlatStyle = FlatStyle.Flat
        };
        btnClearLog.Click += (s, e) => rtbLog.Clear();
        gbLog.Controls.Add(btnClearLog);
        Controls.Add(gbLog);
    }

    private static void AddLabelInput(GroupBox parent, string label, int lx, int y,
        out TextBox tb, int w, int maxLen)
    {
        parent.Controls.Add(new Label
            { Text = label, Location = new Point(lx, y + 3), AutoSize = true });
        tb = new TextBox
        {
            Location = new Point(lx + 42, y), Width = w,
            Font = new Font("Microsoft YaHei", 9F)
        };
        if (maxLen > 0) tb.MaxLength = maxLen;
        parent.Controls.Add(tb);
    }
    #endregion

    #region 串口操作
    /// <summary>
    /// 刷新串口列表 (含设备描述)
    /// </summary>
    private void RefreshPortList()
    {
        cmbPort.Items.Clear();
        var ports = SerialPortInfo.GetPortsWithDescription();
        foreach (var p in ports)
            cmbPort.Items.Add(SerialPortInfo.FormatDisplay(p));

        if (cmbPort.Items.Count > 0)
            cmbPort.SelectedIndex = 0;
    }

    /// <summary>
    /// 从显示字符串中提取 COM 端口名 (如 "COM3 — CH340" → "COM3")
    /// </summary>
    private static string ExtractPortName(string display)
    {
        var spaceIdx = display.IndexOf(' ');
        return spaceIdx > 0 ? display[..spaceIdx] : display;
    }

    private void BtnConnect_Click(object? sender, EventArgs e)
    {
        if (_serial?.IsOpen == true)
        {
            _serial.Close();
            _serial = null;
            _protocol = null;
            btnConnect.Text = "连接";
            btnConnect.BackColor = Color.FromArgb(70, 160, 255);
            btnConnect.ForeColor = Color.White;
            btnWriteCard.Enabled = false;
            btnClearCard.Enabled = false;
        }
        else
        {
            if (cmbPort.SelectedItem == null)
            {
                MessageBox.Show("请选择串口", "提示");
                return;
            }
            try
            {
                var portName = ExtractPortName(cmbPort.SelectedItem!.ToString()!);
                _serial = new SerialPortService(rtbLog, this);
                _serial.Open(portName, int.Parse(cmbBaud.SelectedItem!.ToString()!));
                _protocol = new CardProtocol(_serial);
                btnConnect.Text = "断开";
                btnConnect.BackColor = Color.FromArgb(230, 80, 80);
                btnConnect.ForeColor = Color.White;
                btnWriteCard.Enabled = true;
                btnClearCard.Enabled = true;
            }
            catch (Exception ex)
            {
                MessageBox.Show($"串口打开失败: {ex.Message}", "错误");
                _serial = null;
            }
        }
    }
    #endregion

    #region 日志辅助
    public void LogInfo(string msg, string type = "")
    {
        if (rtbLog.IsDisposed) return;
        rtbLog.Invoke((MethodInvoker)(() =>
        {
            var color = type switch
            {
                "send" => Color.Cyan,
                "recv" => Color.LightGray,
                "err" => Color.OrangeRed,
                _ => Color.White
            };
            var prefix = type switch
            {
                "send" => "[发送] ",
                "recv" => "[接收] ",
                "err" => "[错误] ",
                _ => ""
            };
            var ts = DateTime.Now.ToString("HH:mm:ss");
            rtbLog.SelectionStart = rtbLog.TextLength;
            rtbLog.SelectionColor = Color.Gray;
            rtbLog.AppendText($"[{ts}] ");
            rtbLog.SelectionColor = color;
            rtbLog.AppendText($"{prefix}{msg}\n");
            rtbLog.ScrollToCaret();
        }));
    }
    #endregion

    #region JSON 导入
    /// <summary>
    /// 导入默认 JSON 文件
    /// </summary>
    private void BtnImportDefault_Click(object? sender, EventArgs e)
    {
        try
        {
            var path = JsonImportService.DefaultJsonPath;
            if (!File.Exists(path))
            {
                MessageBox.Show($"默认 JSON 文件未找到:\n{path}", "导入失败");
                return;
            }
            DoImport(path);
        }
        catch (Exception ex)
        {
            MessageBox.Show($"导入失败: {ex.Message}", "错误");
        }
    }

    /// <summary>
    /// 打开文件对话框，导入自定义 JSON
    /// </summary>
    private void BtnImportCustom_Click(object? sender, EventArgs e)
    {
        using var dlg = new OpenFileDialog
        {
            Title = "选择人员信息 JSON 文件",
            Filter = "JSON 文件|*.json|所有文件|*.*",
            InitialDirectory = Path.GetFullPath(
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "..", "..", "..", "..", "..", "Data"))
        };
        if (dlg.ShowDialog() != DialogResult.OK) return;
        try { DoImport(dlg.FileName); }
        catch (Exception ex) { MessageBox.Show($"导入失败: {ex.Message}", "错误"); }
    }

    /// <summary>
    /// 执行 JSON 导入并填充人员选择下拉框
    /// </summary>
    private void DoImport(string jsonPath)
    {
        _importedEmployees = JsonImportService.Import(jsonPath);
        cmbEmployee.Items.Clear();
        foreach (var emp in _importedEmployees)
        {
            var ctLabel = emp.CardType switch { 2 => "管理员卡", 1 => "图像卡", _ => "普通卡" };
            var label = $"{emp.EmployeeId} — {emp.Name} ({emp.Department}) [{ctLabel}]";
            cmbEmployee.Items.Add(label);
        }
        if (cmbEmployee.Items.Count > 0)
        {
            cmbEmployee.SelectedIndex = 0;
            MessageBox.Show($"成功导入 {_importedEmployees.Count} 条人员记录", "导入成功");
        }
        else
        {
            MessageBox.Show("JSON 文件中没有有效的人员记录", "导入结果");
        }
    }

    /// <summary>
    /// 人员选择变更 → 自动填充工号/姓名/部门 + 加载头像
    /// </summary>
    private void CmbEmployee_Changed(object? sender, EventArgs e)
    {
        if (cmbEmployee.SelectedIndex < 0) return;
        var emp = _importedEmployees[cmbEmployee.SelectedIndex];

        txtEmpId.Text = emp.EmployeeId;
        cmbCardType.SelectedIndex = emp.CardType;
        txtName.Text = emp.Name;
        txtDept.Text = emp.Department;

        // 普通卡无需头像；图像卡/管理员卡需要头像
        lblPreviewError.Visible = false;
        if (emp.CardType == 0)
        {
            // 普通卡：清空头像，不报错
            picAvatar.Image = null;
            _avatarBytes = null;
        }
        else if (!string.IsNullOrWhiteSpace(emp.AvatarPath) && File.Exists(emp.AvatarPath))
        {
            var bmp = ImageProcessor.Process(emp.AvatarPath, 48, 64, out _avatarBytes);
            if (bmp != null)
            {
                picAvatar.Image?.Dispose();
                picAvatar.Image = bmp;
            }
            else
            {
                picAvatar.Image = null;
                lblPreviewError.Text = "⚠ 头像处理失败";
                lblPreviewError.Visible = true;
                _avatarBytes = null;
            }
        }
        else
        {
            picAvatar.Image = null;
            lblPreviewError.Text = "⚠ 头像文件不存在（图像卡/管理员卡必须）";
            lblPreviewError.Visible = true;
            _avatarBytes = null;
        }

        // 生成姓名/部门位图
        GenerateTextBitmaps();
    }
    #endregion

    #region 图像加载
    private void BtnLoadAvatar_Click(object? sender, EventArgs e)
    {
        using var dlg = new OpenFileDialog
        {
            Title = "选择头像照片",
            Filter = "图片文件|*.jpg;*.jpeg;*.png;*.bmp|所有文件|*.*"
        };
        if (dlg.ShowDialog() != DialogResult.OK) return;

        lblPreviewError.Visible = false;
        var bmp = ImageProcessor.Process(dlg.FileName, 48, 64, out _avatarBytes);
        if (bmp != null)
        {
            picAvatar.Image?.Dispose();
            picAvatar.Image = bmp;
        }
        else
        {
            lblPreviewError.Text = "⚠ 头像处理失败";
            lblPreviewError.Visible = true;
        }

        GenerateTextBitmaps();
    }

    private void GenerateTextBitmaps()
    {
        // 姓名位图 80×16
        if (!string.IsNullOrWhiteSpace(txtName.Text))
        {
            var bmp = BitmapRenderer.Render(txtName.Text, 80, 16, 0, out _nameImgBytes);
            picName.Image?.Dispose();
            picName.Image = CreateBitmapPreview(bmp, picName.ClientSize);
            bmp.Dispose();
        }

        // 部门位图 80×16
        if (!string.IsNullOrWhiteSpace(txtDept.Text))
        {
            var bmp = BitmapRenderer.Render(txtDept.Text, 80, 16, 0, out _deptImgBytes);
            picDept.Image?.Dispose();
            picDept.Image = CreateBitmapPreview(bmp, picDept.ClientSize);
            bmp.Dispose();
        }
    }

    private static Bitmap CreateBitmapPreview(Bitmap source, Size targetSize)
    {
        int scale = Math.Max(1, Math.Min(targetSize.Width / source.Width, targetSize.Height / source.Height));
        int previewW = source.Width * scale;
        int previewH = source.Height * scale;
        int x = (targetSize.Width - previewW) / 2;
        int y = (targetSize.Height - previewH) / 2;

        var preview = new Bitmap(targetSize.Width, targetSize.Height, PixelFormat.Format32bppArgb);
        using var g = Graphics.FromImage(preview);
        g.Clear(Color.White);
        g.InterpolationMode = InterpolationMode.NearestNeighbor;
        g.PixelOffsetMode = PixelOffsetMode.Half;
        g.DrawImage(source, new Rectangle(x, y, previewW, previewH), new Rectangle(0, 0, source.Width, source.Height), GraphicsUnit.Pixel);
        return preview;
    }
    #endregion

    #region 发卡 / 清卡
    private void BtnWriteCard_Click(object? sender, EventArgs e)
    {
        if (_serial?.IsOpen != true || _protocol == null)
        {
            MessageBox.Show("请先连接串口", "提示");
            return;
        }

        var emp = new EmployeeInfo
        {
            EmployeeId = txtEmpId.Text.Trim(),
            Name = txtName.Text.Trim(),
            Department = txtDept.Text.Trim(),
            CardType = cmbCardType.SelectedIndex
        };

        if (!emp.IsValid())
        {
            MessageBox.Show("请填写完整的工号、姓名、部门", "提示");
            return;
        }

        if (emp.CardType != 0 && _avatarBytes == null)
        {
            MessageBox.Show("图像卡/管理员卡请先加载头像", "提示");
            return;
        }

        // 生成文本位图
        GenerateTextBitmaps();

        btnWriteCard.Enabled = false;
        progressBar.Visible = true;
        progressBar.Value = 0;

        Task.Run(() =>
        {
            string? cardUid = null;  // 步骤②记录, 用于步骤⑧比对
            try
            {
                // ① NFC 握手 (冻结 NFC 轮询)
                Invoke(() => progressBar.Value = 5);
                if (!_protocol.HandshakeStart())
                {
                    Invoke(() => MessageBox.Show("设备无响应，请检查串口连接", "握手失败"));
                    return;
                }

                // ② 探卡 (循环等待直到卡片在位)
                Invoke(() => progressBar.Value = 10);
                while (true)
                {
                    cardUid = _protocol.ProbeCard();
                    if (cardUid != null) break;
                    var dr = MessageBox.Show("请将空白 Mifare S50 卡置于读卡器上方", "等待放卡",
                        MessageBoxButtons.OKCancel);
                    if (dr == DialogResult.Cancel) return;
                }

                // ③ 写入账户头
                Invoke(() => progressBar.Value = 15);
                if (!_protocol.WriteAccount(emp.GetPaddedId(), emp.Name, emp.Department, emp.CardType))
                {
                    var resp = _serial?.ReadLine() ?? "";
                    if (resp.Contains("not ready"))
                    {
                        // 回到步骤①重新握手
                        if (!_protocol.HandshakeStart()) { Invoke(() => MessageBox.Show("重新握手失败", "发卡失败")); return; }
                        if (!_protocol.WriteAccount(emp.GetPaddedId(), emp.Name, emp.Department, emp.CardType))
                        { Invoke(() => MessageBox.Show("账户头写入失败", "发卡失败")); return; }
                    }
                    else { Invoke(() => MessageBox.Show($"账户头写入失败: {resp}", "发卡失败")); return; }
                }

                // ④ 写入头像 (仅图像卡/管理员卡)
                if (emp.CardType != 0 && _avatarBytes != null)
                {
                    Invoke(() => progressBar.Value = 30);
                    if (!_protocol.WriteBitmap("NFC+W+WRITE_AVATAR", _avatarBytes, 6))
                    {
                        Invoke(() => MessageBox.Show("头像数据写入失败", "发卡失败"));
                        return;
                    }
                }

                // ⑤ 写入姓名图 (80×16, 每行10字节)
                Invoke(() => progressBar.Value = 55);
                if (_nameImgBytes != null &&
                    !_protocol.WriteBitmap("NFC+W+WRITE_NAMEIMG", _nameImgBytes, 10))
                {
                    Invoke(() => MessageBox.Show("姓名位图写入失败", "发卡失败"));
                    return;
                }

                // ⑥ 写入部门图
                Invoke(() => progressBar.Value = 75);
                if (_deptImgBytes != null &&
                    !_protocol.WriteBitmap("NFC+W+WRITE_DEPTIMG", _deptImgBytes, 10))
                {
                    Invoke(() => MessageBox.Show("部门位图写入失败", "发卡失败"));
                    return;
                }

                // ⑦ 批量落卡 (最多重试3次)
                Invoke(() => progressBar.Value = 85);
                bool commitOk = false;
                string commitResp = "";
                for (int commitRetry = 0; commitRetry < 3; commitRetry++)
                {
                    commitResp = _protocol.CommitRaw();
                    if (commitResp.StartsWith("OK")) { commitOk = true; break; }

                    if (commitResp.Contains("no card"))
                    {
                        var dr = MessageBox.Show("请将卡片置于读卡器上方", "等待放卡",
                            MessageBoxButtons.OKCancel);
                        if (dr == DialogResult.Cancel) return;
                    }
                    else if (commitResp.Contains("AUTH fail"))
                    {
                        Invoke(() => MessageBox.Show("卡片认证失败，请确认卡片为空白 S50 卡", "发卡失败"));
                        return;
                    }
                    else if (commitRetry < 2)
                    {
                        Thread.Sleep(500); /* 等卡片恢复再重试 */
                    }
                }
                if (!commitOk)
                {
                    Invoke(() => MessageBox.Show($"批量落卡失败: {commitResp}", "发卡失败"));
                    return;
                }

                // ⑧ 读卡校验 (比对 SID)
                Invoke(() => progressBar.Value = 95);
                var verify = _protocol.VerifyCard();
                if (verify == null)
                {
                    var dr = MessageBox.Show("读卡校验失败，是否重试？", "校验失败",
                        MessageBoxButtons.RetryCancel);
                    if (dr == DialogResult.Retry)
                    {
                        if (!_protocol.VerifyCard()?.StartsWith("OK") ?? true)
                        { Invoke(() => MessageBox.Show("读卡校验再次失败", "发卡失败")); return; }
                    }
                    else return;
                }
                else if (verify == "OK,blank")
                {
                    Invoke(() => MessageBox.Show("写卡校验失败：卡片数据为空", "发卡失败"));
                    return;
                }
                else
                {
                    // 比对 SID
                    var parts = verify.Split(',');
                    if (parts.Length >= 3)
                    {
                        var readSid = parts[2];
                        if (readSid != emp.GetPaddedId())
                        {
                            Invoke(() => MessageBox.Show(
                                $"校验失败：读回工号 {readSid} ≠ 写入工号 {emp.GetPaddedId()}", "发卡失败"));
                            return;
                        }
                    }
                }

                Invoke(() =>
                {
                    progressBar.Value = 100;
                    MessageBox.Show($"发卡成功！UID={cardUid}", "完成");
                });
            }
            finally
            {
                // ⑨ 恢复 NFC 轮询 (无论成败都执行)
                _protocol?.HandshakeEnd(); // 释放 NFC 冻结
                Invoke(() =>
                {
                    progressBar.Visible = false;
                    btnWriteCard.Enabled = true;
                });
            }
        });
    }

    private void BtnClearCard_Click(object? sender, EventArgs e)
    {
        if (_protocol == null)
        {
            MessageBox.Show("请先连接串口", "提示");
            return;
        }

        var result = MessageBox.Show("确定要清空当前卡片吗？", "确认", MessageBoxButtons.YesNo);
        if (result != DialogResult.Yes) return;

        btnClearCard.Enabled = false;
        Task.Run(() =>
        {
            try
            {
                // ① NFC 握手
                if (!_protocol.HandshakeStart())
                {
                    Invoke(() => MessageBox.Show("设备无响应", "清卡失败"));
                    return;
                }
                // ② 清卡
                if (!_protocol.ClearCard())
                {
                    Invoke(() => MessageBox.Show("清卡失败，请确认卡片在位", "清卡失败"));
                }
                else
                {
                    Invoke(() => MessageBox.Show("清卡成功", "完成"));
                }
            }
            finally
            {
                // ③ 恢复 NFC
                _protocol?.HandshakeEnd();
                Invoke(() => btnClearCard.Enabled = true);
            }
        });
    }
    #endregion

    #region 文本变更时自动刷新预览
    protected override void OnLoad(EventArgs e)
    {
        base.OnLoad(e);
        txtName.TextChanged += (s, e) => GenerateTextBitmaps();
        txtDept.TextChanged += (s, e) => GenerateTextBitmaps();
    }
    #endregion
}
