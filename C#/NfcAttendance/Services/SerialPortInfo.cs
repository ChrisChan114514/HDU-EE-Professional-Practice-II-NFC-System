using System.Management;

namespace NfcAttendance.Services;

/// <summary>
/// 串口设备信息查询 — 读取 Windows 设备管理器中的串口友好名称
/// </summary>
public static class SerialPortInfo
{
    /// <summary>
    /// 端口信息
    /// </summary>
    public record PortInfo(string PortName, string Description);

    /// <summary>
    /// 获取所有串口及其友好名称
    /// </summary>
    public static List<PortInfo> GetPortsWithDescription()
    {
        var result = new List<PortInfo>();
        var portNames = System.IO.Ports.SerialPort.GetPortNames();

        try
        {
            using var searcher = new ManagementObjectSearcher(
                @"SELECT Name, DeviceID FROM Win32_PnPEntity WHERE Name LIKE '%(COM%'");

            foreach (var obj in searcher.Get())
            {
                var name = obj["Name"]?.ToString() ?? "";
                // 提取 COM 端口名, 如 "COM3"
                var match = System.Text.RegularExpressions.Regex.Match(name, @"(COM\d+)");
                if (match.Success)
                {
                    var comPort = match.Groups[1].Value;
                    // 如果该 COM 口在系统端口列表中
                    if (portNames.Contains(comPort))
                    {
                        // 提取设备描述 (去掉 "(COMx)" 后缀)
                        var desc = System.Text.RegularExpressions.Regex
                            .Replace(name, @"\s*\(COM\d+\)", "").Trim();
                        result.Add(new PortInfo(comPort, desc));
                    }
                }
            }

            // 补充没有友好名称的端口
            foreach (var port in portNames)
            {
                if (!result.Any(p => p.PortName == port))
                    result.Add(new PortInfo(port, "串行设备"));
            }
        }
        catch
        {
            // WMI 查询失败时回退到纯端口名列表
            foreach (var port in portNames)
                result.Add(new PortInfo(port, ""));
        }

        return result;
    }

    /// <summary>
    /// 获取格式化显示字符串 (如 "COM3 — USB-SERIAL CH340")
    /// </summary>
    public static string FormatDisplay(PortInfo info)
    {
        if (string.IsNullOrEmpty(info.Description))
            return info.PortName;
        return $"{info.PortName} — {info.Description}";
    }
}
