#ifndef __OLED_UI_H
#define __OLED_UI_H

#include "main.h"
#include "nfc_attendance.h"
#include "rtc_if.h"

/* OLED 界面状态 */
typedef enum {
    UI_BOOT = 0,        /* 启动画面 */
    UI_CLOCK,           /* 时钟待机界面 */
    UI_ATTENDANCE_OK,   /* 考勤成功界面 */
    UI_ATTENDANCE_FAIL, /* 考勤失败界面 (无效卡) */
    UI_ATTENDANCE_BLANK,/* 空白卡界面 */
    UI_ATTENDANCE_REPEAT,/* 重复刷卡提示 */
    UI_TIME_SET,        /* 时间设置界面 */
} UiState_t;

/* 时间设置界面光标位置 */
typedef enum {
    TS_HOUR = 0,
    TS_MINUTE,
    TS_DATE,
    TS_MONTH,
    TS_YEAR,
    TS_CONFIRM,
    TS_MAX
} TimeSetField_t;

/* 考勤结果展示数据 */
typedef struct {
    char     emp_id[9];      /* 工号 */
    char     name[17];       /* 姓名 (GBK) */
    char     dept[17];       /* 部门 (GBK) */
    uint8_t  card_type;      /* 卡类别: 0=普通卡, 1=图像卡, 2=管理员卡 */
    char     uid_hex[9];     /* 卡片UID hex (用于读取头像) */
    RtcTime_t check_time;    /* 打卡时间 */
    char     time_str[20];   /* 格式化打卡时间 */
} AttendanceInfo_t;

/* 考勤结果分页 */
typedef enum {
    ATT_PAGE_ID_TIME = 0,   /* 第1页: 工号+时间+卡类别 */
    ATT_PAGE_ID_NAME,       /* 第2页: 姓名+部门位图 (合并) */
    ATT_PAGE_AVATAR,        /* 第3页: 头像位图 */
    ATT_PAGE_MAX
} AttPage_t;

/* ---- OLED UI API ---- */

/* 初始化 UI 模块 (在 GUI_Init 之后调用) */
void OLED_UI_Init(void);

/* 显示启动画面 */
void OLED_UI_ShowBoot(void);

/* 显示时钟待机界面 */
void OLED_UI_ShowClock(RtcTime_t *t);

/* 设置/获取待机界面显示的考勤模式 */
void OLED_UI_SetAttendanceMode(NfcAttendanceMode_t mode);
NfcAttendanceMode_t OLED_UI_GetAttendanceMode(void);

/* 设置待机界面右侧身份状态 (0=NORMAL, 1=ADMIN) */
void OLED_UI_SetAdminStatus(uint8_t is_admin);

/* 显示考勤成功界面 (有效刷卡) */
void OLED_UI_ShowAttendanceOk(AttendanceInfo_t *info);

/* 显示写卡冻结界面 (NFC+W+START 握手后) */
void OLED_UI_ShowWriting(void);

/* 显示考勤失败界面 (刷卡失败) */
void OLED_UI_ShowAttendanceFail(const char *reason);

/* 显示时间设置界面 */
void OLED_UI_ShowTimeSet(RtcTime_t *t, TimeSetField_t cursor);

/* 获取当前 UI 状态 */
UiState_t OLED_UI_GetState(void);

/* 设置 UI 状态 */
void OLED_UI_SetState(UiState_t state);

/* 构建考勤信息 */
void OLED_UI_BuildAttendanceInfo(AttendanceInfo_t *info, NfcCardData_t *card, RtcTime_t *t);

/* 从卡片读取头像+姓名位图到内部缓冲 (在 BuildAttendanceInfo 之后、ShowAttendanceOk 之前调用) */
void OLED_UI_LoadBitmaps(uint8_t *uid, uint8_t card_type);

/* 检查考勤界面显示超时 (返回1=超时, 应返回时钟) */
uint8_t OLED_UI_CheckAttendanceTimeout(void);

#endif /* __OLED_UI_H */
