# HX32F4嵌入式学习板开源仓库
本仓库示例均要求MDK5.32以上版本、STM32CubeMX6.6.1以上版本

#### 学习板介绍
![输入图片说明](Imgs/Board.png)

HX32F4学习板主要特点：
- 带透明亚克力外壳仅13cmx10cm大小，小巧便携，又称嵌入式“口袋学习板”。
- 核心芯片选用基于Cortex-M4内核的主流高性能MCU，型号STM32F407VET6/VGT6。（HX32F4的国产版本选用引脚兼容的GD32F407VET6或GD32F470VET6）
- 板载DAP下载调试器，仅需一根TYPE-C接口就能完成供电，下载，调试，串口调试。
- 板载嵌入式学习基础资源包括：8个LED、6个独立按键、4位数码管、无源蜂鸣器、麦克风、电容触摸按键，外接16MB SPI FLASH。
- 板载外设接口包括：3.5mm音频输出、ADC、DAC、CAN接口、ESP8266模块接口、HC05蓝牙接口、IIC接口、单总线模块接口、SD卡接口、以太网接口、USB Host和USB Device接口。
- 提供15x2扩展接口，可直插2.4寸LCD触摸液晶屏或作为外设扩展接口，涵盖USART、SPI、IIC、ADC、DAC、定时器等外设引脚，方便进行其他扩展实验。
- 学习板上大部分资源的连接端口都用丝印标注在模块接口或器件旁边，省去了反复查看原理图的时间，方便实验观察。
- 原理图和PCB资料全开放

#### 01 学习板说明手册
![输入图片说明](Imgs/manue.png)

[手册下载](https://gitee.com/zalileo/HX32F4-Board/blob/master/01%20%E5%AD%A6%E4%B9%A0%E6%9D%BF%E8%AF%B4%E6%98%8E%E6%89%8B%E5%86%8C.pdf)

#### 02 学习板开源硬件原理图和PCB
![输入图片说明](Imgs/PCB.png)

[设计文件打包下载](https://gitee.com/zalileo/HX32F4-Board/blob/master/02%20%E5%AD%A6%E4%B9%A0%E6%9D%BF%E7%A1%AC%E4%BB%B6%E5%8E%9F%E7%90%86%E5%9B%BE%E5%92%8CPCB.zip)

#### 03 学习板各功能模块示例工程
[示例工程下载](https://gitee.com/zalileo/HX32F4-Board/tree/master/03%20%E5%AD%A6%E4%B9%A0%E6%9D%BF%E5%90%84%E5%8A%9F%E8%83%BD%E6%A8%A1%E5%9D%97%E7%A4%BA%E4%BE%8B%E5%B7%A5%E7%A8%8B)

#### 04 学习板配套教材
![输入图片说明](Imgs/book.png)

![输入图片说明](Imgs/index.png)

[京东链接](https://item.jd.com/13603919.html)

全书系统介绍了基于ARM Cortex-M体系的嵌入式系统设计，将微控制器技术、RTOS概念、传感器应用、编程技巧和实用方法与实际工程开发技术在STM32F407/GD32F407硬件平台上很好地结合起来，使读者通过本书的学习能迅速了解并掌握基于STM32/GD32的嵌入式系统设计方法和工程开发实用技术，为后续的深入学习和发展打下坚实的理论与实践基础。

教材特色：
- 紧跟嵌入式技术发展，基于图形化配置工具的和多任务系统设计视角介绍嵌入式系统应用设计流程。
- 主要内容基于业内流行的FreeRTOS嵌入式实时系统，多实例演示RTOS的任务管理、优先级、信号、消息和任务通知等基础概念应用方法。
- 应用示例丰富实用，操作讲解详实易懂，所有示例都通过了配套嵌入式平台的硬件验证，有较高的工程实践参考性。
- 实验题目丰富，内容要求难度由浅入深，适合指导教师灵活安排实验项目。
- 详实的嵌入式鸿蒙系统移植教程，涵盖环境搭建和工程创建、移植、编译下载过程完整步骤，帮你从零开始鸿蒙嵌入式应用开发。
- 全书使用工具软件皆为免费、开源或作者自制软件，配套实验板资料全部开放，板载MCU器件也都可用国产MCU替代，可极大降低教学和学习成本。


#### 05 学习板配套教材示例工程
[教材示例实验示例工程下载](https://gitee.com/zalileo/HX32F4-Board/tree/master/05%20%E5%AD%A6%E4%B9%A0%E6%9D%BF%E9%85%8D%E5%A5%97%E6%95%99%E6%9D%90%E7%A4%BA%E4%BE%8B%E4%BB%A3%E7%A0%81)

#### 06 相关工具软件
[工具软件下载](https://gitee.com/zalileo/HX32F4-Board/tree/master/06%20%E7%9B%B8%E5%85%B3%E5%B7%A5%E5%85%B7%E8%BD%AF%E4%BB%B6)

#### 07 相关课件
[本书配套PPT下载](https://gitee.com/zalileo/HX32F4-Board/tree/master/07%20%E7%9B%B8%E5%85%B3%E8%B5%84%E6%96%99/%E6%9C%AC%E4%B9%A6%E9%85%8D%E5%A5%97PPT)

[实验大纲讲义下载](https://gitee.com/zalileo/HX32F4-Board/tree/master/07%20%E7%9B%B8%E5%85%B3%E8%B5%84%E6%96%99)

![输入图片说明](Imgs/PPT1.png)

![输入图片说明](Imgs/PPT2.png)

![输入图片说明](Imgs/PPT3.png)

![输入图片说明](Imgs/PPT4.png)

![输入图片说明](Imgs/KJ1.png)

![输入图片说明](Imgs/KJ2.png)

![输入图片说明](Imgs/KJ3.png)

