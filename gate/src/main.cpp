/*
 * Driveway gate controller - v2.1.0 (October 2026)
 * Target: existing ATmega32U4 Pro Micro-based gate controller PCB.
 *
 * IMPORTANT: Bench test with actuator power disconnected before installation.
 * Gate position is INFERRED, not measured. The actuators have internal limit
 * switches, but their states are NOT reported to this controller.
 *
 * Behavior:
 *   - Boot reports UNKNOWN; endpoints remain inferred after movement.
 *   - A0 HomeLink N.O. isolated dry contact to GND: one TOGGLE per closure.
 *   - A2 OPEN, A3 CLOSE: deliberate, edge-triggered, even after a fault.
 *   - Toggle is ignored while moving and after a fault.
 *   - Any protection fault de-energizes all 4 relays; only an explicit
 *     OPEN/CLOSE command permits another attempt. No automatic reversal.
 *   - 3000 mA per motor is for jam protection, NOT obstacle detection.
 *   - LoRa protocol v2 (binary) is specified in README.md. No old ASCII remote
 *     compatibility; the future transmitter is deliberately out of scope.
 */

#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <LoRa.h>
#include <Adafruit_INA219.h>
#include <math.h>
#include "gate_protocol.h"

namespace Config {
  // Existing PCB wiring (from the original firmware).
  constexpr uint8_t RADIO_CS    = 10;
  constexpr uint8_t RADIO_RESET = 9;
  constexpr uint8_t RADIO_DIO0  = 2; // wired; polling mode uses no IRQ callback

  constexpr uint8_t LED_ONE = 8;
  constexpr uint8_t LED_TWO = 3;
  constexpr uint8_t OPEN_BUTTON  = A2;
  constexpr uint8_t CLOSE_BUTTON = A3;
  constexpr uint8_t HOMELINK_INPUT = A0;

  constexpr uint8_t RELAY_ONE   = 4;
  constexpr uint8_t RELAY_TWO   = 5;
  constexpr uint8_t RELAY_THREE = 6;
  constexpr uint8_t RELAY_FOUR  = 7;

  // The original board uses relay HIGH=energized, LOW=off.
  constexpr uint32_t MAX_MOTION_MS = 32000UL;
  constexpr uint32_t SECOND_MOTOR_DELAY_MS = 200UL;
  constexpr uint32_t SENSOR_START_MS = 600UL; // 400 ms after second motor starts
  constexpr uint32_t LIMIT_CHECK_START_MS = 1200UL;
  constexpr uint32_t CURRENT_SAMPLE_MS = 100UL;
  constexpr uint32_t BOTH_STOPPED_MS = 700UL;
  constexpr uint32_t DEBOUNCE_MS = 45UL;
  constexpr uint8_t  OVERCURRENT_SAMPLES = 3;

  constexpr float OVERCURRENT_MA = 3000.0f;
  constexpr float NO_MOTION_MA = 100.0f;
  constexpr float MIN_DRIVE_VOLTAGE = 6.0f;
  constexpr float LOW_BATTERY_VOLTAGE = 12.0f;

  constexpr uint32_t BATTERY_CHECK_MS = 600000UL;  // 10 minutes
  constexpr uint32_t CHECKIN_MS = 3600000UL; // hourly health and status
  constexpr float BATTERY_RECOVER_VOLTAGE = 12.4f; // provisional; confirm battery chemistry

  // Preserve the existing radio frequency and default modem settings.
  constexpr long LORA_FREQUENCY_HZ = 430000000L;
  constexpr uint8_t RADIO_LOCAL_ADDRESS  = 0x13;
  constexpr uint8_t RADIO_REMOTE_ADDRESS = 0x25;
  constexpr uint8_t RADIO_MAGIC = 0xA7;
  constexpr uint8_t RADIO_PROTOCOL_VERSION = 0x02;
  constexpr uint8_t RADIO_MAX_FRAME = 12;
}

enum class GatePosition : uint8_t { CLOSED = 0, OPEN = 1, UNKNOWN = 2 };
enum class Motion : uint8_t { IDLE = 0, OPENING = 1, CLOSING = 2 };
enum class Command : uint8_t {
  OPEN = 0x01, CLOSE = 0x02, TOGGLE = 0x03, STATUS = 0x04,
  STATUS_RESPONSE = 0x80, FAULT_REPORT = 0x81, LOW_BATTERY = 0x82, HEALTH = 0x83
};
enum class Fault : uint8_t {
  NONE = 0, OVERCURRENT = 1, LOW_DRIVE_VOLTAGE = 2,
  SENSOR_MISSING = 3
};
enum class Source : uint8_t { BUTTON = 0, HOMELINK = 1, LORA = 2 };

Adafruit_INA219 sensorOne(0x40);
Adafruit_INA219 sensorTwo(0x41);

GatePosition position = GatePosition::UNKNOWN; // no measured endpoint at boot
Motion motion = Motion::IDLE;
Fault fault = Fault::NONE;
bool sensorsReady = false;
bool radioReady = false;

uint32_t motionStartedAt = 0;
uint32_t lastSampleAt = 0;
uint32_t bothIdleSince = 0;
uint32_t lastBatteryCheck = 0;
uint32_t lastCheckin = 0;
bool secondMotorStarted = false;
bool bothIdleTiming = false;
uint8_t overcurrentCount = 0;

// Most recent per-actuator electrical measurements, valid after sampleSensors().
struct Measurements {
  float busVoltage1 = 0.0f;
  float busVoltage2 = 0.0f;
  float current1 = 0.0f;
  float current2 = 0.0f;
};
Measurements readings;

// A button must be released before it can generate the next press event.
// If already held during boot, it will NOT spuriously trigger a command.
class DebouncedInput {
 public:
  explicit DebouncedInput(uint8_t inputPin) : pin(inputPin) {}

  void begin() {
    pinMode(pin, INPUT_PULLUP);
    const bool pressed = (digitalRead(pin) == LOW);
    rawPressed = pressed;
    stablePressed = pressed;
    armed = !pressed;
    changedAt = millis();
  }

  bool pressedEvent(uint32_t now) {
    const bool current = (digitalRead(pin) == LOW);
    if (current != rawPressed) {
      rawPressed = current;
      changedAt = now;
    }
    if (rawPressed != stablePressed && (uint32_t)(now - changedAt) >= Config::DEBOUNCE_MS) {
      stablePressed = rawPressed;
      if (!stablePressed) {
        armed = true;
      } else if (armed) {
        armed = false;
        return true;
      }
    }
    return false;
  }

 private:
  const uint8_t pin;
  bool rawPressed = false;
  bool stablePressed = false;
  bool armed = false;
  uint32_t changedAt = 0;
};

DebouncedInput openButton(Config::OPEN_BUTTON);
DebouncedInput closeButton(Config::CLOSE_BUTTON);
DebouncedInput homeLink(Config::HOMELINK_INPUT);

// Radio protocol is isolated from the physical gate logic.
uint8_t nextTxSequence = 0;
uint8_t replySequence = 0;
uint8_t replyDestination = Config::RADIO_REMOTE_ADDRESS;
bool statusPending = false;
bool faultPending = false;
bool lowBatteryPending = false;
bool healthPending = true;
bool batteryValid = false;
bool batteryLow = false;
uint16_t batteryMillivolts = 0;
uint32_t uptimeHours = 0;
uint32_t uptimeRemainder = 0;
uint32_t previousUptimeAt = 0;
Fault reportedFault = Fault::NONE;

// Basic retransmission suppression, not security or persistent replay protection.
bool lastRxValid = false;
uint8_t lastRxSequence = 0;
uint8_t lastRxCommand = 0;
uint32_t lastRxAt = 0;
constexpr uint32_t RX_DUPLICATE_WINDOW_MS = 10000UL;

void stopAllRelays() {
  // Every LOW/LOW relay pair is the original board's stop configuration.
  digitalWrite(Config::RELAY_ONE, LOW);
  digitalWrite(Config::RELAY_TWO, LOW);
  digitalWrite(Config::RELAY_THREE, LOW);
  digitalWrite(Config::RELAY_FOUR, LOW);
}

void driveFirstMotor(Motion desired) {
  // Original polarity: OPEN=(1,0), CLOSE=(0,1).
  digitalWrite(Config::RELAY_ONE, desired == Motion::OPENING ? HIGH : LOW);
  digitalWrite(Config::RELAY_TWO, desired == Motion::CLOSING ? HIGH : LOW);
}

void driveSecondMotor(Motion desired) {
  digitalWrite(Config::RELAY_THREE, desired == Motion::OPENING ? HIGH : LOW);
  digitalWrite(Config::RELAY_FOUR, desired == Motion::CLOSING ? HIGH : LOW);
}

void sampleSensors() {
  readings.busVoltage1 = sensorOne.getBusVoltage_V() + sensorOne.getShuntVoltage_mV() / 1000.0f;
  readings.busVoltage2 = sensorTwo.getBusVoltage_V() + sensorTwo.getShuntVoltage_mV() / 1000.0f;

  // Treat reversed current polarity as current magnitude. Also cross-check
  // against the direct shunt voltage: for the ORIGINAL 0.1-ohm INA219 shunt,
  // 1 mV = 10 mA. This remains meaningful near the library's ~3.2 A limit.
  // IMPORTANT: Confirm both shunt resistances are actually 0.1 ohm.
  const float shuntCurrent1 = fabsf(sensorOne.getShuntVoltage_mV()) * 10.0f;
  const float shuntCurrent2 = fabsf(sensorTwo.getShuntVoltage_mV()) * 10.0f;
  const float calibratedCurrent1 = fabsf(sensorOne.getCurrent_mA());
  const float calibratedCurrent2 = fabsf(sensorTwo.getCurrent_mA());
  readings.current1 = max(shuntCurrent1, calibratedCurrent1);
  readings.current2 = max(shuntCurrent2, calibratedCurrent2);
}

void reportFault(Fault newFault) {
  stopAllRelays();
  motion = Motion::IDLE;
  position = GatePosition::UNKNOWN; // Do not claim we reached either endpoint.
  fault = newFault;
  reportedFault = newFault;
  faultPending = true;
  statusPending = false;
  digitalWrite(Config::LED_ONE, HIGH); // visible latched fault indication
  Serial.print(F("FAULT code="));
  Serial.println(static_cast<uint8_t>(newFault));
}

void finishMotion() {
  const Motion finished = motion;
  stopAllRelays();
  motion = Motion::IDLE;
  position = finished == Motion::OPENING ? GatePosition::OPEN : GatePosition::CLOSED;
  fault = Fault::NONE;
  statusPending = true;
  replyDestination = Config::RADIO_REMOTE_ADDRESS;
  // Preserve the sequence of the command that initiated movement.
  Serial.print(F("Motion completed; ASSUMED position="));
  Serial.println(position == GatePosition::OPEN ? F("OPEN") : F("CLOSED"));
}

void startMotion(Motion direction, uint32_t now) {
  statusPending = true;
  if (!sensorsReady) {
    reportFault(Fault::SENSOR_MISSING);
    return;
  }
  // OFF state before changing polarity. Motion is never reversed under power.
  stopAllRelays();
  fault = Fault::NONE;
  digitalWrite(Config::LED_ONE, LOW);
  position = GatePosition::UNKNOWN;
  motion = direction;
  motionStartedAt = now;
  lastSampleAt = now;
  bothIdleTiming = false;
  overcurrentCount = 0;
  secondMotorStarted = false;
  driveFirstMotor(direction);
  Serial.println(direction == Motion::OPENING ? F("OPEN start") : F("CLOSE start"));
}

void dispatchCommand(Command command, Source source, uint32_t now) {
  if (source != Source::LORA && motion == Motion::IDLE) {
    replySequence = nextTxSequence++;
    replyDestination = Config::RADIO_REMOTE_ADDRESS;
  }
  if (command == Command::STATUS) {
    statusPending = true;
    return;
  }
  if (motion != Motion::IDLE) {
    // Ignore commands while moving (no queued TOGGLE or delayed movement).
    return;
  }
  if (command == Command::TOGGLE) {
    // A TOGGLE never clears a fault. Explicit OPEN/CLOSE required.
    if (fault != Fault::NONE) return;
    command = (position == GatePosition::OPEN) ? Command::CLOSE : Command::OPEN;
  }
  if (command == Command::OPEN) {
    // An explicit OPEN is permitted even when assumed position is OPEN, to
    // recover from a wrong startup assumption or an unknown position.
    startMotion(Motion::OPENING, now);
  } else if (command == Command::CLOSE) {
    startMotion(Motion::CLOSING, now);
  }
  (void)source; // Source reserved for future audit/telemetry distinction.
}

void updateMotion(uint32_t now) {
  if (motion == Motion::IDLE) return;
  const uint32_t elapsed = (uint32_t)(now - motionStartedAt);

  if (elapsed >= Config::MAX_MOTION_MS) {
    // This remains the original approximate full-stroke runtime, NOT proof
    // that either actuator reached its internal limit switch.
    finishMotion();
    return;
  }
  if (!secondMotorStarted && elapsed >= Config::SECOND_MOTOR_DELAY_MS) {
    driveSecondMotor(motion);
    secondMotorStarted = true;
  }
  if (!secondMotorStarted || elapsed < Config::SENSOR_START_MS) return;
  if ((uint32_t)(now - lastSampleAt) < Config::CURRENT_SAMPLE_MS) return;
  lastSampleAt = now;
  sampleSensors();

  // Currents are magnitudes, so both actuator polarities are protected.
  if (readings.current1 >= Config::OVERCURRENT_MA ||
      readings.current2 >= Config::OVERCURRENT_MA) {
    if (++overcurrentCount >= Config::OVERCURRENT_SAMPLES) {
      reportFault(Fault::OVERCURRENT);
      return;
    }
  } else {
    overcurrentCount = 0;
  }

  // Check drive voltage only after startup and after both motors engage.
  if (elapsed >= Config::LIMIT_CHECK_START_MS &&
      (readings.busVoltage1 < Config::MIN_DRIVE_VOLTAGE ||
       readings.busVoltage2 < Config::MIN_DRIVE_VOLTAGE)) {
    reportFault(Fault::LOW_DRIVE_VOLTAGE);
    return;
  }

  if (elapsed >= Config::LIMIT_CHECK_START_MS &&
      readings.current1 < Config::NO_MOTION_MA &&
      readings.current2 < Config::NO_MOTION_MA) {
    // BOTH internal limit switches may have opened. This is a heuristic, not
    // proof of position. A disconnected motor can look exactly the same.
    if (!bothIdleTiming) {
      bothIdleSince = now;
      bothIdleTiming = true;
    } else if ((uint32_t)(now - bothIdleSince) >= Config::BOTH_STOPPED_MS) {
      finishMotion();
      return;
    }
  } else {
    bothIdleTiming = false;
  }
}

void pollInputs(uint32_t now) {
  const bool openPressed = openButton.pressedEvent(now);
  const bool closePressed = closeButton.pressedEvent(now);
  const bool homeLinkPressed = homeLink.pressedEvent(now);

  // Simultaneous opposing manual commands are ambiguous: discard both.
  if (openPressed != closePressed) {
    dispatchCommand(openPressed ? Command::OPEN : Command::CLOSE,
                    Source::BUTTON, now);
  }
  // A physical command wins if it coincides with HomeLink.
  if (homeLinkPressed && !openPressed && !closePressed) {
    dispatchCommand(Command::TOGGLE, Source::HOMELINK, now);
  }
}

// CRC-8/ATM (poly 0x07, init 0x00, refin=false, refout=false, xorout=0).
uint8_t crc8(const uint8_t* bytes, uint8_t length) {
  return protocol::crc(bytes, length);
}

void pollRadio(uint32_t now) {
  if (!radioReady) return;
  if (LoRa.isTransmitting()) return; // TX uses async completion; no blocking
  const int packetSize = LoRa.parsePacket(); // no callback/ISR, no ISR SPI or TX
  if (packetSize == 0) return;

  uint8_t buffer[Config::RADIO_MAX_FRAME];
  if (packetSize < 7 || packetSize > Config::RADIO_MAX_FRAME) {
    while (LoRa.available()) (void)LoRa.read();
    return;
  }
  for (int i = 0; i < packetSize; ++i) {
    if (LoRa.available() == 0) return;
    buffer[i] = static_cast<uint8_t>(LoRa.read());
  }
  if (buffer[0] != Config::RADIO_MAGIC ||
      buffer[1] != Config::RADIO_PROTOCOL_VERSION ||
      buffer[2] != Config::RADIO_LOCAL_ADDRESS ||
      buffer[3] != Config::RADIO_REMOTE_ADDRESS ||
      crc8(buffer, static_cast<uint8_t>(packetSize - 1)) != buffer[packetSize - 1]) {
    return;
  }
  const uint8_t sequence = buffer[4];
  const uint8_t opcode = buffer[5];
  // Incoming commands in v2.0 contain no payload.
  if (packetSize != 7 || opcode < 0x01 || opcode > 0x04) return;

  if (lastRxValid && sequence == lastRxSequence && opcode == lastRxCommand &&
      (uint32_t)(now - lastRxAt) < RX_DUPLICATE_WINDOW_MS) {
    statusPending = true; // repeat status, never repeat movement
    return;
  }
  lastRxValid = true;
  lastRxSequence = sequence;
  lastRxCommand = opcode;
  lastRxAt = now;

  replyDestination = buffer[3];
  replySequence = sequence;
  dispatchCommand(static_cast<Command>(opcode), Source::LORA, now);
  statusPending = true; // report ignored/busy/faulted requests too (not an acceptance ACK)
  if (opcode == 0x04) healthPending = true;
}

bool sendRadioFrame(Command type, const uint8_t* payload, uint8_t payloadLen,
                    uint8_t destination, uint8_t sequence) {
  if (!radioReady || payloadLen > 5) return false;
  uint8_t data[Config::RADIO_MAX_FRAME];
  const uint8_t total = protocol::encode(data, destination, Config::RADIO_LOCAL_ADDRESS,
                                         sequence, static_cast<uint8_t>(type), payload, payloadLen);

  if (!LoRa.beginPacket()) return false;
  LoRa.write(data, total);
  LoRa.endPacket(true); // asynchronous; never stall HomeLink behind RF airtime
  return true;
}

void serviceRadioTelemetry() {
  if (!radioReady || motion != Motion::IDLE || LoRa.isTransmitting()) return;
  if (faultPending) {
    const uint8_t payload[] = {static_cast<uint8_t>(reportedFault), static_cast<uint8_t>(position)};
    if (sendRadioFrame(Command::FAULT_REPORT, payload, sizeof(payload),
                       Config::RADIO_REMOTE_ADDRESS, nextTxSequence++)) {
      faultPending = false;
    }
  } else if (statusPending) {
    const uint8_t payload[] = {static_cast<uint8_t>(position),
                               static_cast<uint8_t>(motion), static_cast<uint8_t>(fault)};
    if (sendRadioFrame(Command::STATUS_RESPONSE, payload, sizeof(payload),
                       replyDestination, replySequence)) {
      statusPending = false;
    }
  } else if (healthPending) {
    const uint8_t flags = (batteryValid ? 1 : 0) | (batteryValid && batteryLow ? 2 : 0);
    const uint8_t payload[] = {static_cast<uint8_t>(batteryMillivolts),
      static_cast<uint8_t>(batteryMillivolts >> 8), flags,
      static_cast<uint8_t>(uptimeHours), static_cast<uint8_t>(uptimeHours >> 8)};
    if (sendRadioFrame(Command::HEALTH, payload, sizeof(payload),
                       Config::RADIO_REMOTE_ADDRESS, nextTxSequence++)) healthPending = false;
  } else if (lowBatteryPending) {
    const uint8_t payload[] = {static_cast<uint8_t>(position)};
    if (sendRadioFrame(Command::LOW_BATTERY, payload, sizeof(payload),
                       Config::RADIO_REMOTE_ADDRESS, nextTxSequence++)) {
      lowBatteryPending = false;
    }
  }
}

// User confirmed both INA219 inputs measure the battery supply continuously.
// Never use stale/zero/implausible measurements as a low-battery indication.
void updateBatteryTelemetry() {
  batteryValid = false;
  batteryMillivolts = 0;
  if (!sensorsReady) return;
  sampleSensors();
  if (!isfinite(readings.busVoltage1) || !isfinite(readings.busVoltage2) ||
      readings.busVoltage1 < 6.0f || readings.busVoltage1 > 30.0f ||
      readings.busVoltage2 < 6.0f || readings.busVoltage2 > 30.0f ||
      fabsf(readings.busVoltage1 - readings.busVoltage2) > 1.0f) return;
  const float voltage = (readings.busVoltage1 + readings.busVoltage2) * 0.5f;
  batteryMillivolts = static_cast<uint16_t>(voltage * 1000.0f + 0.5f);
  batteryValid = true;
  if (voltage < Config::LOW_BATTERY_VOLTAGE) batteryLow = true;
  else if (voltage >= Config::BATTERY_RECOVER_VOLTAGE) batteryLow = false;
}

void periodicTasks(uint32_t now) {
  // Accumulate elapsed time so millis() rollover does not reset uptime reporting.
  uptimeRemainder += static_cast<uint32_t>(now - previousUptimeAt);
  previousUptimeAt = now;
  if (uptimeRemainder >= 3600000UL) {
    uptimeRemainder -= 3600000UL;
    ++uptimeHours;
  }
  if (motion != Motion::IDLE) return;
  const bool checkinDue = static_cast<uint32_t>(now - lastCheckin) >= Config::CHECKIN_MS;
  if (checkinDue || healthPending || static_cast<uint32_t>(now - lastBatteryCheck) >= Config::BATTERY_CHECK_MS) {
    lastBatteryCheck = now;
    updateBatteryTelemetry();
    healthPending = true;
  }
  if (checkinDue) {
    lastCheckin = now;
    statusPending = true;
    replyDestination = Config::RADIO_REMOTE_ADDRESS;
    replySequence = nextTxSequence++;
  }
}

void setup() {
  // Initialize LOW output latches before enabling relay output drivers.
  const uint8_t relayPins[] = {
      Config::RELAY_ONE, Config::RELAY_TWO,
      Config::RELAY_THREE, Config::RELAY_FOUR};
  for (uint8_t i = 0; i < sizeof(relayPins); ++i) {
    digitalWrite(relayPins[i], LOW);
    pinMode(relayPins[i], OUTPUT);
  }
  stopAllRelays();
  pinMode(Config::LED_ONE, OUTPUT);
  pinMode(Config::LED_TWO, OUTPUT);
  digitalWrite(Config::LED_ONE, LOW);
  digitalWrite(Config::LED_TWO, LOW);
  openButton.begin();
  closeButton.begin();
  homeLink.begin();

  Serial.begin(57600);
  Serial.println(F("Driveway Gate v2.1.0; LoRa protocol 2"));
  Serial.println(F("Position UNKNOWN on boot; endpoints are NOT measured"));

  Wire.begin();
  const bool foundOne = sensorOne.begin();
  const bool foundTwo = sensorTwo.begin();
  sensorsReady = foundOne && foundTwo;
  if (sensorsReady) {
    // Default 32 V / 2 A calibration assumes 0.1 ohm shunt. It saturates
    // around 3.2 A; a requested 3.0 A cutoff has little margin.
    sensorOne.setCalibration_32V_2A();
    sensorTwo.setCalibration_32V_2A();
  } else {
    fault = Fault::SENSOR_MISSING;
    position = GatePosition::UNKNOWN;
    reportedFault = fault;
    faultPending = true;
    digitalWrite(Config::LED_ONE, HIGH);
    Serial.println(F("INA219 startup FAILURE: movement disabled"));
  }

  LoRa.setPins(Config::RADIO_CS, Config::RADIO_RESET, Config::RADIO_DIO0);
  radioReady = LoRa.begin(Config::LORA_FREQUENCY_HZ);
  if (!radioReady) {
    // Winter operation must remain possible by HomeLink and physical buttons.
    Serial.println(F("LoRa init failed; local controls remain available"));
  } else {
    Serial.println(F("LoRa radio ready; v2 binary commands only"));
    // parsePacket() polls the radio in RX_SINGLE mode; no onReceive ISR.
    LoRa.setSpreadingFactor(7);
    LoRa.setSignalBandwidth(125000);
    LoRa.setCodingRate4(5);
    LoRa.setPreambleLength(8);
    LoRa.setSyncWord(0x12);
    LoRa.disableCrc(); // retain v2 compatibility; application CRC8 remains
    LoRa.setTxPower(17);
  }
  statusPending = true;
  previousUptimeAt = millis();
  lastBatteryCheck = millis();
  lastCheckin = millis();
}

void loop() {
  const uint32_t now = millis();
  pollInputs(now);
  updateMotion(now);
  pollRadio(now);
  periodicTasks(now);
  serviceRadioTelemetry();
}
