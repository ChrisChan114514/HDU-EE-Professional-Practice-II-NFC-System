#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "rc522.h"

/*-----------------------------------------------
 * Software SPI functions
 * Replaces HAL_SPI_Transmit/Receive with GPIO bit-banging
 *-----------------------------------------------*/

/* Initialize RC522 GPIO pins */
void RC522_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* Enable GPIO clocks */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    /* RST: PA2 - Output Push-Pull */
    GPIO_InitStruct.Pin   = RC522_RST_PIN;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(RC522_RST_PORT, &GPIO_InitStruct);

    /* NSS (CS): PB13 - Output Push-Pull */
    GPIO_InitStruct.Pin   = RC522_NSS_PIN;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(RC522_NSS_PORT, &GPIO_InitStruct);

    /* SCK: PB11 - Output Push-Pull */
    GPIO_InitStruct.Pin   = RC522_SCK_PIN;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(RC522_SCK_PORT, &GPIO_InitStruct);

    /* MOSI: PC4 - Output Push-Pull */
    GPIO_InitStruct.Pin   = RC522_MOSI_PIN;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(RC522_MOSI_PORT, &GPIO_InitStruct);

    /* MISO: PA1 - Input Pull-up */
    GPIO_InitStruct.Pin   = RC522_MISO_PIN;
    GPIO_InitStruct.Mode  = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull  = GPIO_PULLUP;
    HAL_GPIO_Init(RC522_MISO_PORT, &GPIO_InitStruct);

    /* Set initial pin states */
    RC522_NSS_HIGH();
    RC522_SCK_LOW();
    RC522_MOSI_LOW();
    RC522_RST_LOW();
}

/* Initialize software SPI (no extra init needed after GPIO) */
void RC522_SW_SPI_Init(void)
{
    /* All pin initialization already done in RC522_GPIO_Init */
    RC522_NSS_HIGH();
    RC522_SCK_LOW();
}

/* Software SPI: Write one byte and simultaneously read one byte */
u_char RC522_SW_SPI_ReadWrite(u_char txData)
{
    u_char rxData = 0;
    uint8_t i;

    for (i = 0; i < 8; i++)
    {
        /* Set MOSI output bit (MSB first) */
        if (txData & 0x80)
            RC522_MOSI_HIGH();
        else
            RC522_MOSI_LOW();
        txData <<= 1;

        /* Pulse SCK high */
        RC522_SCK_HIGH();

        /* Read MISO */
        rxData <<= 1;
        if (RC522_MISO_READ())
            rxData |= 0x01;

        /* SCK low */
        RC522_SCK_LOW();
    }

    return rxData;
}

/*-----------------------------------------------
 * MFRC522 Register Read/Write via Software SPI
 *-----------------------------------------------*/

/*
 * Write a byte to a specific MFRC522 register
 * addr: register address
 * val:  value to write
 */
void Write_MFRC522(u_char addr, u_char val)
{
    u_char addr_bits = (u_char)(((addr << 1) & 0x7E));

    RC522_NSS_LOW();

    /* Send address byte (write mode: MSB=0, LSB=0) */
    RC522_SW_SPI_ReadWrite(addr_bits);
    /* Send data byte */
    RC522_SW_SPI_ReadWrite(val);

    RC522_NSS_HIGH();
}

/*
 * Read a byte from a specific MFRC522 register
 * addr: register address
 * Returns: register value
 */
u_char Read_MFRC522(u_char addr)
{
    u_char rx_bits;
    u_char addr_bits = (u_char)((((addr << 1) & 0x7E) | 0x80));

    RC522_NSS_LOW();

    /* Send address byte (read mode: MSB=1, LSB=0) */
    RC522_SW_SPI_ReadWrite(addr_bits);
    /* Receive data byte */
    rx_bits = RC522_SW_SPI_ReadWrite(0x00);

    RC522_NSS_HIGH();

    return rx_bits;
}

/*-----------------------------------------------
 * Bit manipulation helpers
 *-----------------------------------------------*/

/*
 * Set specified bits in a register
 */
void SetBitMask(u_char reg, u_char mask)
{
    u_char tmp;
    tmp = Read_MFRC522(reg);
    Write_MFRC522(reg, tmp | mask);
}

/*
 * Clear specified bits in a register
 */
void ClearBitMask(u_char reg, u_char mask)
{
    u_char tmp;
    tmp = Read_MFRC522(reg);
    Write_MFRC522(reg, tmp & (~mask));
}

/*-----------------------------------------------
 * Antenna Control
 *-----------------------------------------------*/

/* Turn antenna on (interval >= 1ms between on/off) */
void AntennaOn(void)
{
    SetBitMask(TxControlReg, 0x03);
}

/* Turn antenna off */
void AntennaOff(void)
{
    ClearBitMask(TxControlReg, 0x03);
}

/*-----------------------------------------------
 * MFRC522 Core Control
 *-----------------------------------------------*/

/* Soft reset the RC522 */
void MFRC522_Reset(void)
{
    Write_MFRC522(CommandReg, PCD_RESETPHASE);
}

/* Initialize MFRC522 */
void MFRC522_Init(void)
{
    MFRC522_Reset();

    /* Timer: TPrescaler * TReloadVal / 6.78MHz = 24ms */
    Write_MFRC522(TModeReg, 0x80);       /* Tauto=1; f(Timer) = 6.78MHz/TPreScaler */
    Write_MFRC522(TPrescalerReg, 0xA9);  /* TPreScaler */
    Write_MFRC522(TReloadRegL, 0x03);    /* TReloadVal low byte */
    Write_MFRC522(TReloadRegH, 0xE8);    /* TReloadVal high byte */
    Write_MFRC522(TxAutoReg, 0x40);      /* Force 100% ASK modulation */
    Write_MFRC522(ModeReg, 0x3D);        /* CRC Initial value 0x6363 */

    /* Turn antenna on */
    AntennaOn();
}

/*-----------------------------------------------
 * ISO14443 Card Communication
 *-----------------------------------------------*/

/*
 * Find cards, read card type number
 * reqMode: find cards method
 * TagType: returns card type
 *   0x4400 = Mifare_UltraLight
 *   0x0400 = Mifare_One(S50)
 *   0x0200 = Mifare_One(S70)
 *   0x0800 = Mifare_Pro(X)
 *   0x4403 = Mifare_DESFire
 * Returns: MI_OK on success
 */
u_char MFRC522_Request(u_char reqMode, u_char *TagType)
{
    u_char status;
    uint backBits;

    Write_MFRC522(BitFramingReg, 0x07);  /* TxLastBits = BitFramingReg[2..0] */

    TagType[0] = reqMode;

    status = MFRC522_ToCard(PCD_TRANSCEIVE, TagType, 1, TagType, &backBits);
    if ((status != MI_OK) || (backBits != 0x10))
    {
        status = MI_ERR;
    }

    return status;
}

/*
 * MFRC522 communicates with ISO14443 card
 * command:  MF522 command word
 * sendData: data sent to card
 * sendLen:  length of sent data
 * backData: data received from card
 * backLen:  received data bit length
 * Returns: MI_OK on success
 */
u_char MFRC522_ToCard(u_char command, u_char *sendData, u_char sendLen,
                       u_char *backData, uint *backLen)
{
    u_char status = MI_ERR;
    u_char irqEn   = 0x00;
    u_char waitIRq = 0x00;
    u_char lastBits;
    u_char n;
    uint i;

    switch (command)
    {
        case PCD_AUTHENT:       /* Authenticate card */
            irqEn   = 0x12;
            waitIRq = 0x10;
            break;
        case PCD_TRANSCEIVE:    /* Transmit/receive via FIFO */
            irqEn   = 0x77;
            waitIRq = 0x30;
            break;
        default:
            break;
    }

    Write_MFRC522(CommIEnReg, irqEn | 0x80);   /* Enable interrupt request */
    ClearBitMask(CommIrqReg, 0x80);             /* Clear all interrupt bits */
    Write_MFRC522(CommandReg, PCD_IDLE);        /* Cancel current command (BEFORE FIFO flush) */
    SetBitMask(FIFOLevelReg, 0x80);             /* FlushBuffer=1, FIFO init */

    /* Write data to FIFO */
    for (i = 0; i < sendLen; i++)
    {
        Write_MFRC522(FIFODataReg, sendData[i]);
    }

    /* Execute command */
    Write_MFRC522(CommandReg, command);
    if (command == PCD_TRANSCEIVE)
    {
        SetBitMask(BitFramingReg, 0x80);        /* StartSend=1 */
    }

    /* Wait for completion (max ~25ms for M1 card) */
    i = 2000;
    do
    {
        n = Read_MFRC522(CommIrqReg);
        i--;
    }
    while ((i != 0) && !(n & 0x01) && !(n & waitIRq));

    ClearBitMask(BitFramingReg, 0x80);          /* StartSend=0 */

    if (i != 0)
    {
        if (!(Read_MFRC522(ErrorReg) & 0x1B))   /* No BufferOvfl/CollErr/CRCErr/ProtocolErr */
        {
            status = MI_OK;
            if (n & irqEn & 0x01)
            {
                status = MI_NOTAGERR;
            }

            if (command == PCD_TRANSCEIVE)
            {
                n = Read_MFRC522(FIFOLevelReg);
                lastBits = Read_MFRC522(ControlReg) & 0x07;
                if (lastBits)
                    *backLen = (n - 1) * 8 + lastBits;
                else
                    *backLen = n * 8;

                if (n == 0)
                    n = 1;
                if (n > MAX_LEN)
                    n = MAX_LEN;

                /* Read received data from FIFO */
                for (i = 0; i < n; i++)
                {
                    backData[i] = Read_MFRC522(FIFODataReg);
                }
            }
        }
        else
        {
            status = MI_ERR;
        }
    }

    SetBitMask(ControlReg, 0x80);           /* stop timer */
    Write_MFRC522(CommandReg, PCD_IDLE);    /* return to idle */

    return status;
}

/*-----------------------------------------------
 * Anti-collision - read card serial number
 *-----------------------------------------------*/
u_char MFRC522_Anticoll(u_char *serNum)
{
    u_char status;
    u_char i;
    u_char serNumCheck = 0;
    uint unLen;

    Write_MFRC522(BitFramingReg, 0x00);         /* TxLastBits = 0 */

    serNum[0] = PICC_ANTICOLL;
    serNum[1] = 0x20;
    status = MFRC522_ToCard(PCD_TRANSCEIVE, serNum, 2, serNum, &unLen);

    if (status == MI_OK)
    {
        /* Verify card serial number checksum */
        for (i = 0; i < 4; i++)
        {
            serNumCheck ^= serNum[i];
        }
        if (serNumCheck != serNum[i])
        {
            status = MI_ERR;
        }
    }

    return status;
}

/*-----------------------------------------------
 * Select card, return card capacity
 *-----------------------------------------------*/
u_char MFRC522_SelectTag(u_char *serNum)
{
    u_char i;
    u_char status;
    u_char size;
    uint recvBits;
    u_char buffer[9];

    buffer[0] = PICC_SElECTTAG;
    buffer[1] = 0x70;
    for (i = 0; i < 5; i++)
    {
        buffer[i + 2] = *(serNum + i);
    }
    CalulateCRC(buffer, 7, &buffer[7]);
    status = MFRC522_ToCard(PCD_TRANSCEIVE, buffer, 9, buffer, &recvBits);

    if ((status == MI_OK) && (recvBits == 0x18))
        size = buffer[0];
    else
        size = 0;

    return size;
}

/*-----------------------------------------------
 * Verify card password (authentication)
 *-----------------------------------------------*/
u_char MFRC522_Auth(u_char authMode, u_char BlockAddr, u_char *Sectorkey, u_char *serNum)
{
    u_char status;
    uint recvBits;
    u_char i;
    u_char buff[12];

    /* Command: authMode + BlockAddr + SectorKey[6] + UID[4] */
    buff[0] = authMode;
    buff[1] = BlockAddr;
    for (i = 0; i < 6; i++)
        buff[i + 2] = *(Sectorkey + i);
    for (i = 0; i < 4; i++)
        buff[i + 8] = *(serNum + i);

    status = MFRC522_ToCard(PCD_AUTHENT, buff, 12, buff, &recvBits);

    if ((status != MI_OK) || (!(Read_MFRC522(Status2Reg) & 0x08)))
        status = MI_ERR;

    return status;
}

/*-----------------------------------------------
 * Read one block (16 bytes) from card
 *-----------------------------------------------*/
u_char MFRC522_Read(u_char blockAddr, u_char *recvData)
{
    u_char status;
    uint unLen;

    recvData[0] = PICC_READ;
    recvData[1] = blockAddr;
    CalulateCRC(recvData, 2, &recvData[2]);
    status = MFRC522_ToCard(PCD_TRANSCEIVE, recvData, 4, recvData, &unLen);

    if ((status != MI_OK) || (unLen != 0x90))
        status = MI_ERR;

    return status;
}

/*-----------------------------------------------
 * Write one block (16 bytes) to card
 *-----------------------------------------------*/
u_char MFRC522_Write(u_char blockAddr, u_char *writeData)
{
    u_char status;
    uint recvBits;
    u_char i;
    u_char buff[18];

    buff[0] = PICC_WRITE;
    buff[1] = blockAddr;
    CalulateCRC(buff, 2, &buff[2]);
    status = MFRC522_ToCard(PCD_TRANSCEIVE, buff, 4, buff, &recvBits);

    /* 校验: MIFARE ACK 为 4 bit (0x0A) */
    if ((status != MI_OK) || (recvBits != 4) || ((buff[0] & 0x0F) != 0x0A))
        status = MI_ERR;

    if (status == MI_OK)
    {
        for (i = 0; i < 16; i++)
            buff[i] = *(writeData + i);
        CalulateCRC(buff, 16, &buff[16]);
        status = MFRC522_ToCard(PCD_TRANSCEIVE, buff, 18, buff, &recvBits);

        if ((status != MI_OK) || (recvBits != 4) || ((buff[0] & 0x0F) != 0x0A))
            status = MI_ERR;
    }

    return status;
}

/*-----------------------------------------------
 * CRC calculation via MFRC522 hardware
 *-----------------------------------------------*/
void CalulateCRC(u_char *pIndata, u_char len, u_char *pOutData)
{
    u_char i, n;

    ClearBitMask(DivIrqReg, 0x04);          /* CRCIrq = 0 */
    SetBitMask(FIFOLevelReg, 0x80);         /* Flush FIFO pointer */

    /* Write data to FIFO */
    for (i = 0; i < len; i++)
        Write_MFRC522(FIFODataReg, *(pIndata + i));

    Write_MFRC522(CommandReg, PCD_CALCCRC);

    /* Wait for CRC calculation to complete */
    i = 0xFF;
    do
    {
        n = Read_MFRC522(DivIrqReg);
        i--;
    }
    while ((i != 0) && !(n & 0x04));        /* Wait for CRCIrq = 1 */

    /* Read CRC result */
    pOutData[0] = Read_MFRC522(CRCResultRegL);
    pOutData[1] = Read_MFRC522(CRCResultRegM);
}

/*-----------------------------------------------
 * Put card into HALT (sleep) state
 *-----------------------------------------------*/
void MFRC522_Halt(void)
{
    uint unLen;
    u_char buff[4];

    buff[0] = PICC_HALT;
    buff[1] = 0;
    CalulateCRC(buff, 2, &buff[2]);

    MFRC522_ToCard(PCD_TRANSCEIVE, buff, 4, buff, &unLen);
}

/*-----------------------------------------------
 * Stop Crypto1 (clear MFCrypto1On bit)
 *-----------------------------------------------*/
void MFRC522_StopCrypto1(void)
{
    ClearBitMask(Status2Reg, 0x08);
}
