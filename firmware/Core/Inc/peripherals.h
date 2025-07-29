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

extern void put_string(const char* message);
extern void put_hex(const void *data, size_t size);

extern void adc_change_channel(uint32_t adc_channel);
extern uint32_t adc_run();

#define _FLASH_READ64(address) *(__IO uint64_t *)(address)
#define _FLASH_READ32(address) *(__IO uint32_t *)(address)
#define _FLASH_READ16(address) *(__IO uint16_t *)(address)
#define _FLASH_READ8(address) *(__IO uint8_t *)(address)
extern void flash_write32(uint32_t address, uint32_t value);
extern void flash_write(uint32_t address, const void *data, size_t size);
extern void flash_write_string(uint32_t address, const char *text, size_t max_length);

#ifdef __cplusplus
}
#endif

#endif /* INCLUDE_ANALOG3_SERIAL_H_ */
