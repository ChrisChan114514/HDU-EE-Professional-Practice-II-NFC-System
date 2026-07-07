#ifndef __RTC_IF_H
#define __RTC_IF_H

#include "main.h"

/* RTC 时间结构体 */
typedef struct {
    uint8_t year;    /* 00-99 (2000-2099) */
    uint8_t month;   /* 1-12 */
    uint8_t date;    /* 1-31 */
    uint8_t hour;    /* 0-23 */
    uint8_t minute;  /* 0-59 */
    uint8_t second;  /* 0-59 */
    uint8_t weekday; /* 1-7 (Monday=1, Sunday=7) */
} RtcTime_t;

/* 初始化 RTC (LSE 32.768kHz) */
void RTC_Init(void);

/* 获取当前时间 */
void RTC_GetTime(RtcTime_t *t);

/* 设置时间 */
void RTC_SetTime(RtcTime_t *t);

/* 检查 RTC 是否已配置 (上电时间异常检测) */
uint8_t RTC_IsConfigured(void);

/* 格式化时间为字符串 "HH:MM:SS" */
void RTC_FormatTime(char *buf, uint8_t size, RtcTime_t *t);

/* 格式化日期为字符串 "YYYY-MM-DD" */
void RTC_FormatDate(char *buf, uint8_t size, RtcTime_t *t);

/* 格式化日期+时间为 "YYYY-MM-DD HH:MM:SS" */
void RTC_FormatDateTime(char *buf, uint8_t size, RtcTime_t *t);

/* 获取星期中文名称 */
const char* RTC_GetWeekdayCN(uint8_t weekday);

/* 获取星期英文简称 */
const char* RTC_GetWeekdayEN(uint8_t weekday);

/* 根据年月日计算星期 (1=Mon ... 7=Sun) */
uint8_t RTC_CalcWeekday(uint8_t year, uint8_t month, uint8_t date);

#endif /* __RTC_IF_H */
