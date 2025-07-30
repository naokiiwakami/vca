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

#define STORAGE_BASE_ADDRESS 0x803f800

#define ADDR_OFFSET_POT_ADJ (STORAGE_BASE_ADDRESS + 0x0)
#define ADDR_OFFSET_ADJ (STORAGE_BASE_ADDRESS + 0x2)
#define ADDR_CV_DEPTH_ADJ (STORAGE_BASE_ADDRESS + 0x4)

#define ADDR_MODULE_UID (STORAGE_BASE_ADDRESS + 0x8)
#define ADDR_MODULE_NAME (STORAGE_BASE_ADDRESS + 0x10)
#define ADDR_PROFILE (STORAGE_BASE_ADDRESS + 0x80)

#define ADDR_UNSET 0xffffffff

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
