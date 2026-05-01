/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32c0xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#ifdef DEBUG
#include <stdio.h>
#endif

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

extern ADC_HandleTypeDef hadc1;
extern DMA_HandleTypeDef hdma_adc1;

extern FDCAN_HandleTypeDef hfdcan1;

extern I2C_HandleTypeDef hi2c1;

extern TIM_HandleTypeDef htim1;
extern TIM_HandleTypeDef htim14;

extern UART_HandleTypeDef huart1;

// button management
typedef struct SwitchState {
  uint8_t current_status;
  uint8_t prev_status;
  uint8_t debouncing;
  uint32_t change_time;
} switch_state_t;

#ifdef DEBUG
extern char error_message[256];
#define __FILENAME__ (__builtin_strrchr(__FILE__, '/') ? __builtin_strrchr(__FILE__, '/') + 1 : __FILE__)
#define HandleError(format, ...) do {                                             \
      snprintf(error_message, sizeof(error_message),                              \
               "[%s:%d] " format "\r\n", __FILENAME__, __LINE__, ##__VA_ARGS__);  \
      Error_Handler();                                                            \
    } while (0)
#define DEBUG_PRINT(format, ...) do {                                             \
      char __debug_buf[128];                                                      \
      snprintf(__debug_buf, sizeof(__debug_buf),                                  \
               "[%s:%d] " format "\r\n", __FILENAME__, __LINE__, ##__VA_ARGS__);  \
      put_string(__debug_buf);                                                    \
    } while (0)
#else
#define HandleError(...) Error_Handler()
#define DEBUG_PRINT(format, ...)
#endif

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

void HAL_TIM_MspPostInit(TIM_HandleTypeDef *htim);

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define CV_DEPTH_CTRL_Pin GPIO_PIN_0
#define CV_DEPTH_CTRL_GPIO_Port GPIOA
#define OFFSET_CTRL_Pin GPIO_PIN_1
#define OFFSET_CTRL_GPIO_Port GPIOA
#define ADC_CV1_Pin GPIO_PIN_2
#define ADC_CV1_GPIO_Port GPIOA
#define ADC_CV2_Pin GPIO_PIN_3
#define ADC_CV2_GPIO_Port GPIOA
#define PWM_IND_COMMON_Pin GPIO_PIN_4
#define PWM_IND_COMMON_GPIO_Port GPIOA
#define CV_IND_RED_Pin GPIO_PIN_5
#define CV_IND_RED_GPIO_Port GPIOA
#define CV_IND_GREEN_Pin GPIO_PIN_6
#define CV_IND_GREEN_GPIO_Port GPIOA
#define OFFSET_IND_RED_Pin GPIO_PIN_7
#define OFFSET_IND_RED_GPIO_Port GPIOA
#define OFFSET_IND_GREEN_Pin GPIO_PIN_0
#define OFFSET_IND_GREEN_GPIO_Port GPIOB
#define A3_IND_RED_Pin GPIO_PIN_1
#define A3_IND_RED_GPIO_Port GPIOB
#define A3_IND_BLUE_Pin GPIO_PIN_2
#define A3_IND_BLUE_GPIO_Port GPIOB
#define USER_SW_Pin GPIO_PIN_6
#define USER_SW_GPIO_Port GPIOC
#define CALIB_CV_Pin GPIO_PIN_10
#define CALIB_CV_GPIO_Port GPIOA
#define CAN_STB_Pin GPIO_PIN_4
#define CAN_STB_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */
#define ADC_INDEX_CV_DEPTH 0
#define ADC_INDEX_CV_OFFSET 1
#define ADC_INDEX_CV_1 2
#define ADC_INDEX_CV_2 3

#define DAC_INDEX_CV_DEPTH 0
#define DAC_INDEX_CV_OFFSET 1

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
