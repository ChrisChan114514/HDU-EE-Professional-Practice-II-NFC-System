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
__IO uint8_t dir = 0;			// 流水灯方向
__IO uint8_t showsta = 1;	// 是否显示流水灯
__IO uint8_t dis = 0;			// 数码管显示状态
__IO uint16_t bcnt = 0;
__IO uint16_t val[20];		// DMA传输采集数据缓冲数组，默认每次传输一个16位数据
__IO uint16_t adval = 0;	// AD采集均值滤波结果
__IO uint8_t initmpu = 0;
__IO uint8_t mpudis = 0;	// 0显示fax，1显示fay，2显示faz
__IO float fds = 0;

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
  * @param  argument: Not used 
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
	GUI_Init();
	GUI_SetFont(&GUI_FontHZ_FangSong_32);
	GUI_DispStringAt("您好OLED", 0, 20);
	GUI_Update();
  osDelay(1000);
	GUI_SetFont(&GUI_FontHZ_FangSong_16);

  /* Infinite loop */
	char buf[100];
	uint8_t sta = 0x01;
	uint32_t tick, oldt = 0, sec = 0, min = 0, hour = 0;
	uint32_t cnt = 0;
	uint16_t adavg = 0;
	uint32_t adsum = 0;
	uint16_t adcnt = 0;
	
  for(;;)
  {
		tick = HAL_GetTick() / 10;
		{	// 数码管显示
			sec = tick / 100;
			min = sec / 60;
			hour = sec / 3600;
			sec %= 60;
			min %= 60;
			
			switch (dis)
			{
				default:
				case 0:
					GUI_ClearRect(0, 0, GUI_XMAX, 16);
					sprintf(buf, "%02d分%02d秒%02d", min, sec, tick % 100);
					GUI_DispStringAt(buf, 0, 0);
					
					GUI_Update();
					break;
				case 1:
					GUI_ClearRect(0, 0, GUI_XMAX, 16);
					sprintf(buf, "%02d小时%02d分%02d秒", hour, min, sec);
					GUI_DispStringAt(buf, 0, 0);
					GUI_Update();
					break;
				case 2:
					GUI_ClearRect(0, 0, GUI_XMAX, 16);
					sprintf(buf, "%02d小时%02d分%02d秒%02d", hour, min, sec, tick % 100);
					GUI_DispStringAt(buf, 0, 0);
					GUI_Update();
					break;
				case 3:
					GUI_ClearRect(0, 0, GUI_XMAX, 16);
					sprintf(buf, "计数：%d", cnt);
					GUI_DispStringAt(buf, 0, 0);
					GUI_Update();
					++cnt;
					break;
				case 4:	// MIC_ADC
				{
					if (adcnt < 10)
					{
						adsum += adval;
						if (++adcnt == 10)
						{
							adavg = adsum / 10;
							adcnt = 0;
							adsum = 0;
						}
					}
					GUI_ClearRect(0, 0, GUI_XMAX, 16);
					sprintf(buf, "AD采样值：%d", adavg);
					GUI_DispStringAt(buf, 0, 0);
					GUI_Update();
				}
					break;
				case 5:	// DS_18B20
				{
					GUI_ClearRect(0, 0, GUI_XMAX, 16);
					sprintf(buf, "温度：%.1f℃", fds);
					GUI_DispStringAt(buf, 0, 0);
					GUI_Update();
				}
					break;
				case 6:	// HDU logo
				{
				}
					break;
			}
		}
		
		if (oldt != tick / 10)
		{	// 流水灯显示
			oldt = tick / 10;
			if (showsta)
			{
				if (dir)
				{
					if (0x80 == sta)
						sta = 0x01;
					else
						sta <<= 1;
				}
				else
				{
					if (0x01 == sta)
						sta = 0x80;
					else
						sta >>= 1;
				}
				SetLeds(sta, 0);
			}
		}
		
    osDelay(1);
  }
  /* USER CODE END StartDefaultTask */
}

/* USER CODE BEGIN Header_StartKeyTask */
/**
* @brief Function implementing the myKeyTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartKeyTask */
void StartKeyTask(void *argument)
{
  /* USER CODE BEGIN StartKeyTask */
	uint8_t key = 0;

  /* Infinite loop */
  for(;;)
  {
		key = GetKeyCode();
		if (key > 0)
		{
			osDelay(100);
			if (GetKeyCode() == key)
			{
				switch (key)
				{
					default:
						break;
					case K1:
						bcnt = 100;
						break;
					case K4:
						bcnt = 200;
						break;
					case K2:
						if (mpudis > 0)
							-- mpudis;
						dir = 0;
						break;
					case K3:
						if (mpudis < 2)
							++ mpudis;
						dir = 1;
						break;
					case K5:
						if (dis > 0)
							--dis;
						break;
					case K6:
						if (dis < 6)
							++dis;
						break;
				}
			}
		}
		else
		{
			if (bcnt > 0)
				Beep(bcnt--);
		}
		
    osDelay(1);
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
	uint8_t initds = 0, initdht = 0;
//	initmpu = MPU_init(); 

  for(;;)
  {
		if (5 == dis)
		{
			if (!initds)
			{
				ds18b20_init();
				initds = 1;
			}
			else
			{
				fds = ds18b20_read();
				printf("temp=%3.1f\n", fds);
			}
			osDelay(100);
		}
		else
		{
			initds = 0;
			if (4 == dis)
			{
				if (adval < 100)
				{
					printf("adval=%d\n", adval);
					showsta = !showsta;
					printf("--------showsta=%d\n", showsta);
					osDelay(1000);
				}
			}
		}
		// AD数据采集
		{
//			uint16_t adval1, adval2;
//			HAL_ADC_Start(&hadc2);
//			HAL_ADC_PollForConversion(&hadc2, 10);
//			adval1 = HAL_ADC_GetValue(&hadc2);
//			
//			HAL_ADC_Start(&hadc2);
//			HAL_ADC_PollForConversion(&hadc2, 10);
//			adval2 = HAL_ADC_GetValue(&hadc2);
//			printf("adval1=%d, adval2=%d, adval=%d\n", adval1, adval2, adval);
//			printf("adval=%d\n", adval);
		}
	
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
  uint16_t sum = 0;			// 20次采集数据累加和
  for (i = 0; i < 20; ++i)
    sum += val[i];
  adval = sum / 20;			// 均值滤波
}

/* USER CODE END Application */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
