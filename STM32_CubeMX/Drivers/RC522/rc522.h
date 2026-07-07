#ifndef __RC522_H
#define __RC522_H

#include "main.h"
#include "stm32f4xx_hal.h"

/* Type definitions for RC522 driver */
typedef unsigned char  u_char;
typedef unsigned int   uint;

/* Maximum length of the array */
#define MAX_LEN 16

/*-------------------------------------------
 * RC522 Hardware Pin Definitions
 * RST  -> PA2
 * MISO -> PA1
 * MOSI -> PC4
 * SCK  -> PB11
 * NSS  -> PB13
 *-------------------------------------------*/
#define RC522_RST_PIN        GPIO_PIN_2
#define RC522_RST_PORT       GPIOA
#define RC522_MISO_PIN       GPIO_PIN_1
#define RC522_MISO_PORT      GPIOA
#define RC522_MOSI_PIN       GPIO_PIN_4
#define RC522_MOSI_PORT      GPIOC
#define RC522_SCK_PIN        GPIO_PIN_11
#define RC522_SCK_PORT       GPIOB
#define RC522_NSS_PIN        GPIO_PIN_13
#define RC522_NSS_PORT       GPIOB

/* Software SPI macros */
#define RC522_NSS_LOW()     HAL_GPIO_WritePin(RC522_NSS_PORT, RC522_NSS_PIN, GPIO_PIN_RESET)
#define RC522_NSS_HIGH()    HAL_GPIO_WritePin(RC522_NSS_PORT, RC522_NSS_PIN, GPIO_PIN_SET)
#define RC522_SCK_LOW()     HAL_GPIO_WritePin(RC522_SCK_PORT, RC522_SCK_PIN, GPIO_PIN_RESET)
#define RC522_SCK_HIGH()    HAL_GPIO_WritePin(RC522_SCK_PORT, RC522_SCK_PIN, GPIO_PIN_SET)
#define RC522_MOSI_LOW()    HAL_GPIO_WritePin(RC522_MOSI_PORT, RC522_MOSI_PIN, GPIO_PIN_RESET)
#define RC522_MOSI_HIGH()   HAL_GPIO_WritePin(RC522_MOSI_PORT, RC522_MOSI_PIN, GPIO_PIN_SET)
#define RC522_MISO_READ()   HAL_GPIO_ReadPin(RC522_MISO_PORT, RC522_MISO_PIN)

/* RST pin control */
#define RC522_RST_LOW()     HAL_GPIO_WritePin(RC522_RST_PORT, RC522_RST_PIN, GPIO_PIN_RESET)
#define RC522_RST_HIGH()    HAL_GPIO_WritePin(RC522_RST_PORT, RC522_RST_PIN, GPIO_PIN_SET)

/*-------------------------------------------
 * MF522 Command word
 *-------------------------------------------*/
#define PCD_IDLE              0x00    /* No action; Cancel the current command */
#define PCD_AUTHENT           0x0E    /* Authentication Key */
#define PCD_RECEIVE           0x08    /* Receive Data */
#define PCD_TRANSMIT          0x04    /* Transmit data */
#define PCD_TRANSCEIVE        0x0C    /* Transmit and receive data */
#define PCD_RESETPHASE        0x0F    /* Reset */
#define PCD_CALCCRC           0x03    /* CRC Calculate */

/* Mifare_One card command word */
#define PICC_REQIDL           0x26    /* find the antenna area does not enter hibernation */
#define PICC_REQALL           0x52    /* find all the cards antenna area */
#define PICC_ANTICOLL         0x93    /* anti-collision */
#define PICC_SElECTTAG        0x93    /* election card */
#define PICC_AUTHENT1A        0x60    /* authentication key A */
#define PICC_AUTHENT1B        0x61    /* authentication key B */
#define PICC_READ             0x30    /* Read Block */
#define PICC_WRITE            0xA0    /* write block */
#define PICC_DECREMENT        0xC0    /* debit */
#define PICC_INCREMENT        0xC1    /* recharge */
#define PICC_RESTORE          0xC2    /* transfer block data to the buffer */
#define PICC_TRANSFER         0xB0    /* save the data in the buffer */
#define PICC_HALT             0x50    /* Sleep */

/* Error codes returned when communicating with MFRC522 */
#define MI_OK                 0
#define MI_NOTAGERR           1
#define MI_ERR                2

/*-------------------------------------------
 * MFRC522 Register Addresses
 *-------------------------------------------*/
/* Page 0: Command and Status */
#define CommandReg            0x01
#define CommIEnReg            0x02
#define DivlEnReg             0x03
#define CommIrqReg            0x04
#define DivIrqReg             0x05
#define ErrorReg              0x06
#define Status1Reg            0x07
#define Status2Reg            0x08
#define FIFODataReg           0x09
#define FIFOLevelReg          0x0A
#define WaterLevelReg         0x0B
#define ControlReg            0x0C
#define BitFramingReg         0x0D
#define CollReg               0x0E

/* Page 1: Command */
#define ModeReg               0x11
#define TxModeReg             0x12
#define RxModeReg             0x13
#define TxControlReg          0x14
#define TxAutoReg             0x15
#define TxSelReg              0x16
#define RxSelReg              0x17
#define RxThresholdReg        0x18
#define DemodReg              0x19
#define MifareReg             0x1C
#define SerialSpeedReg        0x1F

/* Page 2: CFG */
#define CRCResultRegM         0x21
#define CRCResultRegL         0x22
#define ModWidthReg           0x24
#define RFCfgReg              0x26
#define GsNReg                0x27
#define CWGsPReg              0x28
#define ModGsPReg             0x29
#define TModeReg              0x2A
#define TPrescalerReg         0x2B
#define TReloadRegH           0x2C
#define TReloadRegL           0x2D
#define TCounterValueRegH     0x2E
#define TCounterValueRegL     0x2F

/* Page 3: Test Register */
#define TestSel1Reg           0x31
#define TestSel2Reg           0x32
#define TestPinEnReg          0x33
#define TestPinValueReg       0x34
#define TestBusReg            0x35
#define AutoTestReg           0x36
#define VersionReg            0x37
#define AnalogTestReg         0x38
#define TestDAC1Reg           0x39
#define TestDAC2Reg           0x3A
#define TestADCReg            0x3B

/*-------------------------------------------
 * Function prototypes
 *-------------------------------------------*/
void RC522_GPIO_Init(void);
void RC522_SW_SPI_Init(void);
u_char RC522_SW_SPI_ReadWrite(u_char data);

void Write_MFRC522(u_char addr, u_char val);
u_char Read_MFRC522(u_char addr);
void SetBitMask(u_char reg, u_char mask);
void ClearBitMask(u_char reg, u_char mask);
void AntennaOn(void);
void AntennaOff(void);
void MFRC522_Reset(void);
void MFRC522_Init(void);
u_char MFRC522_Request(u_char reqMode, u_char *TagType);
u_char MFRC522_ToCard(u_char command, u_char *sendData, u_char sendLen, u_char *backData, uint *backLen);
u_char MFRC522_Anticoll(u_char *serNum);
void CalulateCRC(u_char *pIndata, u_char len, u_char *pOutData);
u_char MFRC522_SelectTag(u_char *serNum);
u_char MFRC522_Auth(u_char authMode, u_char BlockAddr, u_char *Sectorkey, u_char *serNum);
u_char MFRC522_Read(u_char blockAddr, u_char *recvData);
u_char MFRC522_Write(u_char blockAddr, u_char *writeData);
void MFRC522_Halt(void);
void MFRC522_StopCrypto1(void);

#endif /* __RC522_H */
