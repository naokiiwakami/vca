/*
 * peripherals.h
 *
 *  Created on: Jul 26, 2025
 *      Author: naoki
 */

#ifndef INCLUDE_ANALOG3_SERIAL_H_
#define INCLUDE_ANALOG3_SERIAL_H_

#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

extern ADC_HandleTypeDef hadc1;
extern DMA_HandleTypeDef hdma_adc1;

extern FDCAN_HandleTypeDef hfdcan1;

extern I2C_HandleTypeDef hi2c1;

extern TIM_HandleTypeDef htim1;
extern TIM_HandleTypeDef htim14;

extern UART_HandleTypeDef huart1;

// ADC
#define ADC_INDEX_CV_DEPTH 0
#define ADC_INDEX_CV_OFFSET 1
#define ADC_INDEX_CV_1 2
#define ADC_INDEX_CV_2 3
extern uint16_t adc_results[4];
extern void adc_change_channel(uint32_t adc_channel);
extern uint32_t adc_run();

// DAC
#define DAC_INDEX_CV_DEPTH 0
#define DAC_INDEX_CV_OFFSET 1
extern void UpdateDac(uint16_t index, uint16_t value);

extern void put_string(const char* message);
extern void put_hex(const void *data, size_t size);

#define _FLASH_READ64(address) *(__IO uint64_t *)(address)
#define _FLASH_READ32(address) *(__IO uint32_t *)(address)
#define _FLASH_READ16(address) *(__IO uint16_t *)(address)
#define _FLASH_READ8(address) *(__IO uint8_t *)(address)
extern void FlashWrite32(uint32_t address, uint32_t value);
extern void FlashWrite(uint32_t address, const void *data, size_t size);
extern void FlashWriteString(uint32_t address, const char *text, size_t max_length);

// button management
typedef struct SwitchState {
  uint8_t current_status;
  uint8_t prev_status;
  uint8_t debouncing;
  uint32_t change_time;
} switch_state_t;

#ifdef __cplusplus
}
#endif

#endif /* INCLUDE_ANALOG3_SERIAL_H_ */
