# 基于STM32的OLED屏驱动程序，支持软件或硬件I2C（HAL库）

## 该程序是基于[zeruns](https://github.com/zeruns/STM32G4-OLED-SSD1306-I2C-HAL)三次修改的，原版基于江协科技v1.1版本代码，我修改后更新为江协科技v2.0版本代码

## 使用说明

工程使用Keil5创建，用Vscode+EIDE开发，两个软件都可以打开此工程。

工程文件全部使用UTF-8编码，如果打开显示乱码需要修改编辑器编码为UTF-8。

如需使用GB2312，请自行将[OLED_GB2312](https://github.com/qlqqs/STM32G4-OLED-SSD1306-I2C-HAL/tree/master/Core/Hardware/OLED_GB2312)内的文件替换到[Hardware](https://github.com/qlqqs/STM32G4-OLED-SSD1306-I2C-HAL/tree/master/Core/Hardware)

### 硬件I2C

第一步、STM32CubeMX配置I2C

启用对应的I2C外设，速度模式设置为 `Fast Mode`，其他默认就行。

![](https://imgcdn.qlqq.de/2024/11/17/6739b7ef7c844.png)

第二步、I2C的GPIO标签(User Label)定义分别改成`I2C_SCL`和`I2C_SDA`

![](https://imgcdn.qlqq.de/2024/11/17/6739b8d6536b0.png)

第三步、OLED.h文件里
1. 将 `#define OLED_USE_SW_I2C` 注释掉，将 `#define OLED_USE_HW_I2C` 取消注释
2. 修改红框中对应的定义

![](https://imgcdn.qlqq.de/2024/11/17/6739b94455e9c.png)

### 软件I2C

STM32CubeMX配置，设置两个引脚作为I2C的SCL和SDA信号线，修改IO口的 `User Lable` 分别为`I2C_SCL`和`I2C_SDA``，IO模式设置为开漏输出，默认输出电平高电平，上拉输出，速度设置到最高，如下图所示。改为后点击生成代码。

![](https://imgcdn.qlqq.de/2024/11/17/6739bb8a76c5e.png)

OLED.h文件里，将 `#define OLED_USE_HW_I2C` 注释掉，将 `#define OLED_USE_SW_I2C` 取消注释，如果你用的是别的引脚作为I2C引脚，并且定义了别的名字那就将代码里的 `I2C_SCL` 和 `I2C_SDA` 也改一下。

![](https://imgcdn.qlqq.de/2024/11/17/6739b94455e9c.png)


