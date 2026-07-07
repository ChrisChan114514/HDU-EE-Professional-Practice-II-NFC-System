/**
 * rtc_if.c — STM32F407 RTC 寄存器级直接驱动
 *
 * 使用 LSE 32.768kHz 外部晶振，无 HAL RTC 依赖。
 * 参考: RM0090 Reference Manual, Section 26 (RTC)
 */

#include "rtc_if.h"
#include <stdio.h>

/* RTC 备份域标记地址 (BKP_DR0) */
#define RTC_BKP_BASE    (0x40002850UL)
#define RTC_BKP_DR0     (*(__IO uint32_t *)(RTC_BKP_BASE + 0x04))
#define RTC_CONFIG_MAGIC  0xA5A5

/* RTC 是否已配置 */
static uint8_t rtc_configured = 0;

/* ---- 内部辅助 ---- */
static uint8_t RTC_Bin2BCD(uint8_t bin) { return ((bin / 10) << 4) | (bin % 10); }

/* 根据年月日计算星期 (Zeller公式, 返回 1=Mon ... 7=Sun) */
uint8_t RTC_CalcWeekday(uint8_t year, uint8_t month, uint8_t date)
{
    int y = 2000 + year;
    int m = month;
    int d = date;
    if (m < 3) { m += 12; y--; }
    int h = (d + 2*m + 3*(m+1)/5 + y + y/4 - y/100 + y/400 + 1) % 7;
    return (h == 0) ? 7 : (uint8_t)h;
}

/* ================================================================
 * RTC 初始化 (寄存器级)
 *
 * 步骤:
 *   1. 使能 PWR 时钟, 允许备份域访问
 *   2. 启用 LSE, 等待就绪
 *   3. 选择 LSE 为 RTC 时钟源
 *   4. 使能 RTC 时钟
 *   5. 进入初始化模式, 配置预分频器 (1Hz输出)
 *   6. 退出初始化模式
 * ================================================================ */
void RTC_Init(void)
{
    uint32_t tickstart;

    /* ---- 1. 使能 PWR 时钟 + 备份域访问 ---- */
    SET_BIT(RCC->APB1ENR, RCC_APB1ENR_PWREN);
    (void)RCC->APB1ENR;  /* 延迟保证使能生效 */
    SET_BIT(PWR->CR, PWR_CR_DBP);

    /* ---- 2. 启用 LSE ---- */
    SET_BIT(RCC->BDCR, RCC_BDCR_LSEON);

    /* 等待 LSE 就绪 (最多2秒) */
    tickstart = HAL_GetTick();
    while (READ_BIT(RCC->BDCR, RCC_BDCR_LSERDY) == 0U) {
        if ((HAL_GetTick() - tickstart) > 2000U) {
            /* LSE 超时, 尝试 LSI */
            printf("[RTC] LSE timeout, using LSI\r\n");
            CLEAR_BIT(RCC->BDCR, RCC_BDCR_LSEON);
            SET_BIT(RCC->CSR, RCC_CSR_LSION);
            tickstart = HAL_GetTick();
            while (READ_BIT(RCC->CSR, RCC_CSR_LSIRDY) == 0U) {
                if ((HAL_GetTick() - tickstart) > 500U) {
                    printf("[RTC] LSI also failed!\r\n");
                    return;
                }
            }
            /* 选择 LSI 为 RTC 时钟 (RTCSEL = 10 for LSI on F4) */
            SET_BIT(RCC->BDCR, RCC_BDCR_RTCSEL_1);  /* 10 = LSI */
            CLEAR_BIT(RCC->BDCR, RCC_BDCR_RTCSEL_0);
            goto rtc_enable;
        }
    }

    /* ---- 3. 选择 LSE 为 RTC 时钟源 (RTCSEL=01) ---- */
    SET_BIT(RCC->BDCR, RCC_BDCR_RTCSEL_0);  /* 01 = LSE */
    CLEAR_BIT(RCC->BDCR, RCC_BDCR_RTCSEL_1);

rtc_enable:
    /* ---- 4. 使能 RTC 时钟 ---- */
    SET_BIT(RCC->BDCR, RCC_BDCR_RTCEN);

    /* ---- 5. 进入 RTC 初始化模式 ---- */
    RTC->WPR = 0xCA;  /* 解锁写保护 */
    RTC->WPR = 0x53;

    /* 进入初始化模式 */
    SET_BIT(RTC->ISR, RTC_ISR_INIT);
    tickstart = HAL_GetTick();
    while (READ_BIT(RTC->ISR, RTC_ISR_INITF) == 0U) {
        if ((HAL_GetTick() - tickstart) > 1000U) {
            printf("[RTC] INITF timeout\r\n");
            return;
        }
    }

    /* 配置预分频器:
     *   LSE=32768Hz → AsyncPrediv=127, SyncPrediv=255 → 1Hz
     *   LSI≈32000Hz → AsyncPrediv=124, SyncPrediv=255 → 1Hz
     */
    if (READ_BIT(RCC->BDCR, RCC_BDCR_RTCSEL_0) != 0U) {
        /* LSE */
        MODIFY_REG(RTC->PRER, RTC_PRER_PREDIV_A, (127U << RTC_PRER_PREDIV_A_Pos));
    } else {
        /* LSI */
        MODIFY_REG(RTC->PRER, RTC_PRER_PREDIV_A, (124U << RTC_PRER_PREDIV_A_Pos));
    }
    MODIFY_REG(RTC->PRER, RTC_PRER_PREDIV_S, (255U << RTC_PRER_PREDIV_S_Pos));

    /* 24小时制 */
    CLEAR_BIT(RTC->CR, RTC_CR_FMT);

    /* ---- 6. 退出初始化模式 ---- */
    CLEAR_BIT(RTC->ISR, RTC_ISR_INIT);

    /* 锁定写保护 */
    RTC->WPR = 0xFF;

    /* 检查备份域标记 */
    if (RTC_BKP_DR0 != RTC_CONFIG_MAGIC) {
        rtc_configured = 0;
        printf("[RTC] First power-on, need time config\r\n");
    } else {
        rtc_configured = 1;
        printf("[RTC] Already configured\r\n");
    }
}

/* ================================================================
 * 获取当前时间
 * 注意: CMSIS RTC_TR/RTC_DR 掩码是单个BCD数字位 (tens/units分离)
 * ================================================================ */
void RTC_GetTime(RtcTime_t *t)
{
    uint32_t tr, dr;
    uint8_t tens, units;

    if (t == NULL) return;

    /* 等待 RSF (寄存器同步标志) */
    while (READ_BIT(RTC->ISR, RTC_ISR_RSF) == 0U) { }

    tr = RTC->TR;
    dr = RTC->DR;

    /* 小时: HT(21:20) + HU(19:16) */
    tens  = (uint8_t)((tr & RTC_TR_HT_Msk)  >> RTC_TR_HT_Pos);
    units = (uint8_t)((tr & RTC_TR_HU_Msk)  >> RTC_TR_HU_Pos);
    t->hour = tens * 10 + units;

    /* 分钟: MNT(14:12) + MNU(11:8) */
    tens  = (uint8_t)((tr & RTC_TR_MNT_Msk) >> RTC_TR_MNT_Pos);
    units = (uint8_t)((tr & RTC_TR_MNU_Msk) >> RTC_TR_MNU_Pos);
    t->minute = tens * 10 + units;

    /* 秒: ST(6:4) + SU(3:0) */
    tens  = (uint8_t)((tr & RTC_TR_ST_Msk)  >> RTC_TR_ST_Pos);
    units = (uint8_t)((tr & RTC_TR_SU_Msk)  >> RTC_TR_SU_Pos);
    t->second = tens * 10 + units;

    /* 日: DT(5:4) + DU(3:0) */
    tens  = (uint8_t)((dr & RTC_DR_DT_Msk)  >> RTC_DR_DT_Pos);
    units = (uint8_t)((dr & RTC_DR_DU_Msk)  >> RTC_DR_DU_Pos);
    t->date = tens * 10 + units;

    /* 月: MT(12) + MU(11:8) */
    tens  = (uint8_t)((dr & RTC_DR_MT_Msk)  >> RTC_DR_MT_Pos);
    units = (uint8_t)((dr & RTC_DR_MU_Msk)  >> RTC_DR_MU_Pos);
    t->month = tens * 10 + units;

    /* 年: YT(23:20) + YU(19:16) */
    tens  = (uint8_t)((dr & RTC_DR_YT_Msk)  >> RTC_DR_YT_Pos);
    units = (uint8_t)((dr & RTC_DR_YU_Msk)  >> RTC_DR_YU_Pos);
    t->year = tens * 10 + units;

    /* 星期 */
    t->weekday = (uint8_t)((dr & RTC_DR_WDU_Msk) >> RTC_DR_WDU_Pos);

    /* 清除 RSF 标志以便下次同步 */
    CLEAR_BIT(RTC->ISR, RTC_ISR_RSF);
}

/* ================================================================
 * 设置时间
 * RTC_TR/DR 寄存器每位对应一个BCD数字 (tens/units分离写入)
 * ================================================================ */
void RTC_SetTime(RtcTime_t *t)
{
    uint32_t tr, dr;
    uint8_t bcd;

    if (t == NULL) return;

    /* 计算星期 */
    t->weekday = RTC_CalcWeekday(t->year, t->month, t->date);

    /* 解锁写保护 */
    RTC->WPR = 0xCA;
    RTC->WPR = 0x53;

    /* 进入初始化模式 */
    SET_BIT(RTC->ISR, RTC_ISR_INIT);
    while (READ_BIT(RTC->ISR, RTC_ISR_INITF) == 0U) { }

    /* 设置时间寄存器 TR (小时/分钟/秒, 各占8位BCD) */
    tr = 0;
    bcd = RTC_Bin2BCD(t->hour);
    tr |= (uint32_t)(bcd >> 4) << RTC_TR_HT_Pos;   /* 小时十位 */
    tr |= (uint32_t)(bcd & 0xF) << RTC_TR_HU_Pos;  /* 小时个位 */

    bcd = RTC_Bin2BCD(t->minute);
    tr |= (uint32_t)(bcd >> 4) << RTC_TR_MNT_Pos;  /* 分钟十位 */
    tr |= (uint32_t)(bcd & 0xF) << RTC_TR_MNU_Pos; /* 分钟个位 */

    bcd = RTC_Bin2BCD(t->second);
    tr |= (uint32_t)(bcd >> 4) << RTC_TR_ST_Pos;   /* 秒十位 */
    tr |= (uint32_t)(bcd & 0xF) << RTC_TR_SU_Pos;  /* 秒个位 */
    RTC->TR = tr;

    /* 设置日期寄存器 DR (年/月/日, 各占8位BCD) */
    dr = 0;
    bcd = RTC_Bin2BCD(t->year);
    dr |= (uint32_t)(bcd >> 4) << RTC_DR_YT_Pos;   /* 年十位 */
    dr |= (uint32_t)(bcd & 0xF) << RTC_DR_YU_Pos;  /* 年个位 */

    bcd = RTC_Bin2BCD(t->month);
    dr |= (uint32_t)(bcd >> 4) << RTC_DR_MT_Pos;   /* 月十位 */
    dr |= (uint32_t)(bcd & 0xF) << RTC_DR_MU_Pos;  /* 月个位 */

    bcd = RTC_Bin2BCD(t->date);
    dr |= (uint32_t)(bcd >> 4) << RTC_DR_DT_Pos;   /* 日十位 */
    dr |= (uint32_t)(bcd & 0xF) << RTC_DR_DU_Pos;  /* 日个位 */

    dr |= (uint32_t)(t->weekday) << RTC_DR_WDU_Pos;
    RTC->DR = dr;

    /* 退出初始化模式 */
    CLEAR_BIT(RTC->ISR, RTC_ISR_INIT);

    /* 锁定写保护 */
    RTC->WPR = 0xFF;

    /* 写入备份域标记 */
    RTC_BKP_DR0 = RTC_CONFIG_MAGIC;
    rtc_configured = 1;
}

/* ================================================================
 * 检查 RTC 是否已配置
 * ================================================================ */
uint8_t RTC_IsConfigured(void)
{
    return rtc_configured;
}

/* ================================================================
 * 格式化时间 "HH:MM:SS"
 * ================================================================ */
void RTC_FormatTime(char *buf, uint8_t size, RtcTime_t *t)
{
    if (buf == NULL || t == NULL) return;
    snprintf(buf, size, "%02d:%02d:%02d", t->hour, t->minute, t->second);
}

/* ================================================================
 * 格式化日期 "YYYY-MM-DD"
 * ================================================================ */
void RTC_FormatDate(char *buf, uint8_t size, RtcTime_t *t)
{
    if (buf == NULL || t == NULL) return;
    snprintf(buf, size, "20%02d-%02d-%02d", t->year, t->month, t->date);
}

/* ================================================================
 * 格式化日期+时间 "YYYY-MM-DD HH:MM:SS"
 * ================================================================ */
void RTC_FormatDateTime(char *buf, uint8_t size, RtcTime_t *t)
{
    if (buf == NULL || t == NULL) return;
    snprintf(buf, size, "20%02d-%02d-%02d %02d:%02d:%02d",
             t->year, t->month, t->date,
             t->hour, t->minute, t->second);
}

/* ================================================================
 * 获取星期中文名称
 * ================================================================ */
const char* RTC_GetWeekdayCN(uint8_t weekday)
{
    switch (weekday) {
        case 1: return "周一";
        case 2: return "周二";
        case 3: return "周三";
        case 4: return "周四";
        case 5: return "周五";
        case 6: return "周六";
        case 7: return "周日";
        default: return "---";
    }
}

/* ================================================================
 * 获取星期英文简称
 * ================================================================ */
const char* RTC_GetWeekdayEN(uint8_t weekday)
{
    switch (weekday) {
        case 1: return "Mon.";
        case 2: return "Tue.";
        case 3: return "Wed.";
        case 4: return "Thu.";
        case 5: return "Fri.";
        case 6: return "Sat.";
        case 7: return "Sun.";
        default: return "---";
    }
}
