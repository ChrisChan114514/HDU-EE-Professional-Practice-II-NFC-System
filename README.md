# NFC 考勤系统

> 基于 STM32F407 + FreeRTOS 的嵌入式 NFC 考勤终端，配套 C# WinForms 上位机发卡工具、ESP01S WiFi 联网模块与 Node.js MQTT 管理后台。

## 特别说明：当前工程的NFC扇区协议，和老师群里规定的协议不同，自己拍视频上传时足够用的（C# 上位机/STM32协议自洽），但是要找老师验收，老师的卡将无法在此固件上读出，我将修改代码，目前还没改！

---

## 项目结构

```
202607NFC/
├── STM32_CubeMX/          # 下位机固件 (STM32F407 + FreeRTOS + HAL)
│   ├── Src/               # 业务逻辑源文件
│   ├── Inc/               # 头文件
│   ├── Drivers/           # BSP 驱动 (RC522, OLED, DHT11, DS18B20 …)
│   └── MDK-ARM/           # Keil MDK 工程文件
├── C#/NfcAttendance/      # 上位机发卡工具 (WinForms .NET 8.0)
│   ├── Models/            # 数据模型 (EmployeeInfo)
│   ├── Services/          # 串口通信、图像处理、发卡协议
│   ├── MainForm.cs        # 主窗体
│   └── Program.cs         # 入口
├── ESP01S/                # ESP-01S WiFi/NTP/MQTT 固件 (PlatformIO)
├── MQTT/                  # Node.js MQTT Broker + Web 管理后台
├── Req/                   # 需求文档
├── Resource/              # 硬件原理图、PCB、示例工程
└── Ref/                   # 参考工程
```

---

## 快速开始

### 1. 下位机 — STM32 固件

| 项目     | 说明                                            |
| -------- | ----------------------------------------------- |
| 工程路径 | `STM32_CubeMX/MDK-ARM/EX12_RTOS_OLED.uvprojx` |
| 开发环境 | Keil MDK-ARM V5                                 |
| 主控     | STM32F407VGT6, 168 MHz                          |
| RTOS     | FreeRTOS (CMSIS-V2)                             |
| 烧录调试 | SWD 接口                                        |

用 Keil 打开 `.uvprojx` 工程，编译后通过 SWD 烧录到开发板。

### 2. 上位机 — C# 发卡工具

| 项目     | 说明                                      |
| -------- | ----------------------------------------- |
| 工程路径 | `C#/NfcAttendance/NfcAttendance.csproj` |
| 框架     | .NET 8.0 Windows Forms                    |
| 串口参数 | 115200-8-N-1                              |

#### 🔧 从源码编译运行

```powershell
cd C#/NfcAttendance

# 还原依赖并编译
dotnet restore
dotnet build

# 直接运行
dotnet run
```

或使用 Visual Studio 2022 直接打开 `.csproj` 运行。

#### 📦 直接使用已发布的软件（无需安装 .NET）

**发布版可执行文件路径：**

```
C#/NfcAttendance/publish/NfcAttendance.exe
```

这是 **单文件自包含** 版本，复制到任意 Windows 10/11 电脑上双击即可运行，**无需安装 .NET 运行时**。

> 如需重新生成发布版：
>
> ```powershell
> cd C#/NfcAttendance
> dotnet publish -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true
> ```

> 详见 [上位机产品计划书](C%23/上位机产品计划书.md)

### 3. ESP01S — WiFi 联网模块

| 项目     | 说明                      |
| -------- | ------------------------- |
| 工程路径 | `ESP01S/`               |
| 开发环境 | PlatformIO (VS Code 扩展) |
| 固件入口 | `ESP01S/src/main.cpp`   |

> 详见 [ESP01S README](ESP01S/README.md)

### 4. MQTT — 管理后台 ： 要使用公网IP，大规模ESP01接入版本还在建设中

---

## 通信协议

上下位机通过 USB 串口 (115200-8-N-1) 通信，采用文本类指令协议，上位机主动下发、下位机被动应答。

> 协议细节见 [NFC系统串口通信标准](STM32_CubeMX/Doc/NFC系统串口通信标准.md)

---

## 开发进度

当前各模块状态：

| 功能事件                       | 状态 |
| ------------------------------ | :--: |
| STM32 上电启动 + OLED 人机界面 |  ✅  |
| RC522 刷卡识别 + 防重复        |  ✅  |
| C# 发卡 → STM32 写卡闭环      |  ✅  |
| ESP01S 固件 + MQTT Broker 联通 |  ✅  |
| Flash 循环日志存储             |  ⬜  |
| 管理员配置 + 持久化            |  ⬜  |
| 考勤记录联网上传               |  ⬜  |

> 详见 [STM32固件设计进度书](STM32_CubeMX/Doc/STM32固件设计进度书.md)

---

## .gitignore 说明

`.gitignore` **已正确屏蔽** C# 上位机的构建产物：

| 屏蔽规则        | 覆盖内容                                            |
| --------------- | --------------------------------------------------- |
| `**/bin/`     | `C#/NfcAttendance/bin/Debug/`、`bin/Release/`   |
| `**/obj/`     | `C#/NfcAttendance/obj/` 中间产物                  |
| `*.user`      | `NfcAttendance.csproj.user` 用户本地配置          |
| `**/publish/` | ~~已移除，发布输出纳入版本管理，方便同学直接使用~~ |

源代码目录 `Models/`、`Services/`、`MainForm.cs`、`Program.cs` 等均未被屏蔽，可正常纳入版本管理。
