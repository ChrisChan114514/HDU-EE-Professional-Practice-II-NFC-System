namespace NfcAttendance.Services;

/// <summary>
/// NFC 考勤卡协议 — 严格遵循《上位下位串口通信标准.md》
/// 9 步写卡流程: NFC+W+START→CARD?→WRITE_ACCT→AVATAR×64→NAMEIMG×16→DEPTIMG×16→COMMIT→READ→NFC+W+END
/// </summary>
public class CardProtocol
{
    private readonly SerialPortService _serial;
    private const int RetryIntervalMs = 500;
    private const int BitmapRetryMax = 2;

    public CardProtocol(SerialPortService serial) { _serial = serial; }

    // ======================== 基础指令 ========================

    /// <summary>步骤①: 进入写卡模式 (冻结NFC轮询), 默认重试3次</summary>
    public bool HandshakeStart(int maxRetry = 3)
    {
        for (int i = 0; i < maxRetry; i++)
        {
            var resp = _serial.SendAndWait("NFC+W+START");
            if (resp.StartsWith("OK")) return true;
            Thread.Sleep(RetryIntervalMs);
        }
        return false;
    }

    /// <summary>步骤⑨: 退出写卡模式 (恢复NFC轮询)</summary>
    public bool HandshakeEnd()
    {
        return _serial.SendAndWait("NFC+W+END").StartsWith("OK");
    }

    /// <summary>步骤②: 探卡 — 确认空白 S50 卡在位, 返回 UID (null=失败)</summary>
    public string? ProbeCard()
    {
        var resp = _serial.SendAndWait("NFC+W+CARD?");
        if (resp.StartsWith("OK,"))
        {
            var parts = resp.Split(',');
            return parts.Length >= 2 ? parts[1] : null;
        }
        return null; // ERR:no card / ERR:auth fail
    }

    /// <summary>步骤③: 缓存账户头</summary>
    public bool WriteAccount(string employeeId, string name, string department, int cardType)
    {
        var cmd = $"NFC+W+WRITE_ACCT,{employeeId},{name},{department},{cardType}";
        return _serial.SendAndWait(cmd).StartsWith("OK");
    }

    /// <summary>步骤④⑤⑥: 分帧写入位图 (每行最多重试2次)</summary>
    public bool WriteBitmap(string cmdPrefix, byte[] bitmapData, int bytesPerRow)
    {
        int totalRows = bitmapData.Length / bytesPerRow;
        for (int row = 0; row < totalRows; row++)
        {
            var rowHex = Convert.ToHexString(bitmapData.AsSpan(row * bytesPerRow, bytesPerRow));
            var cmd = $"{cmdPrefix},{row},{rowHex}";

            bool ok = false;
            for (int retry = 0; retry <= BitmapRetryMax; retry++)
            {
                var resp = _serial.SendAndWait(cmd);
                if (resp.StartsWith("OK")) { ok = true; break; }
                if (retry < BitmapRetryMax) Thread.Sleep(100);
            }
            if (!ok) return false;
            Thread.Sleep(5);
        }
        return true;
    }

    /// <summary>步骤⑦: 批量落卡 — 读取多行直到 OK/ERR</summary>
    public string CommitRaw()
    {
        return _serial.SendAndWaitMulti("NFC+W+COMMIT", 8000);
    }

    /// <summary>步骤⑦: 批量落卡 (返回 true=成功)</summary>
    public bool Commit()
    {
        var resp = CommitRaw();
        return resp.StartsWith("OK");
    }

    /// <summary>步骤⑧: 读卡校验 — 返回 "OK,<UID>,<SID>" / "OK,blank" / null(失败)</summary>
    public string? VerifyCard()
    {
        var resp = _serial.SendAndWait("NFC+W+READ");
        if (resp.StartsWith("OK")) return resp;
        return null;
    }

    /// <summary>清卡 (须在 Handshake 后调用)</summary>
    public bool ClearCard()
    {
        return _serial.SendAndWait("NFC+W+CLEAR").StartsWith("OK");
    }
}
