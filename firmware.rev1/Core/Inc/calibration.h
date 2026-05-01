/*
 * calibration.h
 *
 *  Created on: Jul 29, 2025
 *      Author: naoki
 */

#ifndef INC_CALIBRATION_H_
#define INC_CALIBRATION_H_

#ifdef __cplusplus
extern "C" {
#endif

/* Exported types ------------------------------------------------------------*/
extern uint16_t offset_center_position;
extern int16_t offset_adjustment;
extern uint16_t offset_zero;
extern float offset_denominator;

extern int16_t cv_depth_adjustment;
extern float cv_depth_denominator;

/* Exported functions prototypes ---------------------------------------------*/
extern void LoadCalibrationValues();
extern void Calibrate();

#ifdef __cplusplus
}
#endif

#endif /* INC_CALIBRATION_H_ */
