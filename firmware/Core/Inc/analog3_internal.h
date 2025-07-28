/*
 * analog3_internal.h
 *
 *  Created on: Jul 26, 2025
 *      Author: naoki
 */

#ifndef INC_ANALOG3_INTERNAL_H_
#define INC_ANALOG3_INTERNAL_H_

#ifdef __cplusplus
extern "C" {
#endif

extern void init_analog3();
extern void sign_in();
extern void process_can_rx_message(FDCAN_RxHeaderTypeDef *rx_header, uint8_t *rx_data);

#ifdef __cplusplus
}
#endif

#endif /* INC_ANALOG3_INTERNAL_H_ */
