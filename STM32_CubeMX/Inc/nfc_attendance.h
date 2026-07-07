#ifndef __NFC_ATTENDANCE_H
#define __NFC_ATTENDANCE_H

#include "main.h"
#include "rc522.h"
#include <string.h>

/* ================================================================
 * NFC 考勤卡数据结构
 * Mifare S50 卡扇区布局:
 *   Sector 1, Block 4: 账户头 (魔数 + 工号)
 *   Sector 1, Block 5: 姓名
 *   Sector 1, Block 6: 部门
 * ================================================================ */

/* 存储扇区和块地址 — 对齐 card_writer.c COMMIT 布局:
 *   S0B1 (block 1): 账户头 (魔数 + 工号 + 卡类别)
 *   S0B2 (block 2): 姓名(8B ASCII) + 部门(8B ASCII)
 */
#define NFC_SECTOR              0
#define NFC_BLOCK_ACCOUNT       1       /* 账户头: 魔数(4B) + 工号(8B) + 卡类别(1B) + 保留(3B) */
#define NFC_BLOCK_NAME          2       /* 姓名(8B) + 部门(8B), 对齐 S0B2 */

/* 扇区校验魔数 */
#define NFC_MAGIC0              0xA5
#define NFC_MAGIC1              0x5A
#define NFC_MAGIC2              0xCC
#define NFC_MAGIC3              0xDD

/* 默认密钥 (出厂新卡) */
#define NFC_DEFAULT_KEY         0xFF

/* 防重复刷卡时间窗口 (毫秒) */
#define NFC_ANTI_REPEAT_MS      0       /* 调试期间关闭防重复, 正式发布改回 60000 */

/* 最大存储的最近刷卡记录数 */
#define NFC_LAST_UID_MAX        4

/* 考勤工作模式 */
typedef enum {
    NFC_ATT_MODE_ENTRY = 0,     /* 入口点 */
    NFC_ATT_MODE_EXIT,          /* 出口点 */
    NFC_ATT_MODE_INOUT          /* 出入口点 */
} NfcAttendanceMode_t;

/* 默认开机模式: 出入口点 */
#define NFC_DEFAULT_ATT_MODE    NFC_ATT_MODE_INOUT

/* ================================================================
 * 数据结构
 * ================================================================ */

/* 刷卡事件类型 */
typedef enum {
    NFC_EVENT_NONE = 0,         /* 无卡 */
    NFC_EVENT_NEW_CARD,         /* 新卡有效刷卡 */
    NFC_EVENT_REPEAT,           /* 重复刷卡 (1分钟内) */
    NFC_EVENT_INVALID,          /* 无效卡 (数据校验失败) */
    NFC_EVENT_READ_ERROR        /* 读卡通信错误 */
} NfcEvent_t;

/* 卡片数据 */
typedef struct {
    uint8_t  uid[5];            /* 卡片 UID (4字节 + 1字节校验) */
    uint8_t  uid_len;           /* UID 长度 */
    char     emp_id[9];         /* 工号 (ASCII, 8字符 + 结束符) */
    char     name[17];          /* 姓名 (GBK, 最多16字符 + 结束符) */
    char     dept[17];          /* 部门 (GBK, 最多16字符 + 结束符) */
    uint8_t  card_type;         /* 卡类别: 0=普通卡, 1=图像卡, 2=管理员卡 */
    uint8_t  data_valid;        /* 扇区数据有效性标志 */
} NfcCardData_t;

/* 防重复记录 */
typedef struct {
    uint8_t  uid[5];            /* 卡片 UID */
    uint32_t last_tick;         /* 最后刷卡时刻 (ms) */
} NfcLastUid_t;

/* ================================================================
 * API 函数声明
 * ================================================================ */

/* 初始化 NFC 考勤模块 */
void NfcCard_Init(void);

/* 轮询寻卡: 返回事件类型，若读到卡则填充 card 数据 */
NfcEvent_t NfcCard_Poll(NfcCardData_t *card);

/* 读取指定扇区的账户数据并做完整性校验 */
uint8_t NfcCard_ReadAccount(NfcCardData_t *card);

/* 检查是否重复刷卡 (1分钟内) */
uint8_t NfcCard_IsRepeat(uint8_t *uid);

/* 读卡上位图数据 (在认证后调用, uid 为卡片序列号) */
uint8_t NfcCard_ReadBitmap(uint8_t *uid, uint8_t blk_start, uint8_t num_blocks, uint8_t *buf);

/* 记录本次刷卡时间 */
void NfcCard_RecordScan(uint8_t *uid);

/* 清除指定 UID 的防重复记录 (写卡成功后调用，允许立即重读) */
void NfcCard_ClearRepeat(uint8_t *uid);

/* 获取当前事件描述字符串 */
const char* NfcEvent_GetString(NfcEvent_t event);

/* 写卡：写入示例人员信息到 Sector 1 Block 4 */
uint8_t NfcCard_WriteSample(void);

/* 清卡：清除 Sector 1 Block 4 全部数据 */
uint8_t NfcCard_ClearCard(void);

#endif /* __NFC_ATTENDANCE_H */
