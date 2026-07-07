#ifndef __CARD_WRITER_H
#define __CARD_WRITER_H

#include "main.h"
#include "nfc_attendance.h"

/* ================================================================
 * 串口写卡命令协议 (上位机 → 下位机)
 *
 * 帧格式: ASCII文本, 以 '\n' 结尾
 *
 * HDR:<SID(8)>:<TYPE(1)>:<STATUS(1)>\n
 *   写入账户头到 Sector 0 Block 1 (16 字节)
 *
 * AVT:<blk(0-23)>:<32hex>\n
 *   写入头像位图的一个块 (24块 × 16字节 = 384字节 = 48×64/8)
 *
 * INF:<blk(0-14)>:<32hex>\n
 *   写入姓名+部门位图的一个块 (15块 × 16字节 = 240字节)
 *
 * COMMIT\n
 *   提交: 将所有缓冲数据写入卡片扇区
 *
 * CLR\n
 *   清卡: 擦除卡片 Sector 1-13 全部数据
 *
 * 下位机响应:
 *   OK[:<info>]\n  — 成功
 *   ERR:<msg>\n    — 失败
 * ================================================================ */

/* 写卡状态 */
typedef enum {
    CW_IDLE = 0,        /* 空闲 */
    CW_RECEIVING,       /* 正在接收数据 */
    CW_WRITING,         /* 正在写卡 */
    CW_DONE,            /* 写卡完成 */
    CW_ERROR            /* 错误 */
} CwState_t;

/* 初始化写卡模块 */
void CardWriter_Init(void);

/* 处理一行串口命令 (由 UART RX 回调或任务调用) */
void CardWriter_ProcessLine(const char *line);

/* 获取当前写卡状态 */
CwState_t CardWriter_GetState(void);

/* 获取 UART 行缓冲区的命令就绪标志 */
uint8_t CardWriter_IsCmdReady(void);

/* NFC 是否已冻结 (true=写卡模式, 上层应停止刷卡轮询) */
uint8_t CardWriter_IsNfcFrozen(void);

/* 超时检测: 冻结状态下 30s 无命令则自动释放 (由主循环每 1s 调用) */
void CardWriter_CheckTimeout(void);

/* 添加一个字符到行缓冲区 (由 UART RX 中断调用) */
void CardWriter_PutChar(char c);

#endif /* __CARD_WRITER_H */
