#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "Motion.h"

// Register-based six-axis acquisition for observed ID 0x70 (MPU6500).
// Also explicitly handles MPU6050 ID 0x68 with its own filter configuration.
class Imu {
 public:
  enum class ReadStatus { OK, I2C_ERROR, SATURATED };
  ReadStatus readStatus = ReadStatus::OK;
  uint8_t i2cError = 0;
  size_t receivedBytes = 0;
  int16_t rawAccel[3] = {}, rawGyro[3] = {};
  uint8_t identity = 0;
  float bias[3] = {};
  bool begin() {
    if (!Wire.begin(Settings::SDA, Settings::SCL, Settings::I2C_HZ)) return false;
    Wire.setTimeOut(20);
    if (!readRegisters(0x75, &identity, 1) || (identity != 0x70 && identity != 0x68)) {
      Serial.printf("Unsupported IMU WHO_AM_I: 0x%02X\n", identity);
      return false;
    }
    Serial.printf("IMU address=0x%02X WHO_AM_I=0x%02X (%s)\n",
                  Settings::IMU_ADDRESS, identity, identity == 0x70 ? "MPU6500-type" : "MPU6050-type");
    if (!writeRegister(0x6B, 0x80)) return false;
    delay(100);
    if (!writeRegister(0x6B, 0x01) || !writeRegister(0x6C, 0x00)) return false;
    delay(100);
    // Gyro +/-2000 dps; accel +/-16 g. DLPF enabled, 1 kHz/(1+4) = 200 Hz.
    if (!writeRegister(0x1B, 0x18) || !writeRegister(0x1C, 0x18)
        || !writeRegister(0x1A, 0x03) || !writeRegister(0x19, 0x04)) return false;
    // MPU6500 has a separate accelerometer DLPF register.
    if (identity == 0x70 && !writeRegister(0x1D, 0x03)) return false;
    delay(100);
    uint8_t gyroRange, accelRange, divider;
    return readRegisters(0x1B, &gyroRange, 1) && gyroRange == 0x18
        && readRegisters(0x1C, &accelRange, 1) && accelRange == 0x18
        && readRegisters(0x19, &divider, 1) && divider == 4;
  }
  bool read(MotionSample &s) {
    uint8_t buffer[14];
    if (!readRegisters(0x3B, buffer, sizeof(buffer))) {
      readStatus = ReadStatus::I2C_ERROR;
      return false;
    }
    bool saturated = false;
    for (int i = 0; i < 3; ++i) {
      int16_t a = signed16(buffer + i * 2);
      int16_t g = signed16(buffer + 8 + i * 2);
      rawAccel[i] = a;
      rawGyro[i] = g;
      if (abs(int(a)) >= 32760 || abs(int(g)) >= 32760) saturated = true;
      s.a[i] = a / 2048.0f;
      s.g[i] = g / 16.4f - bias[i];
    }
    readStatus = saturated ? ReadStatus::SATURATED : ReadStatus::OK;
    return !saturated;
  }
  bool calibrate(MotionSample &gravity) {
    Serial.println("CAL: hold the sensor STILL for about 1 second.");
    double sum[3] = {}, squares[3] = {}, acceleration[3] = {};
    for (int i = 0; i < 3; ++i) bias[i] = 0;
    for (int n = 0; n < Settings::CALIBRATION_SAMPLES; ++n) {
      MotionSample s;
      if (!read(s)) return false;
      for (int i = 0; i < 3; ++i) {
        sum[i] += s.g[i];
        squares[i] += s.g[i] * s.g[i];
        acceleration[i] += s.a[i];
      }
      delayMicroseconds(Settings::SAMPLE_US);
    }
    float maxDeviation = 0;
    float magnitudeSquared = 0;
    for (int i = 0; i < 3; ++i) {
      double mean = sum[i] / Settings::CALIBRATION_SAMPLES;
      double variance = squares[i] / Settings::CALIBRATION_SAMPLES - mean * mean;
      maxDeviation = fmaxf(maxDeviation, sqrtf(fmaxf(0, variance)));
      if (fabs(mean) > 50) return false;
      bias[i] = mean;
      gravity.a[i] = acceleration[i] / Settings::CALIBRATION_SAMPLES;
      gravity.g[i] = 0;
      magnitudeSquared += gravity.a[i] * gravity.a[i];
    }
    float magnitude = sqrtf(magnitudeSquared);
    Serial.printf("CAL: gyro bias dps=%.2f %.2f %.2f, std_max=%.2f, gravity=%.3fg\n",
                  bias[0], bias[1], bias[2], maxDeviation, magnitude);
    // Do not subtract gravity or normalize away an unverified acceleration error.
    return maxDeviation <= 4.5f && magnitude >= 0.75f && magnitude <= 1.25f;
  }
 private:
  static int16_t signed16(const uint8_t *p) {
    uint16_t value = (uint16_t(p[0]) << 8) | p[1];
    return value < 0x8000 ? int16_t(value) : int16_t(int32_t(value) - 65536);
  }
  bool writeRegister(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(Settings::IMU_ADDRESS);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
  }
  bool readRegisters(uint8_t reg, uint8_t *buffer, size_t length) {
    i2cError = 0;
    receivedBytes = 0;
    Wire.beginTransmission(Settings::IMU_ADDRESS);
    Wire.write(reg);
    i2cError = Wire.endTransmission(false);
    if (i2cError != 0) return false;
    receivedBytes = Wire.requestFrom(uint8_t(Settings::IMU_ADDRESS), length, true);
    if (receivedBytes != length) {
      while (Wire.available()) Wire.read();
      return false;
    }
    receivedBytes = Wire.readBytes(buffer, length);
    return receivedBytes == length;
  }
};
