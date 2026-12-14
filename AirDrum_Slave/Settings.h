#pragma once
#define DRUM_MASTER 0
#include <stdint.h>

// ESP32-S3 N16R8. The PCB uses SDA=GPIO8, SCL=GPIO9.
namespace Settings {
constexpr char DEVICE_NAME[] = "AirDrum-Remote";
constexpr int SDA = 8;
constexpr int SCL = 9;
constexpr uint32_t I2C_HZ = 100000;
constexpr uint8_t IMU_ADDRESS = 0x68;
constexpr uint32_t SAMPLE_US = 5000;
constexpr uint16_t CALIBRATION_SAMPLES = 200;

// External normally-open button to GND. A missing button stays pulled up.
constexpr int BUTTON = 7;
constexpr uint32_t DEBOUNCE_MS = 20;
constexpr bool ENABLE_RGB = false;
constexpr int RED = 4;
constexpr int GREEN = 5;
constexpr int BLUE = 6;  // External common-cathode RGB, NOT the board's smart LED.
constexpr bool ENABLE_BATTERY = false;
constexpr int BATTERY = 1;  // ADC1. Requires a resistor divider, never direct VBAT.
constexpr float BATTERY_RATIO = 2.0f;
constexpr float BATTERY_CAL = 1.0f;
constexpr float LOW_BATTERY_V = 3.55f;  // Provisional, validate against LDO dropout.
constexpr float BATTERY_HYSTERESIS_V = 0.15f;

// Tune these with actual mounting and motion data. Units: g, deg/s, deg/s^2.
constexpr float MIN_DROP_DEG = 3.0f; // reject small tremors after lifting
constexpr float START_DPS = 90.0f;
constexpr int START_SAMPLES = 2;
constexpr float REARM_DPS = 35.0f;
constexpr int REARM_SAMPLES = 3;
constexpr uint32_t MIN_SWING_MS = 20;
constexpr uint32_t MAX_SWING_MS = 450;
constexpr uint32_t RECOVERY_MS = 50;
constexpr float DECEL_DPS2 = 5000.0f;
constexpr float ACCEL_CHANGE_G = 0.12f;
constexpr float PEAK_REFERENCE_DPS = 500.0f;
constexpr float DECEL_REFERENCE_DPS2 = 25000.0f;
constexpr float SOFT_LIMIT = 0.35f;
constexpr float HARD_LIMIT = 0.70f;
constexpr uint8_t VELOCITIES[] = {40, 80, 120};
constexpr uint8_t DEFAULT_NOTES[15] = {16,17,19,21,23,49,42,48,47,45,43,41,55,35,54};
inline uint8_t NOTES[15] = {128,128,128,128,128,128,128,128,128,128,128,128,128,128,128};
constexpr uint8_t NOTE_COUNT = 15;
constexpr int HEADING_SIGN = 1;
constexpr int ELEVATION_SIGN = -1; // Physical tip UP must give positive relative elevation.
constexpr float ACCEL_REFERENCE_G = 4.0f; // Provisional relative motion strength reference.
constexpr uint8_t MIDI_CHANNEL = 10;
constexpr uint32_t NOTE_LENGTH_MS = 30;
constexpr bool DEBUG = true;
constexpr uint32_t LOG_MS = 200;
}

static_assert(Settings::MIDI_CHANNEL >= 1 && Settings::MIDI_CHANNEL <= 16, "Invalid channel");
