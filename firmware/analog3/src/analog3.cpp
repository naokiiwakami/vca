/*
 * analog3.cpp
 *
 *  Created on: Jul 26, 2025
 *      Author: naoki
 */

#include "analog3/analog3.h"

namespace analog3 {

Analog3::Analog3(uint32_t uid, const char *name, HwController *can_handler)
    :
    uid_(uid),
    id_(A3_ID_UNASSIGNED),
    name_ { name },
    hw_controller_(can_handler) {
}

Analog3::~Analog3() {
  delete hw_controller_;
}

void Analog3::SignIn() {
  auto message = hw_controller_->CreateTxMessage();
  message->SetId(uid_);
  message->SetExtended();
  message->GetDataMut()[0] = A3_ADMIN_SIGN_IN;
  message->SetDlc(1);
  message->Transfer();
}

void Analog3::NotifyId() {
  auto message = hw_controller_->CreateTxMessage();
  message->SetId(uid_);
  message->SetExtended();
  auto data = message->GetDataMut();
  data[0] = A3_ADMIN_NOTIFY_ID;
  data[1] = id_ - A3_ID_IM_BASE;
  message->SetDlc(2);
  message->Transfer();
}

void Analog3::HandleRxMessage(CanRxMessage *message) {
  if (message->IsExtended()) {
    // TODO: Handle an extension frame
    return;
  }
  uint32_t remote_id = message->GetId();
  if (remote_id == A3_ID_MISSION_CONTROL) {
    HandleMissionControlMessage(message);
  }
}

void Analog3::HandleMissionControlMessage(CanRxMessage *message) {
  auto *data = message->GetData();
  uint8_t opcode = data[0];

  switch (opcode) {
    case A3_MC_SIGN_IN: {
      if (id_ == A3_ID_UNASSIGNED) {
        SignIn();
      } else {
        NotifyId();
      }
    }
    case A3_MC_ASSIGN_MODULE_ID: {
      uint32_t target_module = data[1] << 24 | data[2] << 16 | data[3] << 8
          | data[4];
      if (target_module == uid_) {
        id_ = data[5] + A3_ID_IM_BASE;
      }
      hw_controller_->SetBlueIndicator();
      hw_controller_->ResetRedIndicator();
      break;
    }
    default: {
      uint16_t target_id = data[1] + A3_ID_IM_BASE;
      if (target_id == id_) {
        ProcessMissionControlCommand(opcode, data, message->GetDlc());
      }
    }
  }
}

void Analog3::ProcessMissionControlCommand(uint8_t opcode, const uint8_t *data, uint8_t dlc) {
  switch (opcode) {
  case A3_MC_PING: {
    auto message = hw_controller_->CreateTxMessage();
    message->SetId(id_);
    message->GetDataMut()[0] = A3_IM_PING_REPLY;
    message->SetDlc(1);
    message->Transfer();
    if (dlc >= 3 && data[2]) {
      hw_controller_->BlinkBlueIndicator(5, 70);
    }
    break;
  }
  /*
  case A3_MC_REQUEST_NAME:
      HandleRequestName();
      break;
  case A3_MC_CONTINUE_NAME:
      HandleContinueName();
      break;
  case A3_MC_REQUEST_CONFIG:
      HandleRequestConfig();
      break;
  case A3_MC_CONTINUE_CONFIG:
      HandleContinueConfig();
      break;
  case A3_MC_MODIFY_CONFIG:
      HandleModifyConfig();
      break;
  */
  }}

}  // namespace analog3
