/*
 * analog3_internal.cpp
 *
 *  Created on: Jul 26, 2025
 *      Author: naoki
 */

#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#include "main.h"

#include "analog3/analog3.h"

#include "addresses.h"
#include "analog3_internal.h"
#include "peripherals.h"
#include "tasks.h"

static analog3::Analog3 *a3 = nullptr;

class Stm32CanTxMessage : public analog3::CanTxMessage {
 private:
  FDCAN_TxHeaderTypeDef tx_header_;
  uint8_t tx_data_[8];

 public:
  Stm32CanTxMessage()
      :
      tx_data_ { 0 } {
    tx_header_.Identifier = 0x0;
    tx_header_.IdType = FDCAN_STANDARD_ID;
    tx_header_.TxFrameType = FDCAN_DATA_FRAME;
    tx_header_.DataLength = FDCAN_DLC_BYTES_0;
    tx_header_.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
    tx_header_.BitRateSwitch = FDCAN_BRS_OFF;
    tx_header_.FDFormat = FDCAN_CLASSIC_CAN;
    tx_header_.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
    tx_header_.MessageMarker = 0;
  }

  ~Stm32CanTxMessage() = default;

  void SetExtended() {
    tx_header_.IdType = FDCAN_EXTENDED_ID;
  }

  void SetStandard() {
    tx_header_.IdType = FDCAN_STANDARD_ID;
  }

  void SetId(uint32_t id) {
    tx_header_.Identifier = id;
  }

  void SetDlc(uint8_t dlc) {
    tx_header_.DataLength = (uint32_t) dlc;
  }

  uint8_t GetDlc() const {
    return (uint8_t) tx_header_.DataLength;
  }

  uint8_t* GetDataMut() {
    return tx_data_;
  }

  void Transfer() {
    if (HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &tx_header_, tx_data_)
        != HAL_OK) {
      Error_Handler();
    }
  }
};

class Stm32CanRxMessage : public analog3::CanRxMessage {
 private:
  FDCAN_RxHeaderTypeDef *rx_header_;
  uint8_t *rx_data_;

 public:
  Stm32CanRxMessage(FDCAN_RxHeaderTypeDef *rx_header, uint8_t *rx_data)
      :
      rx_header_(rx_header),
      rx_data_(rx_data) {
  }

  ~Stm32CanRxMessage() {
    free(rx_header_);
    free(rx_data_);
  }

  bool IsExtended() const {
    return rx_header_->IdType == FDCAN_EXTENDED_ID;
  }

  bool IsStandard() const {
    return rx_header_->IdType == FDCAN_STANDARD_ID;
  }

  uint32_t GetId() const {
    return rx_header_->Identifier;
  }

  uint8_t GetDlc() const {
    return (uint8_t) rx_header_->DataLength;
  }

  const uint8_t* GetData() const {
    return rx_data_;
  }
};

struct BlinkState {
  GPIO_TypeDef *target_port;
  uint16_t target_pin;
  uint32_t remaining;
  uint32_t next_tick;
  uint32_t interval;

  BlinkState(GPIO_TypeDef *target_port, uint16_t target_pin, uint32_t times, uint32_t interval)
    : target_port(target_port), target_pin(target_pin), remaining(times * 2), interval(interval) {
    next_tick = HAL_GetTick();
  }
};

class Stm32Controller : public analog3::HwController {
 public:
  ~Stm32Controller() = default;

  analog3::CanTxMessage* CreateTxMessage() {
    return new Stm32CanTxMessage();
  }

  void SetRedIndicator() const {
    HAL_GPIO_WritePin(A3_IND_RED_GPIO_Port, A3_IND_RED_Pin, GPIO_PIN_SET);
  }

  void ResetRedIndicator() const {
    HAL_GPIO_WritePin(A3_IND_RED_GPIO_Port, A3_IND_RED_Pin, GPIO_PIN_RESET);
  }

  void BlinkRedIndicator(uint32_t times, uint32_t interval) const {
    auto state = new BlinkState(A3_IND_RED_GPIO_Port, A3_IND_RED_Pin, times, interval);
    if (SubmitTask(BlinkIndicator, state) != 0) {
      delete state;
    }
  }

  void SetBlueIndicator() const {
    HAL_GPIO_WritePin(A3_IND_BLUE_GPIO_Port, A3_IND_BLUE_Pin, GPIO_PIN_SET);
  }

  void ResetBlueIndicator() const {
    HAL_GPIO_WritePin(A3_IND_BLUE_GPIO_Port, A3_IND_BLUE_Pin, GPIO_PIN_RESET);
  }

  void BlinkBlueIndicator(uint32_t times, uint32_t interval) const {
    auto state = new BlinkState(A3_IND_BLUE_GPIO_Port, A3_IND_BLUE_Pin, times, interval);
    if (SubmitTask(BlinkIndicator, state) != 0) {
      delete state;
    }
  }

 private:
  static void BlinkIndicator(void *arg) {
    auto state = static_cast<BlinkState *>(arg);
    uint32_t now = HAL_GetTick();
    if (now >= state->next_tick) {
      HAL_GPIO_TogglePin(state->target_port, state->target_pin);
      if (--state->remaining == 0) {
        delete state;
        return;
      }
      state->next_tick = now + state->interval;
    }
    SubmitTask(BlinkIndicator, state);
  }

  static void ReleaseBlinkState(void *arg) {
    delete static_cast<BlinkState *>(arg);
  }
};

/**
 * Check stored
 */
uint32_t SetUpModuleUid() {
  uint32_t uid = _FLASH_READ32(ADDR_UID);
  if (uid == 0xffffffff) {
    HAL_Delay(10);
    adc_change_channel(ADC_CHANNEL_TEMPSENSOR);
    uint32_t temperature = adc_run();
    adc_change_channel(ADC_CHANNEL_0);
    srandom(temperature);
    uid = random() & 0x1fffffff;
    flash_write32(ADDR_UID, uid);
  }
  return uid;
}

void init_analog3() {
  uint32_t uid = SetUpModuleUid();
  a3 = new analog3::Analog3(uid, "amps", new Stm32Controller());
}

void sign_in() {
  a3->SignIn();
  a3->GetHwController().SetRedIndicator();
}

static void handle_can_rx_message(void *arg) {
  auto new_message = static_cast<Stm32CanRxMessage *>(arg);
  HAL_Delay(100);
  a3->HandleRxMessage(new_message);
  delete new_message;
}

void process_can_rx_message(FDCAN_RxHeaderTypeDef *rx_header,
                            uint8_t *rx_data) {
  auto new_message = new Stm32CanRxMessage(rx_header, rx_data);
  if (SubmitTask(handle_can_rx_message, new_message) != 0) {
    delete new_message;
  }
}
