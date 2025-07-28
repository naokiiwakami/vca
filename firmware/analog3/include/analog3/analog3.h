/*
 * analog3.h
 *
 *  Created on: Jul 26, 2025
 *      Author: naoki
 */

#ifndef INCLUDE_ANALOG3_ANALOG3_H_
#define INCLUDE_ANALOG3_ANALOG3_H_

#include <stdint.h>

#include <string>

// ID assignments /////////////////////////////////
#define A3_ID_UNASSIGNED          0x0
#define A3_ID_MIDI_TIMING_CLOCK 0x100
#define A3_ID_MIDI_VOICE_BASE   0x101
#define A3_ID_MIDI_REAL_TIME    0x140

#define A3_ID_ADMIN_WIRES_BASE  0x680

#define A3_ID_MISSION_CONTROL   0x700
#define A3_ID_IM_BASE           0x700

#define A3_ID_INVALID      0xffffffff

// Message types //////////////////////////////////

/* MIDI channel voice messages */
#define A3_VOICE_MSG_SET_NOTE          0x07
#define A3_VOICE_MSG_GATE_OFF          0x08
#define A3_VOICE_MSG_GATE_ON           0x09
#define A3_VOICE_MSG_POLY_KEY_PRESSURE 0x0A

/* MIDI channel messages */
#define A3_VOICE_MSG_CONTROL_CHANGE    0x0B
#define A3_VOICE_MSG_PROGRAM_CHANGE    0x0C
#define A3_VOICE_MSG_CHANNEL_PRESSURE  0x0D
#define A3_VOICE_MSG_PITCH_BEND        0x0E

/* Module administration opcodes */
#define A3_ADMIN_SIGN_IN 0x01
#define A3_ADMIN_NOTIFY_ID 0x02
#define A3_ADMIN_REQ_UID_CANCEL 0x03

/* Mission control opcodes */
#define A3_MC_SIGN_IN 0x01
#define A3_MC_ASSIGN_MODULE_ID 0x02
#define A3_MC_PING 0x03
#define A3_MC_REQUEST_NAME 0x04
#define A3_MC_CONTINUE_NAME 0x05
#define A3_MC_REQUEST_CONFIG 0x06
#define A3_MC_CONTINUE_CONFIG 0x07
#define A3_MC_MODIFY_CONFIG 0x08

/* Individual module opcodes */
#define A3_IM_PING_REPLY 0x01

#define A3_DATA_LENGTH 8
#define A3_MAX_CONFIG_DATA_LENGTH 64

enum A3PropertyValueType {
    A3_U8,
    A3_U16,
    A3_U32,
    // A3_I8,
    // A3_I16,
    // A3_I32,
    A3_STRING,
    A3_VECTOR_U8
};

typedef struct A3Vector {
    uint8_t size;
    void *data;
} a3_vector_t;

/**
 * Least set of parameters necessary for sharing config with the Mission Control.
 */
typedef struct A3Property {
    uint8_t id;  // attribute ID
    uint8_t value_type; // value type
    uint8_t write_protected;  // indicates if the value is write-protected
    void *data;
    // function to commit stream data
    void (*commit)(struct A3Property *, uint8_t *data, uint8_t len);
    // address to persist configuration data, 0xffff for a constant value
    uint16_t save_addr;
} a3_property_t;

// Properties that are common among modules
#define PROP_MODULE_UID 0
#define TYPE_MODULE_UID A3_U32
#define PROP_MODULE_TYPE 1
#define TYPE_MODULE_TYPE A3_U16
#define PROP_MODULE_NAME 2
#define TYPE_MODULE_NAME A3_STRING

namespace analog3 {

/**
 * Abstract class to handle CAN TX message.
 */
class CanTxMessage {
 public:
  virtual ~CanTxMessage() = default;

  virtual void SetExtended() = 0;
  virtual void SetStandard() = 0;
  virtual void SetId(uint32_t id) = 0;
  virtual void SetDlc(uint8_t dlc) = 0;
  virtual uint8_t GetDlc() const = 0;
  virtual uint8_t *GetDataMut() = 0;
  virtual void Transfer() = 0;
};

/**
 * Abstract class to handle CAN RX message.
 */
class CanRxMessage {
 public:
  virtual ~CanRxMessage() = default;

  virtual bool IsExtended() const = 0;
  virtual bool IsStandard() const = 0;
  virtual uint32_t GetId() const = 0;
  virtual uint8_t GetDlc() const = 0;
  virtual const uint8_t *GetData() const = 0;
};

/**
 * Abstract class to create a CAN message.
 */
class HwController {
 public:
  virtual ~HwController() = default;

  virtual CanTxMessage *CreateTxMessage() = 0;
  virtual void SetRedIndicator() const = 0;
  virtual void ResetRedIndicator() const = 0;
  virtual void BlinkRedIndicator(uint32_t times, uint32_t interval) const = 0;
  virtual void SetBlueIndicator() const = 0;
  virtual void ResetBlueIndicator() const = 0;
  virtual void BlinkBlueIndicator(uint32_t times, uint32_t interval) const = 0;
};

/**
 * Analog3 module.
 */
class Analog3 {
 private:
  uint32_t uid_;
  uint16_t id_;
  std::string name_;

  HwController *hw_controller_;

 public:
  Analog3(uint32_t uid, const char *name, HwController *can_handler);
  ~Analog3();

  const HwController &GetHwController() {
    return *hw_controller_;
  }

  void SignIn();
  void NotifyId();

  void HandleRxMessage(CanRxMessage *message);
  void HandleMissionControlMessage(CanRxMessage *message);

 private:
  void ProcessMissionControlCommand(uint8_t opcode, const uint8_t *data, uint8_t dlc);
};
}  // namespace analog3

#endif /* INCLUDE_ANALOG3_ANALOG3_H_ */
