/*
 * addresses.h
 *
 *  Created on: Jul 26, 2025
 *      Author: naoki
 */

/**
 * Defines FLASH addresses for parameter storages.
 *
 * The addresses are in the page 127 (the last) of STM32C92xx main flash memory.
 */

#ifndef INC_ADDRESSES_H_
#define INC_ADDRESSES_H_

#define ADDR_OFFSET_CENTER_POS 0x0  // u16
#define ADDR_OFFSET_ADJ 0x2         // i16
#define ADDR_CV_DEPTH_ADJ 0x4       // i16

#define ADDR_MODULE_UID 0x8
#define ADDR_MODULE_NAME 0x10
#define ADDR_PROFILE 0x50

#define ADDR_UNSET 0xffff

/*
#ifdef __cplusplus
extern "C" {
#endif

extern void init_analog3();

#ifdef __cplusplus
}
#endif
*/

#endif /* INC_ADDRESSES_H_ */
