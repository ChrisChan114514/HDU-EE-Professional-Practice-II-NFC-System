#include "oled_ui.h"
#include "GUI.h"
#include "ssd1306.h"
#include <stdio.h>
#include <string.h>

/* 外部字体声明 */
extern GUI_FLASH const GUI_FONT GUI_FontHZ_FangSong_16;
extern GUI_FLASH const GUI_FONT GUI_FontHZ_FangSong_32;
extern const uint8_t boot_screen_bmp[1024];

/* ================================================================
 * 卡片位图缓冲 (COMMIT 写入卡片的位图, 刷卡后读出显示)
 *   头像: 48×64 = 384B, 姓名: 80×16 = 160B, 部门: 80×16 = 160B
 *   C# BitmapRenderer 编码: MSB-first 1bpp, 与 GUI_DrawBitmap 兼容
 * ================================================================ */
static uint8_t avatar_buf[384];     /* 头像 48×64 */
static uint8_t nameimg_buf[160];    /* 姓名 80×16 */
static uint8_t deptimg_buf[160];    /* 部门 80×16 */
static uint8_t avatar_loaded = 0;   /* 头像是否已从卡读取 */
static uint8_t nameimg_loaded = 0;  /* 姓名位图是否已从卡读取 */
static uint8_t deptimg_loaded = 0;  /* 部门位图是否已从卡读取 */
static const uint8_t avatar_bitmap_16x16[] = {
    0x00, 0x00, /* ................ */
    0x07, 0xE0, /* .....######..... */
    0x08, 0x10, /* ....#......#.... */
    0x10, 0x08, /* ...#........#... */
    0x10, 0x08, /* ...#........#... */
    0x10, 0x08, /* ...#........#... */
    0x08, 0x10, /* ....#......#.... */
    0x07, 0xE0, /* .....######..... */
    0x01, 0x80, /* .......##....... */
    0x03, 0xC0, /* ......####...... */
    0x07, 0xE0, /* .....######..... */
    0x0F, 0xF0, /* ....########.... */
    0x0F, 0xF0, /* ....########.... */
    0x0F, 0xF0, /* ....########.... */
    0x0F, 0xF0, /* ....########.... */
    0x00, 0x00, /* ................ */
};

/* 简易位图结构 */
static const GUI_BITMAP bm_avatar = {
    16,     /* XSize */
    16,     /* YSize */
    2,      /* BytesPerLine */
    8,      /* BitsPerPixel */
    avatar_bitmap_16x16,
    NULL
};

/* ================================================================
 * 从卡片读取头像+姓名位图到内部缓冲
 * card_type=0(普通卡)无位图, 直接跳过
 * ================================================================ */
void OLED_UI_LoadBitmaps(uint8_t *uid, uint8_t card_type)
{
    avatar_loaded = 0;
    nameimg_loaded = 0;
    deptimg_loaded = 0;

    if (card_type == 0) return;  /* 普通卡无位图 */

    /* 读姓名位图: Sectors 9~11, 每扇区3数据块=144B (160B中前144B)
     *   必须分扇区: 扇区间有trailer(39,43), 连续读会失败 */
    if (NfcCard_ReadBitmap(uid, 36, 3, nameimg_buf) &&       /* S9: B36-38 */
        NfcCard_ReadBitmap(uid, 40, 3, nameimg_buf + 48) &&  /* S10: B40-42 */
        NfcCard_ReadBitmap(uid, 44, 3, nameimg_buf + 96)) {  /* S11: B44-46 */
        nameimg_loaded = 1;
    }

    /* 读部门位图: Sectors 13~15 (各3块×3扇区=144B) + S0B2 (16B) = 160B */
    if (NfcCard_ReadBitmap(uid, 52, 3, deptimg_buf) &&      /* S13: B52-54 */
        NfcCard_ReadBitmap(uid, 56, 3, deptimg_buf + 48) && /* S14: B56-58 */
        NfcCard_ReadBitmap(uid, 60, 3, deptimg_buf + 96) && /* S15: B60-62 */
        NfcCard_ReadBitmap(uid, 2,  1, deptimg_buf + 144)) {/* S0B2         */
        deptimg_loaded = 1;
    }

    /* 读头像位图: Sectors 1~8, 每扇区3数据块=384B
     *   分扇区: trailer在B7,11,15,19,23,27,31 */
    if (NfcCard_ReadBitmap(uid,  4, 3, avatar_buf) &&        /* S1: B4-6   */
        NfcCard_ReadBitmap(uid,  8, 3, avatar_buf + 48) &&   /* S2: B8-10  */
        NfcCard_ReadBitmap(uid, 12, 3, avatar_buf + 96) &&   /* S3: B12-14 */
        NfcCard_ReadBitmap(uid, 16, 3, avatar_buf + 144) &&  /* S4: B16-18 */
        NfcCard_ReadBitmap(uid, 20, 3, avatar_buf + 192) &&  /* S5: B20-22 */
        NfcCard_ReadBitmap(uid, 24, 3, avatar_buf + 240) &&  /* S6: B24-26 */
        NfcCard_ReadBitmap(uid, 28, 3, avatar_buf + 288) &&  /* S7: B28-30 */
        NfcCard_ReadBitmap(uid, 32, 3, avatar_buf + 336)) {  /* S8: B32-34 */
        avatar_loaded = 1;
    }
}

/* ================================================================
 * 模块全局状态
 * ================================================================ */
static UiState_t ui_state = UI_BOOT;
static uint32_t  ui_state_tick = 0;    /* 状态切换时刻 (ms) */
static NfcAttendanceMode_t att_mode = NFC_DEFAULT_ATT_MODE;
static uint8_t admin_status = 0;

/* 考勤结果分页轮播 */
static AttPage_t        att_page = ATT_PAGE_ID_TIME;
static AttendanceInfo_t att_cache;      /* 缓存当前考勤信息, 供页面切换 */
static uint32_t         att_page_tick = 0;

/* 考勤每页持续时间: 1.5秒 */
#define ATT_PAGE_DURATION_MS  1500

/* 考勤总界面超时 (最多4页 × 1.5s + 1s余量 = 7s) */
#define ATT_TOTAL_TIMEOUT_MS  5500

/* 重复刷卡提示持续时间: 1.5秒 */
#define UI_REPEAT_DURATION_MS      1500

/* ================================================================
 * 初始化 UI 模块
 * 默认开机模式: 出入口点 (NFC_ATT_MODE_INOUT = NFC_DEFAULT_ATT_MODE)
 * ================================================================ */
void OLED_UI_Init(void)
{
    ui_state = UI_BOOT;
    ui_state_tick = 0;
    att_mode = NFC_DEFAULT_ATT_MODE;   /* 出入口点 (开机默认) */
    admin_status = 0;
    printf("[UI] Default attendance mode: INOUT\r\n");
}

/* ================================================================
 * 显示启动画面 (128x64 全屏位图, 不使用字库)
 * Python gen_boot_screen.py 生成: 课程+项目+双Logo+学号姓名
 * ================================================================ */
void OLED_UI_ShowBoot(void)
{
    GUI_BITMAP bm;
    GUI_Clear();

    bm.XSize = 128; bm.YSize = 64;
    bm.BytesPerLine = 16;   /* 128/8 */
    bm.BitsPerPixel = 8;    /* 1bpp byte-aligned */
    bm.pData = boot_screen_bmp;
    bm.pPal = NULL;
    GUI_DrawBitmap(&bm, 0, 0);

    GUI_Update();
    ui_state = UI_BOOT;
}

void OLED_UI_SetAttendanceMode(NfcAttendanceMode_t mode)
{
    if (mode > NFC_ATT_MODE_INOUT) {
        mode = NFC_DEFAULT_ATT_MODE;
    }
    att_mode = mode;
}

NfcAttendanceMode_t OLED_UI_GetAttendanceMode(void)
{
    return att_mode;
}

void OLED_UI_SetAdminStatus(uint8_t is_admin)
{
    admin_status = is_admin ? 1 : 0;
}

static const char *get_mode_label(void)
{
    switch (att_mode) {
        case NFC_ATT_MODE_ENTRY:
            return "ENTRY";
        case NFC_ATT_MODE_EXIT:
            return "EXIT";
        default:
            return "INOUT";
    }
}

static const char *get_admin_label(void)
{
    return admin_status ? "ADMIN" : "NORMAL";
}

/* ================================================================
 * 显示时钟待机界面 (128x64)
 *
 *   y= 4: HH:MM:SS   (16px, 居中)
 *   y=24: YYYY/MM/DD Ddd. (16px)
 *   y=44: ENTRY/EXIT/INOUT 左对齐, NORMAL/ADMIN 右对齐
 * ================================================================ */
void OLED_UI_ShowClock(RtcTime_t *t)
{
    char buf[32];
    const char *right_label;
    uint8_t right_x;

    GUI_Clear();

    GUI_SetFont(&GUI_FontHZ_FangSong_16);

    /* ---- 第1行: 时间 HH:MM:SS ---- */
    if (t != NULL) {
        snprintf(buf, sizeof(buf), "%02d:%02d:%02d", t->hour, t->minute, t->second);
    } else {
        snprintf(buf, sizeof(buf), "--:--:--");
    }
    GUI_DispStringAt(buf, 32, 4);

    /* ---- 第2行: 日期 YYYY/MM/DD + 星期 ---- */
    if (t != NULL) {
        uint8_t wd = RTC_CalcWeekday(t->year, t->month, t->date);
        snprintf(buf, sizeof(buf), "20%02d/%02d/%02d %s",
                 t->year, t->month, t->date, RTC_GetWeekdayEN(wd));
    } else {
        snprintf(buf, sizeof(buf), "----/--/-- ---");
    }
    GUI_DispStringAt(buf, 4, 24);

    /* ---- 第3行: 左侧考勤模式, 右侧身份状态 ---- */
    GUI_DispStringAt(get_mode_label(), 0, 44);
    right_label = get_admin_label();
    right_x = admin_status ? 88 : 80;  /* ADMIN=5 chars, NORMAL=6 chars */
    GUI_DispStringAt(right_label, right_x, 44);

    GUI_Update();
    ui_state = UI_CLOCK;
}

/* ================================================================
 * NFC 写卡冻结界面 (128x64)
 *   y=16: "Writing NFC" (32px)
 *   y=50: "Do not remove" (16px)
 * ================================================================ */
void OLED_UI_ShowWriting(void)
{
    GUI_Clear();
    GUI_SetFont(&GUI_FontHZ_FangSong_32);
    GUI_DispStringAt("Writing", 8, 4);
    GUI_SetFont(&GUI_FontHZ_FangSong_16);
    GUI_DispStringAt("NFC  Do not remove", 0, 40);
    GUI_Update();
    /* 不改变 ui_state — 写卡完成后时钟刷新会恢复 */
}

/* ================================================================
 * 考勤 Page1: 工号(大字) + 卡类别 + 打卡时间
 *   128x64: y=0 ID(32px), y=34 卡类别(16px), y=50 时间(16px)
 * ================================================================ */
static void show_page1(const AttendanceInfo_t *info)
{
    char buf[32];
    const char *type_str;

    GUI_Clear();
    GUI_SetFont(&GUI_FontHZ_FangSong_32);

    /* 工号 (大字) */
    if (info->emp_id[0] != '\0')
        snprintf(buf, sizeof(buf), "%s", info->emp_id);
    else
        snprintf(buf, sizeof(buf), "--------");
    GUI_DispStringAt(buf, 0, 0);

    /* 卡类别 (16px, 英文缩写不超过128px宽度) */
    GUI_SetFont(&GUI_FontHZ_FangSong_16);
    switch (info->card_type) {
        case 2: type_str = "Admin Card"; break;
        case 1: type_str = "Photo Card"; break;
        default: type_str = "NormalCard"; break;
    }
    GUI_DispStringAt(type_str, 0, 34);

    /* 打卡时间 */
    GUI_SetFont(&GUI_FontHZ_FangSong_16);
    if (info->time_str[0] != '\0') {
        char *sp = strchr(info->time_str, ' ');
        snprintf(buf, sizeof(buf), "%s", sp ? sp + 1 : info->time_str);
    } else {
        snprintf(buf, sizeof(buf), "--:--:--");
    }
    GUI_DispStringAt(buf, 0, 50);

    GUI_Update();
    att_page = ATT_PAGE_ID_TIME;
    att_page_tick = HAL_GetTick();
}

/* ================================================================
 * 考勤 Page2: 姓名位图(上) + 部门位图(下), 各80×16 居中
 *   128x64: y=4 姓名, y=36 部门
 * ================================================================ */
static void show_page2(const AttendanceInfo_t *info)
{
    GUI_BITMAP bm;
    (void)info;

    GUI_Clear();

    if (nameimg_loaded) {
        bm.XSize = 80; bm.YSize = 16;
        bm.BytesPerLine = 10; bm.BitsPerPixel = 8;
        bm.pData = nameimg_buf; bm.pPal = NULL;
        GUI_DrawBitmap(&bm, (128 - 80) / 2, 4);
    }
    if (deptimg_loaded) {
        bm.XSize = 80; bm.YSize = 16;
        bm.BytesPerLine = 10; bm.BitsPerPixel = 8;
        bm.pData = deptimg_buf; bm.pPal = NULL;
        GUI_DrawBitmap(&bm, (128 - 80) / 2, 36);
    }
    if (!nameimg_loaded && !deptimg_loaded) {
        GUI_SetFont(&GUI_FontHZ_FangSong_16);
        GUI_DispStringAt("(no images)", 20, 24);
    }

    GUI_Update();
    att_page = ATT_PAGE_ID_NAME;
    att_page_tick = HAL_GetTick();
}

/* ================================================================
 * 考勤 Page3: 头像位图 (48×64 居中)
 *   128x64: 头像 48×64 居中 x=40,y=0
 * ================================================================ */
static void show_page3(const AttendanceInfo_t *info)
{
    (void)info;
    GUI_BITMAP bm;

    GUI_Clear();

    if (avatar_loaded) {
        bm.XSize = 48; bm.YSize = 64;
        bm.BytesPerLine = 6;   /* 48/8 */
        bm.BitsPerPixel = 8;   /* 1bpp byte-aligned */
        bm.pData = avatar_buf;
        bm.pPal = NULL;
        GUI_DrawBitmap(&bm, (128 - 48) / 2, 0);
    } else {
        GUI_SetFont(&GUI_FontHZ_FangSong_16);
        GUI_DispStringAt("No Avatar", 28, 24);
    }

    GUI_Update();
    att_page = ATT_PAGE_AVATAR;
    att_page_tick = HAL_GetTick();
}

/* ================================================================
 * 显示考勤成功界面 — 启动三页轮播
 * ================================================================ */
void OLED_UI_ShowAttendanceOk(AttendanceInfo_t *info)
{
    if (info == NULL) return;

    /* 缓存考勤信息, 供后续页面切换使用 */
    memcpy(&att_cache, info, sizeof(AttendanceInfo_t));

    /* 普通卡无头像, 跳过第3页 (预标记) */
    show_page1(info);

    ui_state = UI_ATTENDANCE_OK;
    ui_state_tick = HAL_GetTick();
}

/* ================================================================
 * 显示考勤失败界面 (128x64)
 *
 *   y=8:  "     X      " (32px, 大X标记)
 *   y=40: "刷卡失败!"    (16px)
 *   y=56: "请重试..."    (16px, 底部) — wait 56+16=72>64
 *
 * 修正: 只用3行
 *   y=8:  "     X      " (32px 大X)
 *   y=42: "刷卡失败 请重试"(16px)
 * ================================================================ */
void OLED_UI_ShowAttendanceFail(const char *reason)
{
    (void)reason;  /* 空间有限, 统一显示失败文字 */

    GUI_Clear();

    /* 大 X 标记 (y=8..39) */
    GUI_SetFont(&GUI_FontHZ_FangSong_32);
    GUI_DispStringAt("X", 48, 8);

    /* 失败文字 (y=42..57) */
    GUI_SetFont(&GUI_FontHZ_FangSong_16);
    if (reason != NULL && reason[0] != '\0') {
        GUI_DispStringAt(reason, 0, 42);
    } else {
        GUI_DispStringAt("刷卡失败 请重试", 4, 42);
    }

    GUI_Update();
    ui_state = UI_ATTENDANCE_FAIL;
    ui_state_tick = HAL_GetTick();
}

/* ================================================================
 * 显示时间设置界面 (128x64)
 *
 *   y=0:  "HH : MM : SS" (16px, 时间行)
 *   y=18: "20YY - MM - DD" (16px, 日期行, 年用4位20xx)
 *   y=36: "    Wed.      " (16px, 星期预览)
 *   y=54: "+  -   >  OK " (8px ASCII, 按键提示)
 *
 * 光标字段顺序: 时→分→日→月→年→确认
 * ================================================================ */
void OLED_UI_ShowTimeSet(RtcTime_t *t, TimeSetField_t cursor)
{
    char buf[32];

    if (t == NULL) return;

    GUI_Clear();

    /* 时间行 (y=0): "HH : MM : SS" */
    GUI_SetFont(&GUI_FontHZ_FangSong_16);
    snprintf(buf, sizeof(buf), "%02d : %02d : %02d",
             t->hour, t->minute, t->second);
    GUI_DispStringAt(buf, 0, 0);

    /* 日期行 (y=18): "20YY - MM - DD" */
    snprintf(buf, sizeof(buf), "20%02d - %02d - %02d",
             t->year, t->month, t->date);
    GUI_DispStringAt(buf, 0, 18);

    /* 星期预览 (y=36) */
    {
        uint8_t wd = RTC_CalcWeekday(t->year, t->month, t->date);
        snprintf(buf, sizeof(buf), "    %s", RTC_GetWeekdayEN(wd));
        GUI_DispStringAt(buf, 0, 36);
    }

    /* 按键提示 (y=54, 8px ASCII) */
    GUI_SetFont(&GUI_Font8_ASCII);
    GUI_DispStringAt("+   -   >   OK", 8, 54);

    /* 光标下划线:
     * 时间行: "HH"@x=0, "MM"@x=48; 日期行: "20YY"的YY@x=32, "MM"@x=72, "DD"@x=112
     * 确认: "OK"@x=104 (8px ASCII行) */
    {
        uint8_t cx, cy;

        switch (cursor) {
            case TS_HOUR:
                cx = 0;  cy = 14;  break;  /* HH */
            case TS_MINUTE:
                cx = 48; cy = 14;  break;  /* MM (时间) */
            case TS_DATE:
                cx = 112; cy = 32; break;  /* DD */
            case TS_MONTH:
                cx = 72;  cy = 32; break;  /* MM (日期) */
            case TS_YEAR:
                cx = 32;  cy = 32; break;  /* YY (在 20YY 中的后两位) */
            case TS_CONFIRM:
                cx = 104; cy = 62; break;  /* OK */
            default:
                return;
        }
        GUI_DrawHLine(cy, cx, cx + 16);
    }

    GUI_Update();
    ui_state = UI_TIME_SET;
}

/* ================================================================
 * 获取/设置 UI 状态
 * ================================================================ */
UiState_t OLED_UI_GetState(void)
{
    return ui_state;
}

void OLED_UI_SetState(UiState_t state)
{
    ui_state = state;
    ui_state_tick = HAL_GetTick();
}

/* ================================================================
 * 构建考勤信息
 * ================================================================ */
void OLED_UI_BuildAttendanceInfo(AttendanceInfo_t *info, NfcCardData_t *card, RtcTime_t *t)
{
    if (info == NULL || card == NULL) return;

    memset(info, 0, sizeof(AttendanceInfo_t));

    if (card->data_valid) {
        strncpy(info->emp_id, card->emp_id, sizeof(info->emp_id) - 1);
        strncpy(info->name,   card->name,   sizeof(info->name) - 1);
        strncpy(info->dept,   card->dept,   sizeof(info->dept) - 1);
        info->card_type = card->card_type;
    }
    /* 构建 UID hex 字符串 (用于后续读取头像) */
    snprintf(info->uid_hex, sizeof(info->uid_hex),
             "%02X%02X%02X%02X",
             card->uid[0], card->uid[1], card->uid[2], card->uid[3]);

    if (t != NULL) {
        memcpy(&info->check_time, t, sizeof(RtcTime_t));
        RTC_FormatDateTime(info->time_str, sizeof(info->time_str), t);
    }
}

/* ================================================================
 * 检查考勤界面超时 + 分页自动切换
 * 返回: 1 = 全部页面轮播完毕, 应返回时钟界面; 0 = 继续显示
 * ================================================================ */
uint8_t OLED_UI_CheckAttendanceTimeout(void)
{
    if (ui_state != UI_ATTENDANCE_OK) {
        /* 失败/空白/重复 界面: 简单超时 */
        if (ui_state == UI_ATTENDANCE_FAIL ||
            ui_state == UI_ATTENDANCE_BLANK ||
            ui_state == UI_ATTENDANCE_REPEAT) {
            if (HAL_GetTick() - ui_state_tick >= UI_REPEAT_DURATION_MS)
                return 1;
        }
        return 0;
    }

    /* ---- 考勤成功界面: 三页轮播逻辑 ---- */

    /* 总超时保护 (防卡死) */
    if (HAL_GetTick() - ui_state_tick >= ATT_TOTAL_TIMEOUT_MS)
        return 1;

    /* 检查当前页面是否到时 */
    if (HAL_GetTick() - att_page_tick < ATT_PAGE_DURATION_MS)
        return 0;  /* 当前页未到时, 继续显示 */

    /* 切换到下一页 */
    switch (att_page) {
        case ATT_PAGE_ID_TIME:
            show_page2(&att_cache);
            break;
        case ATT_PAGE_ID_NAME:
            /* 普通卡(0)无头像, 跳过第3页直接结束 */
            if (att_cache.card_type == 0)
                return 1;
            show_page3(&att_cache);
            break;
        case ATT_PAGE_AVATAR:
        default:
            return 1;  /* 所有页面已显示 */
    }
    return 0;
}

/* ================================================================
 * 界面自动切换逻辑
 * 在时钟待机界面时，检查是否有刷卡事件
 * 在考勤结果界面时，检查是否超时返回
 * ================================================================ */
void OLED_UI_Poll(RtcTime_t *rtc_time)
{
    switch (ui_state) {
        case UI_CLOCK:
            /* 时钟界面每秒刷新一次 */
            break;

        case UI_ATTENDANCE_OK:
        case UI_ATTENDANCE_BLANK:
        case UI_ATTENDANCE_FAIL:
        case UI_ATTENDANCE_REPEAT:
            /* 检查超时，自动返回时钟 */
            if (OLED_UI_CheckAttendanceTimeout()) {
                OLED_UI_ShowClock(rtc_time);
            }
            break;

        case UI_TIME_SET:
            /* 时间设置界面保持 */
            break;

        default:
            break;
    }
}
