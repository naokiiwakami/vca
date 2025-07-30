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

extern void LoadCalibrationValues();
extern void Calibrate();

// calibration values
extern int16_t pot_adjustment;
extern int16_t offset_adjustment;
extern int16_t cv_depth_adjustment;

#ifdef __cplusplus
}
#endif

#endif /* INC_CALIBRATION_H_ */
