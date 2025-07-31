/*
 * peripherals.cpp
 *
 *  Created on: Jul 26, 2025
 *      Author: naoki
 */

#include "peripherals.h"

#include <string.h>

#include <algorithm>

void put_string(const char* message)
{
  if (HAL_UART_Transmit(&huart1, (const uint8_t *)message, strlen(message), 1000) != HAL_OK) {
    Error_Handler();
  }
}

void put_hex(const void *data, size_t size)
{
    char message[17];
    message[0] = ' ';
    for (size_t i = 0; i < size; ++i) {
      uint8_t value = ((const uint8_t *)data)[size - i - 1];
      char elem = value >> 4;
      elem = elem < 10 ? '0' + elem : 'a' + elem - 10;
      message[2 * i + 1] = elem;
      elem = value & 0xf;
      elem = elem < 10 ? '0' + elem : 'a' + elem - 10;
      message[2 * i + 2] = elem;
    }
    if (HAL_UART_Transmit(&huart1, (const uint8_t *)message, size * 2 + 1, 1000) != HAL_OK) {
      Error_Handler();
    }
}

void adc_change_channel(uint32_t adc_channel)
{
  ADC_ChannelConfTypeDef sConfig = {0};
  sConfig.Channel = adc_channel;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLINGTIME_COMMON_1;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK) {
    Error_Handler();
  }
}

uint32_t adc_run()
{
  HAL_ADC_Start(&hadc1);
  while (HAL_ADC_PollForConversion(&hadc1, 1000) != HAL_OK) {}
  uint32_t value = HAL_ADC_GetValue(&hadc1);
  HAL_ADC_Stop(&hadc1);
  return value;
}

void UpdateDac(uint16_t index, uint16_t value)
{
  uint16_t address = 0b1100000 + index; // MCP4726A0 for CV depth or A1 for CV offset
  uint8_t data[2];
  data[0] = value >> 12;
  data[1] = (value >> 4) & 0xff;
  if (HAL_I2C_Master_Transmit(&hi2c1, address << 1, data, 2, 1000) != HAL_OK) {
    Error_Handler();
  }
}

#if 0
void FlashWrite32(uint32_t address, uint32_t data)
{
  uint32_t offset = address % 8;
  uint32_t block_address = address - offset;
  uint64_t current = FlashRead64(block_address);
  current &= ~((uint64_t)0xffffffff << (offset * 8));
  current |= (uint64_t)data << (offset * 8);
  if (HAL_FLASH_Unlock()) {
    Error_Handler();
  }
  if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, block_address, current) != HAL_OK) {
    Error_Handler();
  }
  if (HAL_FLASH_Lock()) {
    Error_Handler();
  }
}

void FlashWrite(uint32_t address, const void *data, size_t size)
{
  uint32_t offset = address % 8;
  uint32_t block_address = address - offset;
  bool init = true;
  uint64_t value;
  size_t index = 0;
  if (HAL_FLASH_Unlock()) {
    Error_Handler();
  }
  while (index < size) {
    if (offset == 0 || init) {
      value = FlashRead64(block_address);
    }
    init = false;
    uint8_t current = static_cast<const uint8_t *>(data)[index++];
    value &= ~(0xff << (offset * 8));
    value |= current << (offset * 8);
    ++offset;
    if (offset == 8 || index == size) {
      if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, block_address, value) != HAL_OK) {
        Error_Handler();
      }
      offset = 0;
      block_address += 8;
    }
  }
  if (HAL_FLASH_Lock()) {
    Error_Handler();
  }
}

void FlashWriteString(uint32_t address, const char *text, size_t max_length)
{
  if (max_length > 0xff) {
    put_string("ERROR: max_length must be less than 256\r\n");
    Error_Handler();
  }

  uint32_t offset = address % 8;
  uint32_t block_address = address - offset;

  size_t length = std::min(strlen(text), max_length - 1);
  uint64_t data = FlashRead64(block_address) & 0xff;
  data |= length & 0xff;
  ++offset;
  size_t index = 0;
  if (HAL_FLASH_Unlock()) {
    Error_Handler();
  }
  while (index < length) {
    if (offset == 0) {
      data = FlashRead64(block_address) & 0xff;
    }
    data &= 0xff << (offset * 8);
    data |= text[index++] << (offset * 8);
    ++offset;
    if (offset == 8) {
      if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, block_address, data) != HAL_OK) {
        Error_Handler();
      }
      offset = 0;
      block_address += 8;
    }
  }
  if (offset > 0) {
    if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, block_address, data) != HAL_OK) {
      Error_Handler();
    }
  }
  if (HAL_FLASH_Lock()) {
    Error_Handler();
  }
}
#endif
