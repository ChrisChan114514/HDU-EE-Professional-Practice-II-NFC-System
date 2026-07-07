#include "nfc_attendance.h"
#include <stdio.h>

/* ================================================================
 * 模块全局状态
 * ================================================================ */

static NfcLastUid_t last_uids[NFC_LAST_UID_MAX];  /* 最近刷卡记录环形缓冲 */
static uint8_t      last_uid_idx = 0;              /* 环形写入索引 */
static uint8_t      last_uid_count = 0;            /* 已记录数量 */

/* Mifare S50 认证默认密钥 (出厂新卡全 FF) */
static u_char default_key[6] = {
    NFC_DEFAULT_KEY, NFC_DEFAULT_KEY, NFC_DEFAULT_KEY,
    NFC_DEFAULT_KEY, NFC_DEFAULT_KEY, NFC_DEFAULT_KEY
};

/* ================================================================
 * 初始化
 * ================================================================ */
void NfcCard_Init(void)
{
    uint8_t i;
    for (i = 0; i < NFC_LAST_UID_MAX; i++) {
        memset(last_uids[i].uid, 0, sizeof(last_uids[i].uid));
        last_uids[i].last_tick = 0;
    }
    last_uid_idx = 0;
    last_uid_count = 0;
}

/* ================================================================
 * 轮询寻卡主函数
 * 返回:
 *   NFC_EVENT_NONE        无卡
 *   NFC_EVENT_NEW_CARD    新卡有效
 *   NFC_EVENT_REPEAT      重复刷卡
 *   NFC_EVENT_INVALID     卡数据无效
 *   NFC_EVENT_READ_ERROR  通信失败
 * ================================================================ */
NfcEvent_t NfcCard_Poll(NfcCardData_t *card)
{
    u_char status;
    u_char card_type[2];
    u_char card_str[MAX_LEN + 1];

    if (card == NULL)
        return NFC_EVENT_NONE;

    memset(card, 0, sizeof(NfcCardData_t));
    memset(card_str, 0, sizeof(card_str));

    /* ---- 步骤1: 寻卡 ---- */
    status = MFRC522_Request(PICC_REQIDL, card_str);
    if (status != MI_OK) {
        return NFC_EVENT_NONE;  /* 无卡，这是正常情况 */
    }

    /* ---- 步骤2: 防冲突，读取 UID ---- */
    status = MFRC522_Anticoll(card_str);
    if (status != MI_OK) {
        printf("[NFC] Anticoll failed\r\n");
        return NFC_EVENT_READ_ERROR;
    }

    /* 保存 UID (4字节 + 1字节校验) */
    memcpy(card->uid, card_str, 5);
    card->uid_len = 5;

    /* ---- 步骤3: 选卡 ---- */
    status = MFRC522_SelectTag(card_str);
    if (status == 0) {
        printf("[NFC] SelectTag failed\r\n");
        return NFC_EVENT_READ_ERROR;
    }

    /* ---- 步骤4: 防重复检查 ---- */
    if (NfcCard_IsRepeat(card->uid)) {
        MFRC522_Halt();  /* 让卡片休眠 */
        printf("[NFC] Repeat card: UID=%02X%02X%02X%02X\r\n",
               card->uid[0], card->uid[1], card->uid[2], card->uid[3]);
        return NFC_EVENT_REPEAT;
    }

    /* ---- 步骤5: 读取账户扇区数据 ---- */
    if (!NfcCard_ReadAccount(card)) {
        MFRC522_Halt();
        /* 卡片可读但无考勤数据 — 依然算刷卡成功，显示为空白卡 */
        printf("[NFC] Blank/unprogrammed card, UID=%02X%02X%02X%02X\r\n",
               card->uid[0], card->uid[1], card->uid[2], card->uid[3]);
        NfcCard_RecordScan(card->uid);
        return NFC_EVENT_NEW_CARD;  /* 卡片可读，但 data_valid=0 */
    }

    /* ---- 步骤6: 记录本次刷卡时间 ---- */
    NfcCard_RecordScan(card->uid);

    /* 让卡片休眠 */
    MFRC522_Halt();

    printf("[NFC] Valid card: UID=%02X%02X%02X%02X, ID=%s, Name=%s\r\n",
           card->uid[0], card->uid[1], card->uid[2], card->uid[3],
           card->emp_id, card->name);

    return NFC_EVENT_NEW_CARD;
}

/* ================================================================
 * 读取账户扇区数据 (Sector 1, Block 4-6)
 * 返回: 1=数据有效, 0=读取失败或校验不通过
 * ================================================================ */
uint8_t NfcCard_ReadAccount(NfcCardData_t *card)
{
    u_char status;
    u_char recv_data[18];
    u_char sect_key[6];
    uint8_t i;

    /* 使用默认密钥 FF FF FF FF FF FF */
    memcpy(sect_key, default_key, 6);

    /* ---- 认证 Sector 1 ---- */
    status = MFRC522_Auth(PICC_AUTHENT1A, (NFC_SECTOR * 4), sect_key, card->uid);
    if (status != MI_OK) {
        /* 尝试 Key B */
        status = MFRC522_Auth(PICC_AUTHENT1B, (NFC_SECTOR * 4), sect_key, card->uid);
        if (status != MI_OK) {
            printf("[NFC] Auth sector %d failed\r\n", NFC_SECTOR);
            MFRC522_StopCrypto1();
            return 0;
        }
    }

    /* ---- 读取 Block 4: 账户头 ---- */
    memset(recv_data, 0, sizeof(recv_data));
    status = MFRC522_Read(NFC_BLOCK_ACCOUNT, recv_data);
    if (status != MI_OK) {
        printf("[NFC] Read block %d failed\r\n", NFC_BLOCK_ACCOUNT);
        MFRC522_StopCrypto1();
        return 0;
    }

    /* 校验魔数 */
    if (recv_data[0] != NFC_MAGIC0 || recv_data[1] != NFC_MAGIC1 ||
        recv_data[2] != NFC_MAGIC2 || recv_data[3] != NFC_MAGIC3) {
        /* 魔数不匹配 — 打印原始数据帮助调试 */
        printf("[NFC] Magic mismatch. Block1 raw: "
               "%02X %02X %02X %02X %02X %02X %02X %02X "
               "%02X %02X %02X %02X %02X %02X %02X %02X\r\n",
               recv_data[0], recv_data[1], recv_data[2], recv_data[3],
               recv_data[4], recv_data[5], recv_data[6], recv_data[7],
               recv_data[8], recv_data[9], recv_data[10], recv_data[11],
               recv_data[12], recv_data[13], recv_data[14], recv_data[15]);
        /* 卡片可读但未写入考勤数据，返回 data_valid=0 */
        MFRC522_StopCrypto1();
        card->data_valid = 0;
        return 0;
    }

    /* 提取工号 (8字节 ASCII, 从偏移4开始) */
    memcpy(card->emp_id, &recv_data[4], 8);
    card->emp_id[8] = '\0';
    /* 去除尾部空格 */
    for (i = 7; i > 0; i--) {
        if (card->emp_id[i] == ' ' || card->emp_id[i] == 0)
            card->emp_id[i] = '\0';
        else
            break;
    }
    /* 提取卡类别 (偏移12, 1字节) */
    card->card_type = recv_data[12];

    /* ---- 姓名/部门: 卡片上仅存位图(非ASCII), nfc_attendance 不读文本 ---- */
    card->name[0] = '\0';
    card->dept[0] = '\0';

    card->data_valid = 1;
    MFRC522_StopCrypto1();
    return 1;
}

/* ================================================================
 * 防重复刷卡检查
 * 返回: 1=重复刷卡 (1分钟内刷过同一张卡), 0=非重复
 * ================================================================ */
uint8_t NfcCard_IsRepeat(uint8_t *uid)
{
#if (NFC_ANTI_REPEAT_MS == 0)
    (void)uid;
    return 0;
#else
    uint8_t i;
    uint32_t now = HAL_GetTick();

    for (i = 0; i < last_uid_count; i++) {
        /* 比较 UID (4字节) */
        if (memcmp(last_uids[i].uid, uid, 4) == 0) {
            /* 同一张卡 — 检查时间窗口 */
            uint32_t elapsed;
            if (now >= last_uids[i].last_tick)
                elapsed = now - last_uids[i].last_tick;
            else
                elapsed = 0xFFFFFFFF - last_uids[i].last_tick + now + 1;  /* tick 回绕 */

            if (elapsed < NFC_ANTI_REPEAT_MS) {
                return 1;  /* 1分钟内重复刷卡 */
            }
            /* 超过1分钟，允许重新刷卡，更新记录 */
            return 0;
        }
    }

    return 0;  /* 新卡或超时 */
#endif
}

/* ================================================================
 * 记录本次刷卡 UID 和时间
 * 使用环形缓冲区存储最近 NFC_LAST_UID_MAX 条记录
 * ================================================================ */
void NfcCard_RecordScan(uint8_t *uid)
{
    uint8_t i;

    /* 先查找是否已有该 UID 记录，有则更新时间 */
    for (i = 0; i < last_uid_count; i++) {
        if (memcmp(last_uids[i].uid, uid, 4) == 0) {
            last_uids[i].last_tick = HAL_GetTick();
            return;
        }
    }

    /* 新 UID — 写入环形缓冲 */
    memcpy(last_uids[last_uid_idx].uid, uid, 4);
    last_uids[last_uid_idx].uid[4] = 0;
    last_uids[last_uid_idx].last_tick = HAL_GetTick();

    last_uid_idx = (last_uid_idx + 1) % NFC_LAST_UID_MAX;
    if (last_uid_count < NFC_LAST_UID_MAX)
        last_uid_count++;
}

/* ================================================================
 * 清除指定 UID 的防重复记录 (写卡成功后调用)
 * ================================================================ */
void NfcCard_ClearRepeat(uint8_t *uid)
{
    uint8_t i;
    for (i = 0; i < last_uid_count; i++) {
        if (memcmp(last_uids[i].uid, uid, 4) == 0) {
            /* 清除该条记录 */
            memset(last_uids[i].uid, 0, sizeof(last_uids[i].uid));
            last_uids[i].last_tick = 0;
            printf("[NFC] Anti-repeat cleared for UID=%02X%02X%02X%02X\r\n",
                   uid[0], uid[1], uid[2], uid[3]);
            return;
        }
    }
}

/* ================================================================
 * 获取事件描述字符串 (用于串口调试输出)
 * ================================================================ */
const char* NfcEvent_GetString(NfcEvent_t event)
{
    switch (event) {
        case NFC_EVENT_NONE:       return "NONE";
        case NFC_EVENT_NEW_CARD:   return "NEW_CARD";
        case NFC_EVENT_REPEAT:     return "REPEAT";
        case NFC_EVENT_INVALID:    return "INVALID";
        case NFC_EVENT_READ_ERROR: return "READ_ERROR";
        default:                   return "UNKNOWN";
    }
}

/* ================================================================
 * 读卡上位图数据: 完整寻卡→选卡→认证→读N块
 * uid: 卡片序列号(4字节), blk_start: 起始块号, num_blocks: 块数, buf: 输出缓冲
 * 返回: 1=成功, 0=失败
 * ================================================================ */
uint8_t NfcCard_ReadBitmap(uint8_t *uid, uint8_t blk_start, uint8_t num_blocks, uint8_t *buf)
{
    u_char status;
    u_char card_str[MAX_LEN + 1];
    u_char sect_key[6];
    uint8_t i;

    memcpy(sect_key, default_key, 6);

    /* 寻卡 (REQALL 可唤醒 HALT 状态的卡) */
    memset(card_str, 0, sizeof(card_str));
    status = MFRC522_Request(PICC_REQALL, card_str);
    if (status != MI_OK) return 0;

    /* 防冲突 */
    status = MFRC522_Anticoll(card_str);
    if (status != MI_OK) return 0;

    /* 选卡 */
    if (!MFRC522_SelectTag(card_str)) return 0;

    /* 认证 */
    status = MFRC522_Auth(PICC_AUTHENT1A, blk_start, sect_key, uid);
    if (status != MI_OK) {
        status = MFRC522_Auth(PICC_AUTHENT1B, blk_start, sect_key, uid);
        if (status != MI_OK) {
            MFRC522_StopCrypto1();
            MFRC522_Halt();
            return 0;
        }
    }

    /* 逐块读取 */
    for (i = 0; i < num_blocks; i++) {
        status = MFRC522_Read(blk_start + i, buf + i * 16);
        if (status != MI_OK) {
            MFRC522_StopCrypto1();
            MFRC522_Halt();
            return 0;
        }
    }

    MFRC522_StopCrypto1();
    MFRC522_Halt();
    return 1;
}

/* ================================================================
 * 写卡: 写入示例人员信息到 Sector 1 Block 4
 * 数据布局: [魔数4B] [工号"23040447" 8B] [保留4B]
 * 返回: 1=成功, 0=失败
 * ================================================================ */
uint8_t NfcCard_WriteSample(void)
{
    u_char status;
    u_char card_str[MAX_LEN + 1];
    u_char uid[5];
    u_char sect_key[6];
    u_char write_buf[16];
    uint8_t i;

    printf("[NFC] WriteSample: waiting for card...\r\n");

    /* ---- 寻卡 (使用 REQALL 唤醒可能处于 HALT 状态的卡) ---- */
    memset(card_str, 0, sizeof(card_str));
    status = MFRC522_Request(PICC_REQALL, card_str);
    if (status != MI_OK) {
        printf("[NFC] WriteSample: no card found\r\n");
        return 0;
    }

    /* ---- 防冲突，读 UID ---- */
    status = MFRC522_Anticoll(card_str);
    if (status != MI_OK) {
        printf("[NFC] WriteSample: anticoll failed\r\n");
        return 0;
    }
    memcpy(uid, card_str, 5);

    printf("[NFC] WriteSample: card UID=%02X%02X%02X%02X\r\n",
           uid[0], uid[1], uid[2], uid[3]);

    /* ---- 选卡 ---- */
    status = MFRC522_SelectTag(card_str);
    if (status == 0) {
        printf("[NFC] WriteSample: select failed\r\n");
        return 0;
    }

    /* ---- 认证 Sector 1 (Block 4) ---- */
    memcpy(sect_key, default_key, 6);
    status = MFRC522_Auth(PICC_AUTHENT1A, (NFC_SECTOR * 4), sect_key, uid);
    if (status != MI_OK) {
        /* 尝试 Key B */
        status = MFRC522_Auth(PICC_AUTHENT1B, (NFC_SECTOR * 4), sect_key, uid);
        if (status != MI_OK) {
            printf("[NFC] WriteSample: auth failed\r\n");
            MFRC522_StopCrypto1();
            MFRC522_Halt();
            return 0;
        }
    }

    /* ---- 构造 Block 4 数据 ---- */
    memset(write_buf, 0, sizeof(write_buf));
    write_buf[0] = NFC_MAGIC0;   /* 魔数 */
    write_buf[1] = NFC_MAGIC1;
    write_buf[2] = NFC_MAGIC2;
    write_buf[3] = NFC_MAGIC3;
    /* 工号 "23040447" 写入偏移 4~11，右对齐，空格填充 */
    memcpy(&write_buf[4], "23040447", 8);
    /* 偏移 12~15 保留为 0x00 */

    /* ---- 写入 Block 4 ---- */
    status = MFRC522_Write(NFC_BLOCK_ACCOUNT, write_buf);
    if (status != MI_OK) {
        printf("[NFC] WriteSample: write block %d failed\r\n", NFC_BLOCK_ACCOUNT);
        MFRC522_StopCrypto1();
        MFRC522_Halt();
        return 0;
    }

    printf("[NFC] WriteSample: write OK! ID=23040447\r\n");

    /* 清除防重复记录，允许下次刷卡立即读取新数据 */
    NfcCard_ClearRepeat(uid);

    MFRC522_StopCrypto1();
    MFRC522_Halt();
    return 1;
}

/* ================================================================
 * 清卡: 清除 Sector 1 Block 4 数据 (全写 0x00，魔数失效)
 * 返回: 1=成功, 0=失败
 * ================================================================ */
uint8_t NfcCard_ClearCard(void)
{
    u_char status;
    u_char card_str[MAX_LEN + 1];
    u_char uid[5];
    u_char sect_key[6];
    u_char clear_buf[16];

    printf("[NFC] ClearCard: waiting for card...\r\n");

    /* ---- 寻卡 (REQALL 唤醒可能 HALT 的卡) ---- */
    memset(card_str, 0, sizeof(card_str));
    status = MFRC522_Request(PICC_REQALL, card_str);
    if (status != MI_OK) {
        printf("[NFC] ClearCard: no card found\r\n");
        return 0;
    }

    /* ---- 防冲突，读 UID ---- */
    status = MFRC522_Anticoll(card_str);
    if (status != MI_OK) {
        printf("[NFC] ClearCard: anticoll failed\r\n");
        return 0;
    }
    memcpy(uid, card_str, 5);

    printf("[NFC] ClearCard: card UID=%02X%02X%02X%02X\r\n",
           uid[0], uid[1], uid[2], uid[3]);

    /* ---- 选卡 ---- */
    status = MFRC522_SelectTag(card_str);
    if (status == 0) {
        printf("[NFC] ClearCard: select failed\r\n");
        return 0;
    }

    /* ---- 认证 Sector 1 ---- */
    memcpy(sect_key, default_key, 6);
    status = MFRC522_Auth(PICC_AUTHENT1A, (NFC_SECTOR * 4), sect_key, uid);
    if (status != MI_OK) {
        status = MFRC522_Auth(PICC_AUTHENT1B, (NFC_SECTOR * 4), sect_key, uid);
        if (status != MI_OK) {
            printf("[NFC] ClearCard: auth failed\r\n");
            MFRC522_StopCrypto1();
            MFRC522_Halt();
            return 0;
        }
    }

    /* ---- 写入全 0x00 到 Block 4 (清除魔数+工号) ---- */
    memset(clear_buf, 0x00, sizeof(clear_buf));
    status = MFRC522_Write(NFC_BLOCK_ACCOUNT, clear_buf);
    if (status != MI_OK) {
        printf("[NFC] ClearCard: write failed\r\n");
        MFRC522_StopCrypto1();
        MFRC522_Halt();
        return 0;
    }

    printf("[NFC] ClearCard: card cleared OK!\r\n");

    /* 清除防重复记录 */
    NfcCard_ClearRepeat(uid);

    MFRC522_StopCrypto1();
    MFRC522_Halt();
    return 1;
}
