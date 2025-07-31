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

#ifdef __cplusplus
}
#endif

#endif /* INCLUDE_ANALOG3_SERIAL_H_ */
