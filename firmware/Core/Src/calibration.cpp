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

enum Calibration {
  kCalNone,
  kCalCv,
  kCalOffset,
};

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

static Calibration SelectCalibration() {
  uint16_t cv_min = adc_results[ADC_INDEX_CV_DEPTH];
  uint16_t cv_max = cv_min;
  uint16_t offset_min = adc_results[ADC_INDEX_CV_OFFSET];
  uint16_t offset_max = offset_min;
  GPIO_TypeDef *p_port = CV_IND_GREEN_GPIO_Port;
  uint16_t p_pin = CV_IND_GREEN_Pin;
  GPIO_TypeDef *s_port = OFFSET_IND_GREEN_GPIO_Port;
  uint16_t s_pin = OFFSET_IND_GREEN_Pin;
  uint32_t next_blink = 0;
  Calibration selected = kCalNone;
  HAL_Delay(10);  // to ensure all ADC finished
  __HAL_TIM_SET_COMPARE(&htim14, TIM_CHANNEL_1, 0);

  while (HAL_GPIO_ReadPin(USER_SW_GPIO_Port, USER_SW_Pin) == 0) {
    uint32_t now = HAL_GetTick();
    if (now >= next_blink) {
      HAL_GPIO_TogglePin(p_port, p_pin);
      HAL_GPIO_TogglePin(s_port, s_pin);
      next_blink = now + 70;
    }
    if (!selected) {
      uint16_t cv = adc_results[ADC_INDEX_CV_DEPTH];
      cv_min = std::min(cv_min, cv);
      cv_max = std::max(cv_max, cv);
      uint16_t offset = adc_results[ADC_INDEX_CV_OFFSET];
      offset_min = std::min(offset_min, offset);
      offset_max = std::max(offset_max, offset);
      if (cv_max - cv_min > 0x6000) {
        HAL_GPIO_WritePin(p_port, p_pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(s_port, s_pin, GPIO_PIN_RESET);
        s_port = CV_IND_RED_GPIO_Port;
        s_pin = CV_IND_RED_Pin;
        selected = kCalCv;
      } else if (offset_max - offset_min > 0x6000) {
        HAL_GPIO_WritePin(p_port, p_pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(s_port, s_pin, GPIO_PIN_RESET);
        p_port = OFFSET_IND_RED_GPIO_Port;
        p_pin = OFFSET_IND_RED_Pin;
        selected = kCalOffset;
      }
    }
  }
  HAL_GPIO_WritePin(CV_IND_GREEN_GPIO_Port, CV_IND_GREEN_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(OFFSET_IND_GREEN_GPIO_Port, OFFSET_IND_GREEN_Pin, GPIO_PIN_RESET);
  if (selected == kCalCv) {
    HAL_GPIO_WritePin(CV_IND_RED_GPIO_Port, CV_IND_RED_Pin, GPIO_PIN_SET);
  } else if (selected == kCalOffset) {
    HAL_GPIO_WritePin(OFFSET_IND_RED_GPIO_Port, OFFSET_IND_RED_Pin, GPIO_PIN_SET);
  }
  return selected;
}

static int32_t FindZeroPoint(uint16_t dac_index, uint16_t reading_index) {
  int32_t left = 0;
  int32_t right = 0xffff;
  put_string("start searching\r\n");

  do {
    int32_t current = (left + right) / 2;
    UpdateDac(dac_index, current);
    HAL_Delay(10);
    uint16_t reading = adc_results[reading_index];
    put_hex(&left, sizeof(left));
    put_hex(&current, sizeof(current));
    put_hex(&right, sizeof(right));
    put_hex(&reading, sizeof(reading));
    put_string("\r\n");
    if (reading == 0) {
      left = current;
    } else {
      right = current;
    }
  } while (right - left > 0);

  return left;
}

static void CalibrateCvDepth() {
  put_string("start calibrating cv depth\r\n");
  int32_t zero_point_1 = FindZeroPoint(DAC_INDEX_CV_DEPTH, ADC_INDEX_CV_1);
  int32_t zero_point_2 = FindZeroPoint(DAC_INDEX_CV_DEPTH, ADC_INDEX_CV_2);

  cv_depth_adjustment = std::min(zero_point_1, zero_point_2);
  cv_depth_denominator = 1.0 / (65535.0 - cv_depth_adjustment);
  put_string("adj value:");
  put_hex(&cv_depth_adjustment, sizeof(cv_depth_adjustment));
  put_string("\r\n");

  Save16(ADDR_CV_DEPTH_ADJ, cv_depth_adjustment);

  HAL_GPIO_WritePin(CV_IND_RED_GPIO_Port, CV_IND_RED_Pin, GPIO_PIN_RESET);
}

static void CalibrateOffset() {
  put_string("start calibrating offset\r\n");
  UpdateDac(DAC_INDEX_CV_DEPTH, 0);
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
  // FlashWrite(ADDR_OFFSET_POT_ADJ, &pot_center_adjustment, sizeof(pot_center_adjustment));

  int32_t zero_point_1 = FindZeroPoint(DAC_INDEX_CV_OFFSET, ADC_INDEX_CV_1);
  int32_t zero_point_2 = FindZeroPoint(DAC_INDEX_CV_OFFSET, ADC_INDEX_CV_2);

  offset_adjustment = std::min(zero_point_1, zero_point_2) - pot_center;
  offset_zero = offset_center_position + offset_adjustment;
  put_string("adj value:");
  put_hex(&offset_adjustment, sizeof(offset_adjustment));
  put_string("\r\n");
  // FlashWrite(ADDR_OFFSET_ADJ, &offset_adjustment, sizeof(offset_adjustment));

  // pack the values and save
  uint32_t save_data = offset_center_position + (offset_adjustment << 16);
  Save32(ADDR_OFFSET_CENTER_POS, save_data);

  HAL_GPIO_WritePin(OFFSET_IND_RED_GPIO_Port, OFFSET_IND_RED_Pin, GPIO_PIN_RESET);
}

void Calibrate() {
  auto calibration = SelectCalibration();
  if (calibration == kCalCv) {
    CalibrateCvDepth();
  } else if (calibration == kCalOffset) {
    CalibrateOffset();
  }
}
