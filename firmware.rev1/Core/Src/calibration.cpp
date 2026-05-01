/*
 * calibration.cpp
 *
 *  Created on: Jul 29, 2025
 *      Author: naoki
 */

#include <algorithm>

#include "main.h"

#include "calibration.h"

#include "addresses.h"
#include "config.h"
#include "peripherals.h"
#include "storage.h"

uint16_t offset_center_position;
int16_t offset_adjustment;
uint16_t offset_zero;
float offset_denominator;

int16_t cv_depth_adjustment = 0;
float cv_depth_denominator;

void LoadCalibrationValues() {
  offset_center_position = Load16(ADDR_OFFSET_CENTER_POS);
  if (offset_center_position == 0xffff) {
    offset_center_position = 0x8000;
  }
  offset_adjustment = Load16(ADDR_OFFSET_ADJ);
  if (offset_adjustment == -1) {
    offset_adjustment = 0;
  }
  offset_zero = offset_center_position + offset_adjustment;
  offset_denominator = 1.0 / (65535 - offset_center_position);

  cv_depth_adjustment = Load16(ADDR_CV_DEPTH_ADJ);
  if (cv_depth_adjustment == -1) {
    cv_depth_adjustment = 0;
  }
  cv_depth_denominator = 1.0 / (65535.0 - cv_depth_adjustment);
}

static void SelectCalibration() {
  uint32_t next_blink = 0;
  HAL_Delay(10);  // to ensure all ADC finished
  __HAL_TIM_SET_COMPARE(&htim14, TIM_CHANNEL_1, 0);

  while (HAL_GPIO_ReadPin(USER_SW_GPIO_Port, USER_SW_Pin) == 0) {
    uint32_t now = HAL_GetTick();
    if (now >= next_blink) {
      HAL_GPIO_TogglePin(OFFSET_IND_GREEN_GPIO_Port, OFFSET_IND_GREEN_Pin);
      HAL_GPIO_TogglePin(CV_IND_GREEN_GPIO_Port, CV_IND_GREEN_Pin);
      next_blink = now + 70;
    }
  }
  HAL_GPIO_WritePin(CV_IND_GREEN_GPIO_Port, CV_IND_GREEN_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(OFFSET_IND_GREEN_GPIO_Port, OFFSET_IND_GREEN_Pin, GPIO_PIN_RESET);
}

static int32_t FindZeroPoint(uint16_t dac_index, uint16_t reading_index) {
  int32_t left = 0;
  int32_t right = 0xffff;
  put_string("start searching\r\n");

  uint16_t reading;
  while (left <= right) {
    int32_t current = (left + right) / 2;
    UpdateMcp47x6Dac(dac_index, current);
    HAL_Delay(10);
    reading = adc_results[reading_index];
    DEBUG_PRINT("%08lx %08lx %08lx %04x", left, current, right, reading);
    if (reading == 0) {
      left = current + 1;
    } else {
      right = current - 1;
    }
  }

  return reading > 0 ? right - 1 : right;
}

/**
 * Calibrating offset_center_position and offset_adjustment
 */
static void CalibrateOffset() {
  put_string("start calibrating offset\r\n");
  HAL_GPIO_WritePin(OFFSET_IND_RED_GPIO_Port, OFFSET_IND_RED_Pin, GPIO_PIN_SET);
  UpdateMcp47x6Dac(DAC_INDEX_CV_DEPTH, 0);
  offset_center_position = adc_results[ADC_INDEX_CV_OFFSET];
  offset_denominator = 1.0 / (65535 - offset_center_position);
  int32_t pot_center = offset_center_position;
  put_string("pot center:");
  put_hex(&pot_center, sizeof(pot_center));
  put_string("\r\n");
  int16_t pot_center_adjustment = 0x8000 - pot_center;
  put_string("pot center adj:");
  put_hex(&pot_center_adjustment, sizeof(pot_center_adjustment));
  put_string("\r\n");

  int32_t zero_point_1 = FindZeroPoint(DAC_INDEX_CV_OFFSET, ADC_INDEX_CV_1);
  int32_t zero_point_2 = FindZeroPoint(DAC_INDEX_CV_OFFSET, ADC_INDEX_CV_2);

  offset_adjustment = std::min(zero_point_1, zero_point_2) - pot_center;
  offset_zero = offset_center_position + offset_adjustment;
  put_string("adj value:");
  put_hex(&offset_adjustment, sizeof(offset_adjustment));
  put_string("\r\n");

  HAL_GPIO_WritePin(OFFSET_IND_RED_GPIO_Port, OFFSET_IND_RED_Pin, GPIO_PIN_RESET);
}

/**
 * Calibrating cv_depth_adjustment
 */
static void CalibrateCvDepth() {
  put_string("start calibrating cv depth\r\n");
  HAL_GPIO_WritePin(CALIB_CV_GPIO_Port, CALIB_CV_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(CV_IND_RED_GPIO_Port, CV_IND_RED_Pin, GPIO_PIN_SET);

  int32_t zero_point_1 = FindZeroPoint(DAC_INDEX_CV_DEPTH, ADC_INDEX_CV_1);
  int32_t zero_point_2 = FindZeroPoint(DAC_INDEX_CV_DEPTH, ADC_INDEX_CV_2);

  cv_depth_adjustment = std::min(zero_point_1, zero_point_2);
  cv_depth_denominator = 1.0 / (65535.0 - cv_depth_adjustment);
  put_string("adj value:");
  put_hex(&cv_depth_adjustment, sizeof(cv_depth_adjustment));
  put_string("\r\n");
  HAL_GPIO_WritePin(CALIB_CV_GPIO_Port, CALIB_CV_Pin, GPIO_PIN_RESET);

  HAL_GPIO_WritePin(CV_IND_RED_GPIO_Port, CV_IND_RED_Pin, GPIO_PIN_RESET);
}

void Calibrate() {
  HAL_GPIO_WritePin(CALIB_CV_GPIO_Port, CALIB_CV_Pin, GPIO_PIN_RESET);
  SelectCalibration();
  CalibrateOffset();
  CalibrateCvDepth();
  // pack and save calibration results
  uint64_t save_data = offset_center_position | ((uint64_t)offset_adjustment << 16) |  ((uint64_t)cv_depth_adjustment << 32) | 0xffff000000000000;
  Save64(ADDR_OFFSET_CENTER_POS, save_data);
}
