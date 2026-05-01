/*
 * analog3_internal.cpp
 *
 *  Created on: Jul 26, 2025
 *      Author: naoki
 */

#include <stdlib.h>
#include <string.h>
#ifdef DEBUG
#include <stdio.h>
#include <stdarg.h>
#endif

#include <algorithm>
#include <string>

#include "main.h"

#include "analog3/analog3.h"
#include "analog3/property.h"

#include "addresses.h"
#include "analog3_internal.h"
#include "config.h"
#include "peripherals.h"
#include "storage.h"
#include "tasks.h"

static analog3::Analog3 *a3 = nullptr;

static void IncorporateString(analog3::Property *prop, const void *data, uint8_t len) {
  size_t data_len = std::min(static_cast<size_t>(len),
                             static_cast<size_t>(A3_MAX_CONFIG_DATA_LENGTH) - 1);
  auto dest = static_cast<std::string*>(prop->data);
  dest->assign(static_cast<const char*>(data), data_len);
  if (prop->save_addr == ADDR_UNSET) {
    return;
  }
  SaveString(prop->save_addr, dest->c_str(), A3_MAX_CONFIG_DATA_LENGTH);
}

static void IncorporateU8(analog3::Property *prop, const void *data, uint8_t len) {
  memcpy(prop->data, data, len);
  if (prop->save_addr == ADDR_UNSET) {
    return;
  }
  Save8(prop->save_addr, *static_cast<const uint8_t*>(data));
}

static void IncorporateU16(analog3::Property *prop, const void *data, uint8_t len) {
  memcpy(prop->data, data, len);
  if (prop->save_addr == ADDR_UNSET) {
    return;
  }
  Save16(prop->save_addr, *static_cast<const uint16_t*>(data));
}

class Stm32CanTxMessage : public analog3::CanTxMessage {
 private:
  FDCAN_TxHeaderTypeDef tx_header_;
  uint8_t tx_data_[8];

 public:
  Stm32CanTxMessage() {
    Initialize();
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
    if (HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &tx_header_, tx_data_) != HAL_OK) {
      Error_Handler();
    }
  }

  void Initialize() {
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

  ~Stm32CanRxMessage() = default;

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
      :
      target_port(target_port),
      target_pin(target_pin),
      remaining(times * 2),
      interval(interval) {
    next_tick = HAL_GetTick();
  }
};

class Stm32Controller : public analog3::HwController {
 private:
  Stm32CanTxMessage message_instances_[16];
  Stm32CanTxMessage *message_pool_[16];
  uint32_t pos_;
 public:
  Stm32Controller() {
    for (uint32_t i = 0; i < 16; ++i) {
      message_pool_[i] = &message_instances_[i];
      pos_ = 16;
    }
  }

  ~Stm32Controller() = default;

  analog3::CanTxMessage* CreateTxMessage() {
    if (pos_ == 0) {
      // TODO: yield
      return nullptr;
    }
    auto instance = message_pool_[--pos_];
    instance->Initialize();
    return instance;
  }

  void DeleteTxMessage(analog3::CanTxMessage *message) {
    message_pool_[pos_++] = reinterpret_cast<Stm32CanTxMessage*>(message);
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

#ifdef DEBUG
  void DebugPrint(const char *fmt, ...) const {
    va_list args;
    va_start(args, fmt);
    char buf[128];
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    put_string(buf);
  }
#endif

 private:
  static void BlinkIndicator(void *arg) {
    auto state = static_cast<BlinkState*>(arg);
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
    delete static_cast<BlinkState*>(arg);
  }
};

/**
 * Check stored
 */
uint32_t SetUpModuleUid() {
  uint32_t uid = Load32(ADDR_MODULE_UID);
  put_string("stored UID:");
  put_hex(&uid, sizeof(uid));
  put_string("\r\n");
  if (uid == 0xffffffff) {
    HAL_Delay(10);
    adc_change_channel(ADC_CHANNEL_TEMPSENSOR);
    uint32_t temperature = adc_run();
    adc_change_channel(ADC_CHANNEL_0);
    srandom(temperature);
    uid = random() & 0x1fffffff;
    Save32(ADDR_MODULE_UID, uid);
  }
  return uid;
}

void InitAnalog3() {
  uint32_t uid = SetUpModuleUid();
  char module_name[A3_MAX_CONFIG_DATA_LENGTH];
  LoadString(ADDR_MODULE_NAME, module_name, sizeof(module_name));
  if (module_name[0] == 0) {
    strcpy(module_name, "amps");
    SaveString(ADDR_MODULE_NAME, module_name, A3_MAX_CONFIG_DATA_LENGTH);
  }
  a3 = new analog3::Analog3(uid, MODULE_TYPE_AMPS, module_name, new Stm32Controller());
  auto properties = a3->GetPropertiesMut();

  properties->push_back({ A3_PROP_MODULE_UID, A3_TYPE_MODULE_UID, &a3->GetUid() });

  properties->push_back({ A3_PROP_MODULE_TYPE, A3_TYPE_MODULE_TYPE, &a3->GetModuleType() });

  properties->push_back({ A3_PROP_MODULE_NAME, A3_TYPE_MODULE_NAME, a3->GetNameMut(),
      IncorporateString, ADDR_MODULE_UID });

  properties->push_back({ PROP_CURRENT_PROFILE, A3_U8, &current_profile, IncorporateU8,
      ADDR_UNSET });

  properties->push_back({ PROP_MAX_PROFILES, A3_U8, &max_profiles });

  properties->push_back({ PROP_NUM_VOICES, A3_U8, &num_voices });

  properties->push_back({ PROP_CV_DEPTH, A3_U16, &cv_depth, IncorporateU16, ADDR_UNSET });

  properties->push_back({ PROP_CV_OFFSET, A3_U16, &cv_offset, IncorporateU16, ADDR_UNSET });
}

void SignIn() {
  a3->GetHwController().SetRedIndicator();
  a3->SignIn();
}

void HandleCanRxMessage(FDCAN_RxHeaderTypeDef *rx_header, uint8_t *rx_data) {
  Stm32CanRxMessage new_message{rx_header, rx_data};
  a3->HandleRxMessage(&new_message);
}
