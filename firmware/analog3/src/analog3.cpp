/*
 * analog3.cpp
 *
 *  Created on: Jul 26, 2025
 *      Author: naoki
 */

#include "analog3/analog3.h"

namespace analog3 {

#define NOWHERE 0xffffffff

Analog3::Analog3(uint32_t uid, uint16_t module_type, const char *name, HwController *can_handler)
    :
    uid_(uid),
    id_(A3_ID_UNASSIGNED),
    module_type_(module_type),
    name_ { name },
    properties_ { },
    hw_controller_(can_handler),
    stream_ { } {
  if (name_.size() > A3_MAX_CONFIG_DATA_LENGTH) {
    name_.resize(A3_MAX_CONFIG_DATA_LENGTH);
  }
}

Analog3::~Analog3() {
  delete hw_controller_;
}

void Analog3::Transfer(CanTxMessage *message) {
  message->Transfer();
  hw_controller_->DeleteTxMessage(message);
}

void Analog3::SignIn() {
  auto message = hw_controller_->CreateTxMessage();
  message->SetId(uid_);
  message->SetExtended();
  message->GetDataMut()[0] = A3_ADMIN_SIGN_IN;
  message->SetDlc(1);
  Transfer(message);
}

void Analog3::NotifyId() {
  auto message = hw_controller_->CreateTxMessage();
  message->SetId(uid_);
  message->SetExtended();
  auto data = message->GetDataMut();
  data[0] = A3_ADMIN_NOTIFY_ID;
  data[1] = id_ - A3_ID_IM_BASE;
  message->SetDlc(2);
  Transfer(message);
}

void Analog3::HandleRxMessage(CanRxMessage *message) {
  if (message->IsExtended()) {
    // TODO: Handle an extension frame
    return;
  }
  uint32_t message_id = message->GetId();
  if (message_id == A3_ID_MISSION_CONTROL) {
    HandleMissionControlMessage(message);
  } else if (message_id == stream_.GetWireId()) {
    HandleWireMessage(message);
  }
}

void Analog3::HandleWireMessage(CanRxMessage *message) {
  switch (stream_.GetCurrentStream()) {
   case kCurrentStreamGetName:
    HandleContinueName();
    break;
   case kCurrentStreamGetConfig:
     HandleContinueConfig();
     break;
   default:
     // ignore silently
     ;
  }
}

void Analog3::HandleMissionControlMessage(CanRxMessage *message) {
  auto *data = message->GetData();
  uint8_t opcode = data[0];

  switch (opcode) {
    case A3_MC_SIGN_IN:
      if (id_ == A3_ID_UNASSIGNED) {
        SignIn();
        hw_controller_->SetBlueIndicator();
        hw_controller_->SetRedIndicator();
      } else {
        NotifyId();
      }
      break;
    case A3_MC_ASSIGN_MODULE_ID: {
      uint32_t target_module = data[1] << 24 | data[2] << 16 | data[3] << 8 | data[4];
      if (target_module == uid_) {
        id_ = data[5] + A3_ID_IM_BASE;

        auto message = hw_controller_->CreateTxMessage();
        message->SetId(id_);
        message->GetDataMut()[0] = A3_IM_ID_ASSIGN_ACK;
        message->SetDlc(1);
        Transfer(message);

        hw_controller_->SetBlueIndicator();
        hw_controller_->ResetRedIndicator();
      }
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
      Transfer(message);
      if (dlc >= 3 && data[2]) {
        hw_controller_->BlinkBlueIndicator(3, 70);
      }
      break;
    }
    case A3_MC_REQUEST_NAME:
      HandleRequestName(data, dlc);
      break;
    case A3_MC_REQUEST_CONFIG:
      HandleRequestConfig(data, dlc);
      break;
      /*
       case A3_MC_MODIFY_CONFIG:
       HandleModifyConfig();
       break;
       */
  }
}

void Analog3::HandleRequestName(const uint8_t *data, uint8_t dlc) {
  uint32_t wire_id = data[2] + A3_ID_ADMIN_WIRES_BASE;
  auto message = hw_controller_->CreateTxMessage();
  message->SetId(wire_id);
  message->SetDlc(1);
  if (stream_.GetCurrentStream() == kCurrentStreamNone) {
    message->GetDataMut()[0] = StreamStatusReady;
    Transfer(message);
    stream_.InitiateAdminWrites(wire_id, A3_PROP_MODULE_NAME, 1, kCurrentStreamGetName);
  } else {
    message->GetDataMut()[0] = StreamStatusBusy;
    Transfer(message);
  }
}

void Analog3::HandleContinueName() {
  uint32_t wire_id = stream_.GetWireId();
  if (wire_id == A3_ID_INVALID) {
    // no active stream, ignore.
    return;
  }
  auto message = hw_controller_->CreateTxMessage();
  message->SetId(wire_id);
  int32_t payload_size = stream_.FillPropertyData(properties_, message->GetDataMut(), 0);
  message->SetDlc(payload_size);
  Transfer(message);
}

void Analog3::HandleRequestConfig(const uint8_t *data, uint8_t dlc)
{
    uint32_t wire_id = data[2] + A3_ID_ADMIN_WIRES_BASE;
    auto message = hw_controller_->CreateTxMessage();
    message->SetId(wire_id);
    message->SetDlc(1);
    if (stream_.GetCurrentStream() == kCurrentStreamNone) {
      message->GetDataMut()[0] = StreamStatusReady;
      Transfer(message);
      stream_.InitiateAdminWrites(wire_id, 0, properties_.size(), kCurrentStreamGetConfig);
    } else {
      message->GetDataMut()[0] = StreamStatusBusy;
      Transfer(message);
    }
}

void Analog3::HandleContinueConfig()
{
    uint32_t wire_id = stream_.GetWireId();
    if (wire_id == A3_ID_INVALID) {
        // no active stream, ignore.
        return;
    }
    auto message = hw_controller_->CreateTxMessage();
    message->SetId(wire_id);
    int payload_index = 0;
    if (!stream_.IsNumPropertiesSent()) {
      message->GetDataMut()[payload_index++] = stream_.GetNumRemainingProperties();
      stream_.SetNumPropertiesSent(true);
    }

    while (payload_index < CAN_STD_DATA_LENGTH && !stream_.IsDone()) {
        payload_index = stream_.FillPropertyData(properties_, message->GetDataMut(), payload_index);
    }
    message->SetDlc(payload_index);
    Transfer(message);
}

}  // namespace analog3
