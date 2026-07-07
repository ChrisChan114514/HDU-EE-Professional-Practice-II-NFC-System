/**
  ******************************************************************************
  * File Name          : gpio.h
  * Description        : This file contains all the functions prototypes for 
  *                      the gpio  
  ******************************************************************************
  * @attention
  *
  * <h2><center>&copy; Copyright (c) 2020 STMicroelectronics.
  * All rights reserved.</center></h2>
  *
  * This software component is licensed by ST under Ultimate Liberty license
  * SLA0044, the "License"; You may not use this file except in compliance with
  * the License. You may obtain a copy of the License at:
  *                             www.st.com/SLA0044
  *
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __gpio_H
#define __gpio_H
#ifdef __cplusplus
 extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* USER CODE BEGIN Private defines */
#define K1	0x01
#define K2	0x02
#define K3	0x04
#define	K4	0x08
#define K5	0x10
#define K6	0x20

/* USER CODE END Private defines */

void MX_GPIO_Init(void);

/* USER CODE BEGIN Prototypes */
void SetLeds(uint8_t sta, uint8_t nidx);
uint8_t GetKeyCode(void);
void Write595(uint8_t sel, uint8_t num, uint8_t bdot);
void Beep(uint8_t bon);
void BeepWriteOk(void);
void BeepReadFail(void);
void BeepReadOk(void);
void BeepClearCard(void);
void BeepCardDetect(void);	/* CARD? 探卡成功: 2.3KHz, 0.3s */
void SegSelfTest_Init(void);
void SegSelfTest_SetCode(uint8_t code, uint8_t isError);
void SegSelfTest_Show(void);

/* USER CODE END Prototypes */

#ifdef __cplusplus
}
#endif
#endif /*__ pinoutConfig_H */

/**
  * @}
  */

/**
  * @}
  */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
