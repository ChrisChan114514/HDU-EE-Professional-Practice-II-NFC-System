/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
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
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */     
#include "gpio.h"
#include "adc.h"
#include "DS_18B20.h"
//#include "dht11.h"
//#include "MPU6050.h"
#include "usart.h"
#include "GUI.h"
#include "rc522.h"
#include "nfc_attendance.h"
#include "rtc_if.h"
#include "oled_ui.h"
#include "card_writer.h"
#include <string.h>

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
extern GUI_FLASH const GUI_FONT GUI_FontHZ_FangSong_16;
extern GUI_FLASH const GUI_FONT GUI_FontHZ_FangSong_32;

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
__IO uint8_t dis = 0;			/* 数码管显示状态 (保留，按键任务使用) */
__IO uint16_t bcnt = 0;			/* 蜂鸣器计数 */
__IO uint16_t val[20];			/* DMA ADC 采集数据缓冲 */
__IO uint16_t adval = 0;		/* AD 滤波值 */
__IO uint8_t initmpu = 0;
__IO uint8_t mpudis = 0;
__IO float fds = 0;				/* DS18B20 温度 */

/* USER CODE END Variables */
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .priority = (osPriority_t) osPriorityNormal,
  .stack_size = 256 * 4
};
/* Definitions for myKeyTask */
osThreadId_t myKeyTaskHandle;
const osThreadAttr_t myKeyTask_attributes = {
  .name = "myKeyTask",
  .priority = (osPriority_t) osPriorityLow,
  .stack_size = 256 * 4
};
/* Definitions for myDataTask */
osThreadId_t myDataTaskHandle;
const osThreadAttr_t myDataTask_attributes = {
  .name = "myDataTask",
  .priority = (osPriority_t) osPriorityLow,
  .stack_size = 1024 * 4
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
   
/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);
void StartKeyTask(void *argument);
void StartDataTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */
       
  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* creation of myKeyTask */
  myKeyTaskHandle = osThreadNew(StartKeyTask, NULL, &myKeyTask_attributes);

  /* creation of myDataTask */
  myDataTaskHandle = osThreadNew(StartDataTask, NULL, &myDataTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  *         OLED UI + NFC Polling + RTC Clock
  * @param  argument: Not used 
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
	uint32_t nfc_tick = 0;
	uint32_t clock_tick = 0;
	uint32_t phase_tick;
	uint32_t last_second = 0xFF;
	NfcCardData_t card;
	NfcEvent_t event;
	RtcTime_t rtc_time;
	AttendanceInfo_t att_info;
	UiState_t ui_state;
	uint8_t rtc_ok;
	
	/* ---- 初始化 ---- */
	GUI_Init();
	OLED_UI_Init();
	CardWriter_Init();
	memset(&rtc_time, 0, sizeof(rtc_time));
	
	/* ---- 阶段1: OLED 启动画面 ---- */
	OLED_UI_ShowBoot();
	osDelay(2000);
	
	/* ---- 阶段2: 数码管自检序列 (POST) ---- */
	SegSelfTest_Init();
	
	if (rc522_detected) {
		SegSelfTest_SetCode(1, 0);
		phase_tick = HAL_GetTick();
		while (HAL_GetTick() - phase_tick < 500) {
			SegSelfTest_Show();
			osDelay(5);
		}
		
		SegSelfTest_SetCode(2, 0);
		NfcCard_Init();
		phase_tick = HAL_GetTick();
		while (HAL_GetTick() - phase_tick < 500) {
			SegSelfTest_Show();
			osDelay(5);
		}
		
		SegSelfTest_SetCode(0xAA, 0);
		phase_tick = HAL_GetTick();
		while (HAL_GetTick() - phase_tick < 1000) {
			SegSelfTest_Show();
			osDelay(5);
		}
	} else {
		SegSelfTest_SetCode(1, 1);
	}
	
	/* ---- 阶段3: 检查 RTC 配置，进入主界面 ---- */
	rtc_ok = RTC_IsConfigured();
	if (!rtc_ok) {
		/* RTC 未配置: 使用默认时间 2026-07-02 08:00:00 Thu. */
		rtc_time.year    = 26;
		rtc_time.month   = 7;
		rtc_time.date    = 2;
		rtc_time.hour    = 8;
		rtc_time.minute  = 0;
		rtc_time.second  = 0;
		rtc_time.weekday = RTC_CalcWeekday(rtc_time.year, rtc_time.month, rtc_time.date);
		RTC_SetTime(&rtc_time);
		rtc_ok = 1;
		printf("[UI] RTC not configured, init default time: 20%02d-%02d-%02d W%d\r\n",
		       rtc_time.year, rtc_time.month, rtc_time.date, rtc_time.weekday);
	} else {
		RTC_GetTime(&rtc_time);
		printf("[UI] RTC OK: 20%02d-%02d-%02d %02d:%02d:%02d\r\n",
		       rtc_time.year, rtc_time.month, rtc_time.date,
		       rtc_time.hour, rtc_time.minute, rtc_time.second);
	}
	
	/* 进入时钟待机界面 */
	SetLeds(0x80, 0);   /* L8 亮 = 空闲 */
	OLED_UI_ShowClock(&rtc_time);
	clock_tick = HAL_GetTick();

  /* ================================================================
   * 主循环
   * ================================================================ */
  for(;;)
  {
	/* 数码管自检已完成，不再扫描 (节省任务周期) */
	
	/* ---- 处理串口写卡命令 ---- */
	if (CardWriter_IsCmdReady()) {
		CardWriter_ProcessLine(NULL);
	}

	/* ---- NFC 冻结超时检测 (每 1s) ---- */
	if (HAL_GetTick() - clock_tick >= 1000) {
		CardWriter_CheckTimeout();
	}
	
	ui_state = OLED_UI_GetState();
	
	/* ---- NFC 写卡冻结: OLED 显示 Writing 遗嘱信息 (每迭代检查, 即时响应) ---- */
	{
		static uint8_t was_frozen = 0;
		uint8_t is_frozen = CardWriter_IsNfcFrozen();
		if (is_frozen && !was_frozen && ui_state == UI_CLOCK) {
			OLED_UI_ShowWriting();
		}
		if (!is_frozen && was_frozen && ui_state == UI_CLOCK) {
			OLED_UI_ShowClock(&rtc_time);
			last_second = 0xFF;  /* 强制刷新 */
		}
		was_frozen = is_frozen;
	}
	
	/* ---- RTC 时钟刷新 (每秒一次) ---- */
	if (rtc_ok && (HAL_GetTick() - clock_tick >= 1000)) {
		clock_tick = HAL_GetTick();
		RTC_GetTime(&rtc_time);
		
		/* 只在时钟界面刷新 (NFC写卡时跳过, 考勤界面由事件驱动) */
		if (ui_state == UI_CLOCK && rtc_time.second != last_second &&
		    !CardWriter_IsNfcFrozen()) {
			last_second = rtc_time.second;
			OLED_UI_ShowClock(&rtc_time);
		}
	}
	
	/* ---- 考勤界面超时自动返回 (仅有效刷卡时执行) ---- */
	if (ui_state == UI_ATTENDANCE_OK || ui_state == UI_ATTENDANCE_BLANK ||
	    ui_state == UI_ATTENDANCE_FAIL) {
		if (OLED_UI_CheckAttendanceTimeout()) {
			SetLeds(0x80, 0);  /* L8 亮 = 空闲 */
			OLED_UI_ShowClock(&rtc_time);
			ui_state = UI_CLOCK;
			last_second = 0xFF;  /* 强制刷新时钟 */
		}
	}
	
	/* ---- NFC 刷卡轮询 (每200ms一次, 时钟界面 + NFC未冻结时执行) ---- */
	if (rc522_detected && ui_state == UI_CLOCK &&
	    !CardWriter_IsNfcFrozen() &&
	    (HAL_GetTick() - nfc_tick >= 200)) {
		nfc_tick = HAL_GetTick();
		event = NfcCard_Poll(&card);
		
		switch (event) {
			case NFC_EVENT_NEW_CARD:
				/* ---- 有效刷卡 ---- */
				if (card.data_valid) {
					/* 成功: 构建考勤信息并展示 */
					BeepReadOk();
					SetLeds(0x10, 0);  /* L5 亮 = 刷卡成功 */
					OLED_UI_BuildAttendanceInfo(&att_info, &card, &rtc_time);
					OLED_UI_LoadBitmaps(card.uid, card.card_type);  /* 读头像+姓名位图 */
					OLED_UI_ShowAttendanceOk(&att_info);
					printf("[NFC] Card OK: ID=%s, Name=%s, Dept=%s, Time=%s\r\n",
					       att_info.emp_id, att_info.name,
					       att_info.dept, att_info.time_str);
				} else {
					/* 空白卡: 显示卡UID */
					BeepReadFail();
					SetLeds(0x60, 0);  /* L6+L7 亮 = 刷卡失败 */
					OLED_UI_ShowAttendanceFail("未授权空白卡");
					printf("[NFC] Blank card: UID=%02X%02X%02X%02X\r\n",
					       card.uid[0], card.uid[1], card.uid[2], card.uid[3]);
				}
				break;
				
			case NFC_EVENT_REPEAT:
				/* 重复刷卡: 仅在串口输出，不刷新界面 */
				printf("[NFC] Repeat card filtered\r\n");
				break;
				
			case NFC_EVENT_INVALID:
				/* 无效卡 */
				BeepReadFail();
				SetLeds(0x60, 0);  /* L6+L7 亮 = 刷卡失败 */
				OLED_UI_ShowAttendanceFail("卡片数据无效");
				printf("[NFC] Invalid card\r\n");
				break;
				
			case NFC_EVENT_READ_ERROR:
				/* 通信错误 — 忽略 */
				break;

			default:
				break;
		}
	}
	
    osDelay(50);  /* 50ms 主循环周期 */
  }
  /* USER CODE END StartDefaultTask */
}

/* USER CODE BEGIN Header_StartKeyTask */
/**
* @brief Function implementing the myKeyTask thread.
* 按键功能:
*   时钟界面:
*     K1: 清卡
*     K2: 写示例卡
*     K3: 进入时间设置
*   时间设置界面:
*     K1: 当前字段值+1
*     K2: 当前字段值-1
*     K3: 切换到下一字段
*     K4: 保存并退出
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartKeyTask */
void StartKeyTask(void *argument)
{
  /* USER CODE BEGIN StartKeyTask */
	uint8_t key = 0;
	uint8_t write_result;
	UiState_t ui_state;
	RtcTime_t rtc_time;
	TimeSetField_t ts_field = TS_HOUR;
	uint8_t in_time_set = 0;

  /* Infinite loop */
  for(;;)
  {
		key = GetKeyCode();
		if (key > 0)
		{
			osDelay(100);
			if (GetKeyCode() == key)
			{
				ui_state = OLED_UI_GetState();
				
				/* ============================================
				 * 时间设置模式
				 * ============================================ */
				if (ui_state == UI_TIME_SET) {
					switch (key) {
						case K1:  /* 值 +1 (不重读RTC，使用本地缓存) */
							switch (ts_field) {
								case TS_HOUR:
									rtc_time.hour = (rtc_time.hour + 1) % 24;
									break;
								case TS_MINUTE:
									rtc_time.minute = (rtc_time.minute + 1) % 60;
									break;
								case TS_DATE:
									rtc_time.date = (rtc_time.date % 31) + 1;
									break;
								case TS_MONTH:
									rtc_time.month = (rtc_time.month % 12) + 1;
									break;
								case TS_YEAR:
									rtc_time.year = (rtc_time.year % 99) + 1;
									break;
								default: break;
							}
							OLED_UI_ShowTimeSet(&rtc_time, ts_field);
							printf("[TIME] Field %d++\r\n", ts_field);
							break;
							
						case K2:  /* 值 -1 (不重读RTC，使用本地缓存) */
							switch (ts_field) {
								case TS_HOUR:
									rtc_time.hour = (rtc_time.hour == 0) ? 23 : rtc_time.hour - 1;
									break;
								case TS_MINUTE:
									rtc_time.minute = (rtc_time.minute == 0) ? 59 : rtc_time.minute - 1;
									break;
								case TS_DATE:
									rtc_time.date = (rtc_time.date <= 1) ? 31 : rtc_time.date - 1;
									break;
								case TS_MONTH:
									rtc_time.month = (rtc_time.month <= 1) ? 12 : rtc_time.month - 1;
									break;
								case TS_YEAR:
									rtc_time.year = (rtc_time.year <= 1) ? 99 : rtc_time.year - 1;
									break;
								default: break;
							}
							OLED_UI_ShowTimeSet(&rtc_time, ts_field);
							printf("[TIME] Field %d--\r\n", ts_field);
							break;
							
						case K3:  /* 下一字段 */
							ts_field = (TimeSetField_t)((ts_field + 1) % TS_CONFIRM);
							OLED_UI_ShowTimeSet(&rtc_time, ts_field);
							printf("[TIME] Move to field %d\r\n", ts_field);
							break;
							
						case K4:  /* 保存本地缓存的时间到 RTC */
							{
								/* 直接用本地修改过的 rtc_time，不从硬件重读 */
								rtc_time.weekday = RTC_CalcWeekday(rtc_time.year, rtc_time.month, rtc_time.date);
								RTC_SetTime(&rtc_time);
								OLED_UI_SetState(UI_CLOCK);
								SetLeds(0x80, 0);  /* L8 亮 = 空闲 */
								in_time_set = 0;
								BeepWriteOk();
								printf("[TIME] Time saved: 20%02d-%02d-%02d %02d:%02d:%02d W%d\r\n",
								       rtc_time.year, rtc_time.month, rtc_time.date,
								       rtc_time.hour, rtc_time.minute, rtc_time.second,
								       rtc_time.weekday);
							}
							break;
							
						default:
							break;
					}
				}
				/* ============================================
				 * 时钟待机模式
				 * ============================================ */
				else if (ui_state == UI_CLOCK) {
					switch (key)
					{
						case K1:
							/* K1: 清卡 — 清除卡片全部信息 */
							printf("[KEY] K1 pressed — clear card\r\n");
							write_result = NfcCard_ClearCard();
							if (write_result) {
								BeepClearCard();
								printf("[KEY] Clear SUCCESS\r\n");
							} else {
								BeepReadFail();
								printf("[KEY] Clear FAILED\r\n");
							}
							break;
							
						case K2:
							/* K2: 写卡 — 写入示例人员信息 */
							printf("[KEY] K2 pressed — start write sample card\r\n");
							write_result = NfcCard_WriteSample();
							if (write_result) {
								BeepWriteOk();
								printf("[KEY] Write SUCCESS\r\n");
							} else {
								BeepReadFail();
								printf("[KEY] Write FAILED\r\n");
							}
							break;
							
						case K3:
							/* K3: 进入时间设置模式 */
							printf("[KEY] K3 pressed — enter time set mode\r\n");
							RTC_GetTime(&rtc_time);
							ts_field = TS_HOUR;
							SetLeds(0x08, 0);  /* L4 亮 = 时钟调整 */
							OLED_UI_ShowTimeSet(&rtc_time, ts_field);
							in_time_set = 1;
							BeepReadOk();
							break;
							
						case K4:
							{
								NfcAttendanceMode_t old_mode = OLED_UI_GetAttendanceMode();
								NfcAttendanceMode_t new_mode = (NfcAttendanceMode_t)(((uint8_t)old_mode + 1U) % 3U);
								RtcTime_t t;
								OLED_UI_SetAttendanceMode(new_mode);
								RTC_GetTime(&t);
								OLED_UI_ShowClock(&t);
								BeepReadOk();
								printf("[KEY] K4 pressed - mode cycle: %d -> %d\r\n",
								       (int)old_mode, (int)new_mode);
							}
							break;
							
						default:
							break;
					}
				}
				/* ============================================
				 * 考勤结果界面: K3/K4 手动返回时钟
				 * ============================================ */
				else if (ui_state == UI_ATTENDANCE_OK ||
				         ui_state == UI_ATTENDANCE_BLANK ||
				         ui_state == UI_ATTENDANCE_FAIL) {
					if (key == K3 || key == K4) {
						RtcTime_t t;
						RTC_GetTime(&t);
						OLED_UI_ShowClock(&t);
						printf("[KEY] Manual return to clock\r\n");
					}
				}
			}
		}
		
    osDelay(10);
  }
  /* USER CODE END StartKeyTask */
}

/* USER CODE BEGIN Header_StartDataTask */
/**
* @brief Function implementing the myDataTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartDataTask */
void StartDataTask(void *argument)
{
  /* USER CODE BEGIN StartDataTask */
	HAL_ADC_Start_DMA(&hadc1, (uint32_t *)val, 20);
	
  /* Infinite loop */
  for(;;)
  {
    osDelay(10);
  }
  /* USER CODE END StartDataTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
     
void _beep(uint16_t timelen)
{
	bcnt = timelen;
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
//	if (GPIO_Pin == SW5_Pin)
//	{
//		if (!bcnt)
//		{
//			_beep(50);
//			printf("SW5 Pressed!\n");
//		}
//	}
//	else if (GPIO_Pin == SW6_Pin)
//	{
//		if (!bcnt)
//		{
//			_beep(100);
//			printf("SW6 Pressed!\n");
//		}
//	}
//	else if (GPIO_Pin == TOUCH_Pin)
//	{
//		if (!bcnt)
//		{
//			_beep(150);
//			printf("TOUCH Pressed!\n");
//		}
//	}
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef* hadc) {
  int i;
  uint16_t sum = 0;			// 20�βɼ������ۼӺ�
  for (i = 0; i < 20; ++i)
    sum += val[i];
  adval = sum / 20;			// ��ֵ�˲�
}

/* USER CODE END Application */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
