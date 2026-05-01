/*
 * config.cpp
 *
 *  Created on: Jul 28, 2025
 *      Author: naoki
 */

#include "config.h"

uint8_t current_profile = 0xff;
const uint8_t max_profiles = 8;
const uint8_t num_voices = 2;

uint16_t cv_depth = 0;
uint16_t cv_offset = 0x8000;
