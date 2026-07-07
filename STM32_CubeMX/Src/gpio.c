/**
  ******************************************************************************
  * File Name          : gpio.c
  * Description        : This file provides code for the configuration
  *                      of all used GPIO pins.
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

/* Includes ------------------------------------------------------------------*/
#include "gpio.h"
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/*----------------------------------------------------------------------------*/
/* Configure GPIO                                                             */
/*----------------------------------------------------------------------------*/
/* USER CODE BEGIN 1 */
/* USER CODE END 1 */

/** Configure pins as 
        * Analog 
        * Input 
        * Output
        * EVENT_OUT
        * EXTI
*/
void MX_GPIO_Init(void)
{

  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOE, L1_Pin|L2_Pin|L3_Pin|L4_Pin 
                          |L5_Pin|L6_Pin|L7_Pin|L8_Pin 
                          |DATA_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, SER_Pin|DISEN_Pin|A1_Pin|A2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, DISLK_Pin|SCK_Pin|A3_Pin|A0_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, I2C_SCL_Pin|I2C_SDA_Pin, GPIO_PIN_SET);

  /*Configure GPIO pins : PEPin PEPin PEPin PEPin */
  GPIO_InitStruct.Pin = SW2_Pin|SW3_Pin|SW4_Pin|SW1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pins : PEPin PEPin */
  GPIO_InitStruct.Pin = SW5_Pin|SW6_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pin : PtPin */
  GPIO_InitStruct.Pin = TOUCH_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(TOUCH_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : PEPin PEPin PEPin PEPin 
                           PEPin PEPin PEPin PEPin 
                           PEPin */
  GPIO_InitStruct.Pin = L1_Pin|L2_Pin|L3_Pin|L4_Pin 
                          |L5_Pin|L6_Pin|L7_Pin|L8_Pin 
                          |DATA_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pins : PCPin PCPin PCPin PCPin */
  GPIO_InitStruct.Pin = SER_Pin|DISEN_Pin|A1_Pin|A2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pins : PAPin PAPin PAPin PAPin */
  GPIO_InitStruct.Pin = DISLK_Pin|SCK_Pin|A3_Pin|A0_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : PtPin */
  GPIO_InitStruct.Pin = BEEP_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(BEEP_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : PBPin PBPin */
  GPIO_InitStruct.Pin = I2C_SCL_Pin|I2C_SDA_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* EXTI interrupt init*/
  HAL_NVIC_SetPriority(EXTI0_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(EXTI0_IRQn);

  HAL_NVIC_SetPriority(EXTI9_5_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);

}

/* USER CODE BEGIN 2 */
void SetLeds(uint8_t sta, uint8_t nidx)	// nidx 1��8��Ӧ�����ƣ�0��Ӧ���е�
{
	typedef struct {
		GPIO_TypeDef* port;
		uint16_t pin;
	} LED_INFO;
	const LED_INFO LedInfo[8] = {
		{L1_GPIO_Port, L1_Pin},
		{L2_GPIO_Port, L2_Pin},
		{L3_GPIO_Port, L3_Pin},
		{L4_GPIO_Port, L4_Pin},
		{L5_GPIO_Port, L5_Pin},
		{L6_GPIO_Port, L6_Pin},
		{L7_GPIO_Port, L7_Pin},
		{L8_GPIO_Port, L8_Pin}
	};
	
	if (0 == nidx)
	{
		uint8_t i;
		for(i = 0; i < 8; ++i)
			HAL_GPIO_WritePin(LedInfo[i].port, LedInfo[i].pin, (sta & (0x01 << i)) ? GPIO_PIN_RESET : GPIO_PIN_SET);
	}
	else if (nidx >= 1 && nidx <= 8)
	{
			HAL_GPIO_WritePin(LedInfo[nidx - 1].port, LedInfo[nidx - 1].pin, sta ? GPIO_PIN_RESET : GPIO_PIN_SET);
	}
}

uint8_t GetKeyCode(void)
{
	uint8_t ret = 0;
	if (HAL_GPIO_ReadPin(SW1_GPIO_Port, SW1_Pin) == GPIO_PIN_RESET)
		ret |= K1;
	else
		ret &= ~K1;
	if (HAL_GPIO_ReadPin(SW2_GPIO_Port, SW2_Pin) == GPIO_PIN_RESET)
		ret |= K2;
	else
		ret &= ~K2;
	if (HAL_GPIO_ReadPin(SW3_GPIO_Port, SW3_Pin) == GPIO_PIN_RESET)
		ret |= K3;
	else
		ret &= ~K3;
	if (HAL_GPIO_ReadPin(SW4_GPIO_Port, SW4_Pin) == GPIO_PIN_RESET)
		ret |= K4;
	else
		ret &= ~K4;
	
	if (HAL_GPIO_ReadPin(SW5_GPIO_Port, SW5_Pin) == GPIO_PIN_SET)
		ret |= K5;
	else
		ret &= ~K5;
	if (HAL_GPIO_ReadPin(SW6_GPIO_Port, SW6_Pin) == GPIO_PIN_SET)
		ret |= K6;
	else
		ret &= ~K6;
	
	return ret;
}

void Write595(uint8_t sel, uint8_t num, uint8_t bdot)
{
	// ��������ܣ�'0'��'7'��'8'��'F'
	static const uint8_t TAB[16] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 
																	0x7F,	0x6F, 0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71};
	
	// 74HC138����ߵ�ƽ�����������ʾ
	HAL_GPIO_WritePin(A3_GPIO_Port, A3_Pin, GPIO_PIN_RESET);
	uint8_t dat = TAB[num & 0x0F] | (bdot ? 0x80 : 0x00);
	if (2 == bdot)	// ����num��ֱֵ����ʾ0��255��Ӧ����
		dat = num;
	else if (3 == bdot || 4 == bdot)	// ֱ����ʾnum�ַ�
	{
		if (num >= '0' && num <= '9')
			dat = TAB[num - '0'];
		else if (num >= 'A' && num <= 'F')
			dat = TAB[num - 'A' + 10];
		else if (num >= 'a' && num <= 'f')
			dat = TAB[num - 'a' + 10];
		else
		{
			switch (num)
			{
				default:
					dat = 0;
					break;
				case 'p':
				case 'P':
					dat = 0x73;
					break;
				case 'H':
					dat = 0x76;
				case 'h':
					dat = 0x74;
					break;
				case 'L':
				case 'l':
					dat = 0x38;
					break;
				case 'O':
				case 'o':
					dat = 0x5C;
					break;
				case '-':
					dat = 0x40;
					break;
				case '=':
					dat = 0x48;
			}
		}
		if (4 == bdot)
			dat |= 0x80;
	}
	
	uint8_t i;
	for (i = 0; i < 8; ++i)
	{
		HAL_GPIO_WritePin(SCK_GPIO_Port, SCK_Pin, GPIO_PIN_RESET);
		HAL_GPIO_WritePin(SER_GPIO_Port, SER_Pin, (dat & 0x80) ? GPIO_PIN_SET : GPIO_PIN_RESET);
		dat <<= 1;
		HAL_GPIO_WritePin(SCK_GPIO_Port, SCK_Pin, GPIO_PIN_SET);
	}
	HAL_GPIO_WritePin(DISLK_GPIO_Port, DISLK_Pin, GPIO_PIN_RESET);
	HAL_GPIO_WritePin(DISLK_GPIO_Port, DISLK_Pin, GPIO_PIN_SET);
	
	HAL_GPIO_WritePin(A0_GPIO_Port, A0_Pin, (sel & 0x01) ? GPIO_PIN_SET : GPIO_PIN_RESET);
	HAL_GPIO_WritePin(A1_GPIO_Port, A1_Pin, (sel & 0x02) ? GPIO_PIN_SET : GPIO_PIN_RESET);
	HAL_GPIO_WritePin(A2_GPIO_Port, A2_Pin, GPIO_PIN_RESET);
	HAL_GPIO_WritePin(A3_GPIO_Port, A3_Pin, GPIO_PIN_SET);
}

void Beep(uint8_t bon)
{
	if (bon)
	{
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_SET);
		HAL_Delay(300);
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_RESET);
	}
}

/* 蜂鸣器 — 写卡成功: 0.3s, 高音 ~2kHz (250us on/off) */
void BeepWriteOk(void)
{
	uint16_t i;
	for (i = 0; i < 600; i++) {
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_SET);
		delayUS_DWT(250);
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_RESET);
		delayUS_DWT(250);
	}
}

/* 蜂鸣器 — 读卡失败: 0.3s, 低音 ~400Hz (1250us on/off) */
void BeepReadFail(void)
{
	uint16_t i;
	for (i = 0; i < 120; i++) {
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_SET);
		delayUS_DWT(1250);
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_RESET);
		delayUS_DWT(1250);
	}
}

/* 蜂鸣器 — 读卡成功: 0.3s, 中高音 ~1.5kHz (333us on/off) */
void BeepReadOk(void)
{
	uint16_t i;
	for (i = 0; i < 450; i++) {
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_SET);
		delayUS_DWT(333);
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_RESET);
		delayUS_DWT(333);
	}
}

/* 蜂鸣器 — 清卡: 0.3s, 中音 ~800Hz (625us on/off) */
void BeepClearCard(void)
{
	uint16_t i;
	for (i = 0; i < 240; i++) {
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_SET);
		delayUS_DWT(625);
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_RESET);
		delayUS_DWT(625);
	}
}

/* 蜂鸣器 — 探卡成功: 0.3s, 中音 ~1kHz (500us on/off) */
void BeepCardDetect(void)
{
	uint16_t i;
	for (i = 0; i < 300; i++) {
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_SET);
		delayUS_DWT(500);
		HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_RESET);
		delayUS_DWT(500);
	}
}

/* ================================================================
 * 数码管自检灯 (POST Code) 驱动
 * 参照电脑主板 Debug LED，显示外设自检编码
 * 正常: "01"~"99"   异常: "E01"~"E99"
 * ================================================================ */
static uint8_t seg_code = 0;       /* 当前自检编码 (1~99) */
static uint8_t seg_is_error = 0;   /* 0=正常, 1=错误(显示E前缀) */
static uint8_t seg_scan_pos = 0;   /* 当前扫描位 (0~3) */

/* 初始化自检显示 */
void SegSelfTest_Init(void)
{
	seg_code = 0;
	seg_is_error = 0;
	seg_scan_pos = 0;
}

/* 设置自检编码 */
void SegSelfTest_SetCode(uint8_t code, uint8_t isError)
{
	seg_code = code;
	seg_is_error = isError;
}

/* 动态扫描刷新数码管 — 每次调用刷一位，需周期性调用(≥200Hz) */
void SegSelfTest_Show(void)
{
	uint8_t digit;  /* 当前位要显示的字符 */

	if (seg_is_error) {
		/* 错误模式: 显示 "E" + 两位编码 → 共3位 */
		switch (seg_scan_pos) {
			case 0: digit = 'E'; break;
			case 1: digit = '0' + ((seg_code / 10) % 10); break;
			case 2: digit = '0' + (seg_code % 10); break;
			default: digit = ' '; break;
		}
	} else if (seg_code >= 0xA0) {
		/* 十六进制模式: 显示两位 hex (如 "AA") */
		uint8_t hi = (seg_code >> 4) & 0x0F;
		uint8_t lo = seg_code & 0x0F;
		switch (seg_scan_pos) {
			case 0: digit = (hi < 10) ? ('0' + hi) : ('A' + hi - 10); break;
			case 1: digit = (lo < 10) ? ('0' + lo) : ('A' + lo - 10); break;
			default: digit = ' '; break;
		}
	} else {
		/* 正常模式: 显示两位编码 → 占前2位 */
		switch (seg_scan_pos) {
			case 0: digit = '0' + ((seg_code / 10) % 10); break;
			case 1: digit = '0' + (seg_code % 10); break;
			default: digit = ' '; break;
		}
	}

	Write595(seg_scan_pos, digit, (digit == ' ') ? 0 : 3);

	/* 切换到下一位，循环扫描 */
	if (++seg_scan_pos >= 4)
		seg_scan_pos = 0;
}

/* USER CODE END 2 */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
