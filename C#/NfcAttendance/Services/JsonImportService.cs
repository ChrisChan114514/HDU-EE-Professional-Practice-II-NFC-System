using System.Text.Json;
using NfcAttendance.Models;

namespace NfcAttendance.Services;

/// <summary>
/// JSON 导入服务 — 解析人员信息 JSON 文件
/// </summary>
public static class JsonImportService
{
    /// <summary>
    /// JSON 人员记录结构
    /// </summary>
    private class EmployeeRecord
    {
        public string EmployeeId { get; set; } = "";
        public string Name { get; set; } = "";
        public string Department { get; set; } = "";
        public int CardType { get; set; } = 0;
        public string? AvatarPath { get; set; }
    }

    /// <summary>
    /// 默认 JSON 文件路径 — 从 exe 目录向上搜索 C#/Data/employees.json
    /// </summary>
    public static string DefaultJsonPath
    {
        get
        {
            var dir = AppDomain.CurrentDomain.BaseDirectory;
            // 向上搜索最多 8 层，找到 C#/Data/employees.json
            for (int i = 0; i < 8; i++)
            {
                var candidate = Path.GetFullPath(Path.Combine(dir, "Data", "employees.json"));
                if (File.Exists(candidate)) return candidate;

                candidate = Path.GetFullPath(Path.Combine(dir, "..", "Data", "employees.json"));
                if (File.Exists(candidate)) return candidate;

                dir = Path.GetFullPath(Path.Combine(dir, ".."));
            }
            // 回退：exe 同级的 Data/ 目录
            return Path.GetFullPath(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Data", "employees.json"));
        }
    }

    /// <summary>
    /// 从指定路径导入 JSON，返回人员列表
    /// </summary>
    public static List<EmployeeInfo> Import(string jsonPath)
    {
        var json = File.ReadAllText(jsonPath);
        var options = new JsonSerializerOptions
        {
            PropertyNameCaseInsensitive = true  // 兼容 camelCase / PascalCase
        };
        var records = JsonSerializer.Deserialize<List<EmployeeRecord>>(json, options)
                      ?? new List<EmployeeRecord>();

        var result = new List<EmployeeInfo>();
        foreach (var r in records)
        {
            // 解析头像路径 (相对于 JSON 文件所在目录向上搜索 pic/)
            string? fullAvatarPath = null;
            if (!string.IsNullOrWhiteSpace(r.AvatarPath))
            {
                // 先尝试 JSON 中的相对路径
                var jsonDir = Path.GetDirectoryName(Path.GetFullPath(jsonPath))!;
                var dir = jsonDir;
                for (int i = 0; i < 5; i++)
                {
                    var candidate = Path.GetFullPath(Path.Combine(dir, "pic",
                        Path.GetFileName(r.AvatarPath)));
                    if (File.Exists(candidate)) { fullAvatarPath = candidate; break; }
                    candidate = Path.GetFullPath(Path.Combine(dir, r.AvatarPath));
                    if (File.Exists(candidate)) { fullAvatarPath = candidate; break; }
                    dir = Path.GetFullPath(Path.Combine(dir, ".."));
                }
            }

            result.Add(new EmployeeInfo
            {
                EmployeeId = r.EmployeeId,
                Name = r.Name,
                Department = r.Department,
                CardType = r.CardType,
                AvatarPath = fullAvatarPath
            });
        }
        return result;
    }
}
