using System.IO.Ports;

namespace NfcAttendance.Services;

/// <summary>
/// 串口通信服务 — 使用 MainForm.LogInfo 输出彩色日志
/// </summary>
public class SerialPortService : IDisposable
{
    private SerialPort? _port;
    private readonly MainForm _form;

    public bool IsOpen => _port?.IsOpen ?? false;
    public static string[] GetPortNames() => SerialPort.GetPortNames();

    public SerialPortService(RichTextBox _, MainForm form)
    {
        _form = form;
    }

    public void Open(string portName, int baudRate = 115200)
    {
        _port = new SerialPort(portName, baudRate, Parity.None, 8, StopBits.One)
        {
            ReadTimeout = 2000, WriteTimeout = 2000, NewLine = "\r\n"
        };
        _port.DataReceived += Port_DataReceived;
        _port.Open();
        _form.LogInfo($"串口 {portName} 已打开, {baudRate}bps");
    }

    public void Close()
    {
        if (_port?.IsOpen == true)
        {
            var name = _port.PortName;
            _port.Close();
            _form.LogInfo($"串口 {name} 已关闭");
        }
        _port?.Dispose();
        _port = null;
    }

    public void SendLine(string command)
    {
        if (_port?.IsOpen != true) { _form.LogInfo("串口未打开", "err"); return; }
        _port.WriteLine(command);
        _form.LogInfo(command, "send");
    }

    public string SendAndWait(string command, int timeoutMs = 3000)
    {
        if (_port?.IsOpen != true) return "ERR:端口未打开";
        _port.DataReceived -= Port_DataReceived;   /* 禁用异步事件, 防止抢数据 */
        _port.DiscardInBuffer();
        SendLine(command);
        try
        {
            _port.ReadTimeout = timeoutMs;
            var resp = _port.ReadLine().Trim();
            _form.LogInfo(resp, "recv");
            return resp;
        }
        catch (TimeoutException)
        {
            _form.LogInfo("未收到应答", "err");
            return "ERR:超时";
        }
        finally
        {
            _port.DataReceived += Port_DataReceived;   /* 恢复异步事件 */
        }
    }

    /// <summary>发送命令并读取多行响应, 直到 OK/ERR 开头, 返回最后一行</summary>
    public string SendAndWaitMulti(string command, int timeoutMs = 8000)
    {
        if (_port?.IsOpen != true) return "ERR:端口未打开";
        _port.DataReceived -= Port_DataReceived;
        _port.DiscardInBuffer();
        SendLine(command);
        var allLines = new List<string>();
        var deadline = DateTime.Now.AddMilliseconds(timeoutMs);
        try
        {
            while (DateTime.Now < deadline)
            {
                int remain = (int)(deadline - DateTime.Now).TotalMilliseconds;
                if (remain <= 0) break;
                _port.ReadTimeout = Math.Max(remain, 200);
                var line = _port.ReadLine().Trim();
                if (string.IsNullOrEmpty(line)) continue;
                _form.LogInfo(line, "recv");
                allLines.Add(line);
                if (line.StartsWith("OK") || line.StartsWith("ERR"))
                    return line;     /* 返回最终结果行 */
            }
            _form.LogInfo("多行应答超时", "err");
            return allLines.Count > 0 ? allLines.Last() : "ERR:超时";
        }
        catch (TimeoutException)
        {
            _form.LogInfo("未收到应答", "err");
            return allLines.Count > 0 ? allLines.Last() : "ERR:超时";
        }
        finally
        {
            _port.DataReceived += Port_DataReceived;
        }
    }

    public void SendBytes(byte[] data)
    {
        if (_port?.IsOpen == true) _port.Write(data, 0, data.Length);
    }

    public string ReadLine(int timeoutMs = 2000)
    {
        if (_port?.IsOpen != true) return "";
        try { _port.ReadTimeout = timeoutMs; return _port.ReadLine().Trim(); }
        catch { return ""; }
    }

    private void Port_DataReceived(object sender, SerialDataReceivedEventArgs e)
    {
        if (_port?.IsOpen != true) return;
        try
        {
            var data = _port.ReadLine().Trim();
            if (!string.IsNullOrEmpty(data))
                _form.LogInfo(data, "recv");
        }
        catch { }
    }

    public void Dispose() => Close();
}
