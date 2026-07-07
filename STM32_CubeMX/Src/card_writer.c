/**
 * card_writer.c — 串口写卡模块 (匹配 C# 上位机协议)
 *
 * 协议 (逗号分隔):
 *   WRITE_ACCT,<SID>,<Name>,<Dept>,<Type>
 *   WRITE_AVATAR,<row(0-63)>,<12hex>
 *   WRITE_NAMEIMG,<row(0-15)>,<20hex>
 *   WRITE_DEPTIMG,<row(0-15)>,<20hex>
 *   COMMIT / CLEAR / READ
 * 响应: OK 或 ERR:msg
 */
#include "card_writer.h"
#include "rc522.h"
#include "gpio.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static uint8_t  buf_header[16];
static uint8_t  buf_avatar[384];
static uint8_t  buf_nameimg[160];
static uint8_t  buf_deptimg[160];
static char     cw_sid[9];
static uint8_t  cw_cardtype;
static uint8_t  hdr_ok, avt_rows, nam_rows, dep_rows;

static char     line_buf[256];
static uint8_t  line_len, cmd_ready;
static CwState_t cw_state = CW_IDLE;
static uint8_t  nfc_frozen = 0;
static uint32_t freeze_tick = 0;  /* 冻结时刻, 用于超时检测 */
#define FREEZE_TIMEOUT_MS  30000   /* 30s 无命令自动释放冻结 */
static u_char dkey[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};

static uint8_t h2b(char c){ return (c>='0'&&c<='9')?c-'0':(c>='A'&&c<='F')?c-'A'+10:(c>='a'&&c<='f')?c-'a'+10:0; }
static void h2buf(const char *h, uint8_t *b, uint8_t n){ for(uint8_t i=0;i<n;i++) b[i]=(h2b(h[i*2])<<4)|h2b(h[i*2+1]); }

void CardWriter_Init(void){
    memset(buf_header,0,16); memset(buf_avatar,0,384);
    memset(buf_nameimg,0,160); memset(buf_deptimg,0,160);
    memset(cw_sid,0,9); cw_cardtype=0; hdr_ok=0; avt_rows=nam_rows=dep_rows=0;
    memset(line_buf,0,256); line_len=0; cmd_ready=0; cw_state=CW_IDLE;
    nfc_frozen=0; freeze_tick=0;
    SetLeds(0x80, 0);  /* L8 亮 = 空闲 */
}
/* 仅复位位图缓冲区, 保持 NFC 冻结和 hdr_ok (COMMIT 失败后允许重试) */
static void reset_buffers(void){
    memset(buf_avatar,0,384);
    memset(buf_nameimg,0,160); memset(buf_deptimg,0,160);
    avt_rows=nam_rows=dep_rows=0; cw_state=CW_IDLE;
}
void CardWriter_PutChar(char c){
    if(c=='\r')return;
    if(c=='\n'){if(line_len){line_buf[line_len]=0;cmd_ready=1;line_len=0;}return;}
    if(line_len<255)line_buf[line_len++]=c;
    freeze_tick=HAL_GetTick();  /* 任何串口活动都刷新超时计时 */
}
uint8_t CardWriter_IsCmdReady(void){return cmd_ready;}
CwState_t CardWriter_GetState(void){return cw_state;}
uint8_t CardWriter_IsNfcFrozen(void){return nfc_frozen;}

/* 超时检测: 冻结后 30s 无串口活动则自动释放 */
void CardWriter_CheckTimeout(void){
    if(nfc_frozen && (HAL_GetTick()-freeze_tick >= FREEZE_TIMEOUT_MS)){
        printf("ERR:timeout, NFC released\r\n");
        CardWriter_Init();
    }
}

static char* csv_n(char *s, uint8_t n){while(n&&s&&*s){char *p=strchr(s,',');s=p?p+1:NULL;n--;}return s;}

/* 写单个块: 寻卡(REQALL能唤醒HALT卡)→选卡→认证→写入→休眠
 * 失败时自动复位 RC522 并重试 (最多3次, 软件SPI写卡可靠性偏低) */
static uint8_t write_block(uint8_t blk, uint8_t *data){
    u_char cs[MAX_LEN+1],uid[5],st; uint8_t attempt;
    for(attempt=0;attempt<3;attempt++){
        if(attempt>0){ MFRC522_Init(); HAL_Delay(20); } /* 重试前复位 RC522 */
        memset(cs,0,sizeof(cs));
        st=MFRC522_Request(PICC_REQALL,cs); if(st!=MI_OK){printf("  B%02d:REQ fail\r\n",blk);continue;}
        st=MFRC522_Anticoll(cs); if(st!=MI_OK){printf("  B%02d:AC fail\r\n",blk);continue;}
        memcpy(uid,cs,5);
        if(!MFRC522_SelectTag(cs)){printf("  B%02d:SEL fail\r\n",blk);continue;}
        if(MFRC522_Auth(PICC_AUTHENT1A,blk,dkey,uid)!=MI_OK)
            if(MFRC522_Auth(PICC_AUTHENT1B,blk,dkey,uid)!=MI_OK)
                {MFRC522_StopCrypto1();printf("  B%02d:AUTH fail\r\n",blk);continue;}
        if(MFRC522_Write(blk,data)!=MI_OK){MFRC522_StopCrypto1();printf("  B%02d:WR fail\r\n",blk);continue;}
        MFRC522_StopCrypto1();
        MFRC522_Halt();
        HAL_Delay(20); /* M1 卡 flash 写入 + 余量 */
        return 1;
    }
    MFRC522_Halt();
    return 0;
}
/* 写一个扇区的3个数据块: 逐块独立认证+写入 (最可靠) */
static uint8_t write_sector(uint8_t blk_start, uint8_t *data, uint16_t len){
    uint8_t i;
    for(i=0;i<3&&i*16<len;i++){
        if(!write_block(blk_start+i, &data[i*16])) return 0;
    }
    return 1;
}

static uint8_t commit(void){
    uint8_t i; uint16_t off;
    cw_state=CW_WRITING;
    /* S0B1: 账户头 */
    if(!write_block(1,buf_header)){printf("ERR:s0b1\r\n");MFRC522_Halt();cw_state=CW_ERROR;return 0;}
    /* S1~S8: 头像 (每扇区3块, 共8扇区) */
    off=0;for(i=4;i<=31;i+=4){if(!write_sector(i,&buf_avatar[off],384-off)){printf("ERR:s%d\r\n",i/4);MFRC522_Halt();cw_state=CW_ERROR;return 0;}off+=48;}
    /* S9~S12: 姓名 */
    off=0;for(i=36;i<=45;i+=4){if(!write_sector(i,&buf_nameimg[off],160-off)){printf("ERR:s%d\r\n",i/4);MFRC522_Halt();cw_state=CW_ERROR;return 0;}off+=48;}
    /* S13~S15: 部门前144B */
    off=0;for(i=52;i<=60;i+=4){if(!write_sector(i,&buf_deptimg[off],144-off)){printf("ERR:s%d\r\n",i/4);MFRC522_Halt();cw_state=CW_ERROR;return 0;}off+=48;}
    /* S0B2: 部门尾16B */
    if(!write_block(2,&buf_deptimg[144])){printf("ERR:s0b2\r\n");MFRC522_Halt();cw_state=CW_ERROR;return 0;}
    MFRC522_Halt();printf("OK\r\n");cw_state=CW_DONE;return 1;
}
static uint8_t clear(void){
    uint8_t i; uint8_t z[16]; memset(z,0,16);
    cw_state=CW_WRITING;
    if(!write_block(1,z)){printf("ERR:s0b1\r\n");MFRC522_Halt();cw_state=CW_ERROR;return 0;}
    if(!write_block(2,z)){printf("ERR:s0b2\r\n");MFRC522_Halt();cw_state=CW_ERROR;return 0;}
    for(i=4;i<=60;i+=4){if(!write_sector(i,z,48)){printf("ERR:s%d\r\n",i/4);MFRC522_Halt();cw_state=CW_ERROR;return 0;}}
    MFRC522_Halt();cw_state=CW_DONE;return 1;
}
static void read_card(void){
    u_char cs[MAX_LEN+1],uid[5],st,rd[18];uint8_t i;
    memset(cs,0,sizeof(cs));st=MFRC522_Request(PICC_REQALL,cs);
    if(st!=MI_OK){printf("ERR:no card\r\n");return;}
    st=MFRC522_Anticoll(cs);if(st!=MI_OK){printf("ERR:anticoll\r\n");return;}
    memcpy(uid,cs,5);st=MFRC522_SelectTag(cs);if(!st){printf("ERR:select\r\n");return;}
    if(MFRC522_Auth(PICC_AUTHENT1A,0,dkey,uid)!=MI_OK)if(MFRC522_Auth(PICC_AUTHENT1B,0,dkey,uid)!=MI_OK){MFRC522_StopCrypto1();MFRC522_Halt();printf("ERR:auth\r\n");return;}
    memset(rd,0,18);st=MFRC522_Read(1,rd);MFRC522_StopCrypto1();MFRC522_Halt();
    if(st!=MI_OK){printf("ERR:read\r\n");return;}
    if(rd[0]!=0xA5||rd[1]!=0x5A||rd[2]!=0xCC||rd[3]!=0xDD){printf("OK,blank\r\n");return;}
    char sid[9];memcpy(sid,&rd[4],8);sid[8]=0;for(i=7;i&&(sid[i]==' '||!sid[i]);i--)sid[i]=0;
    printf("OK,%02X%02X%02X%02X,%s\r\n",uid[0],uid[1],uid[2],uid[3],sid);
}

void CardWriter_ProcessLine(const char *line){
    char *b=(char*)(line?line:line_buf);uint8_t row;char *p;
    cmd_ready=0;if(!b[0])return;

    if(!strncmp(b,"NFC+W+START",11)){
        /* 进入写卡模式 → 冻结 NFC 轮询, 重置 RC522 */
        nfc_frozen=1; freeze_tick=HAL_GetTick(); cw_state=CW_IDLE;
        MFRC522_Init(); HAL_Delay(10);
        SetLeds(0x07, 0);  /* L1+L2+L3 亮 = 写卡中 */
        printf("OK\r\n");
        return;
    }
    if(!strncmp(b,"NFC+W+END",9)){
        /* 退出写卡模式 → 恢复 NFC 轮询 */
        printf("OK\r\n");
        SetLeds(0x80, 0);  /* L8 亮 = 空闲 */
        CardWriter_Init();
        return;
    }

    /* 写卡指令必须在 NFC+W+START 冻结后执行 */
    if(!nfc_frozen){
        printf("ERR:not ready\r\n"); return;
    }

    if(!strncmp(b,"NFC+W+CARD?",11)){
        /* 探卡: 确认空白 S50 卡在感应区 */
        u_char cs[MAX_LEN+1],uid[5],st;
        memset(cs,0,sizeof(cs));
        st=MFRC522_Request(PICC_REQALL,cs);
        if(st!=MI_OK){printf("ERR:no card\r\n");return;}
        st=MFRC522_Anticoll(cs);if(st!=MI_OK){printf("ERR:no card\r\n");return;}
        memcpy(uid,cs,5);
        st=MFRC522_SelectTag(cs);if(!st){printf("ERR:no card\r\n");return;}
        /* 认证 S0 验证是否空白卡 */
        if(MFRC522_Auth(PICC_AUTHENT1A,0,dkey,uid)!=MI_OK)
            if(MFRC522_Auth(PICC_AUTHENT1B,0,dkey,uid)!=MI_OK)
                {MFRC522_StopCrypto1();MFRC522_Halt();printf("ERR:auth fail\r\n");return;}
        MFRC522_StopCrypto1();MFRC522_Halt();
        BeepCardDetect();  /* 短蜂鸣: 探卡成功 */
        printf("OK,%02X%02X%02X%02X\r\n",uid[0],uid[1],uid[2],uid[3]);
        return;
    }

    if(!strncmp(b,"NFC+W+WRITE_ACCT",16)){
        p=csv_n(b,1);if(!p){printf("ERR:fmt\r\n");return;}
        {uint8_t i;for(i=0;i<8&&p[i]&&p[i]!=',';i++)cw_sid[i]=p[i];cw_sid[i]=0;}
        p=csv_n(b,4);cw_cardtype=p?(uint8_t)atoi(p):0;
        memset(buf_header,0,16);
        buf_header[0]=0xA5;buf_header[1]=0x5A;buf_header[2]=0xCC;buf_header[3]=0xDD;
        memcpy(&buf_header[4],cw_sid,strlen(cw_sid));buf_header[12]=cw_cardtype;
        hdr_ok=1;avt_rows=nam_rows=dep_rows=0;cw_state=CW_RECEIVING;
        printf("OK\r\n");return;
    }
    if(!strncmp(b,"NFC+W+WRITE_AVATAR",18)){
        p=csv_n(b,1);if(!p){printf("ERR:fmt\r\n");return;}row=(uint8_t)atoi(p);
        p=csv_n(b,2);if(!p||strlen(p)<12){printf("ERR:hex\r\n");return;}
        if(row<64){h2buf(p,&buf_avatar[row*6],6);avt_rows++;}printf("OK\r\n");return;
    }
    if(!strncmp(b,"NFC+W+WRITE_NAMEIMG",19)){
        p=csv_n(b,1);if(!p){printf("ERR:fmt\r\n");return;}row=(uint8_t)atoi(p);
        p=csv_n(b,2);if(!p||strlen(p)<20){printf("ERR:hex\r\n");return;}
        if(row<16){h2buf(p,&buf_nameimg[row*10],10);nam_rows++;}printf("OK\r\n");return;
    }
    if(!strncmp(b,"NFC+W+WRITE_DEPTIMG",19)){
        p=csv_n(b,1);if(!p){printf("ERR:fmt\r\n");return;}row=(uint8_t)atoi(p);
        p=csv_n(b,2);if(!p||strlen(p)<20){printf("ERR:hex\r\n");return;}
        if(row<16){h2buf(p,&buf_deptimg[row*10],10);dep_rows++;}printf("OK\r\n");return;
    }
    if(!strncmp(b,"NFC+W+COMMIT",12)){if(!hdr_ok){printf("ERR:no HDR\r\n");return;}commit();reset_buffers();return;}
    if(!strncmp(b,"NFC+W+CLEAR",11)){printf(clear()?"OK\r\n":"ERR:clear\r\n");reset_buffers();return;}
    if(!strncmp(b,"NFC+W+READ",10)){read_card();return;}
    printf("ERR:unknown\r\n");
}
