namespace NfcAttendance.Models;

/// <summary>
/// 人员信息数据模型
/// </summary>
public class EmployeeInfo
{
    /// <summary>工号 (8位 ASCII)</summary>
    public string EmployeeId { get; set; } = "";

    /// <summary>姓名</summary>
    public string Name { get; set; } = "";

    /// <summary>部门</summary>
    public string Department { get; set; } = "";

    /// <summary>卡片类型: 0=普通卡, 1=图像卡, 2=管理员卡</summary>
    public int CardType { get; set; } = 0;

    /// <summary>头像源文件路径</summary>
    public string? AvatarPath { get; set; }

    /// <summary>验证输入是否有效</summary>
    public bool IsValid()
    {
        return !string.IsNullOrWhiteSpace(EmployeeId)
            && EmployeeId.Length <= 8
            && !string.IsNullOrWhiteSpace(Name)
            && !string.IsNullOrWhiteSpace(Department);
    }

    /// <summary>获取8位固定长度工号 (不足右补空格)</summary>
    public string GetPaddedId()
    {
        return EmployeeId.PadRight(8, ' ')[..8];
    }
}
