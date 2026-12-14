#pragma once
#include <math.h>
#include <stdint.h>
#include "Settings.h"

struct MotionSample {
  float a[3];
  float g[3];
  float dynamicG = 0;
};

inline float pitchDegrees(const MotionSample &s) {
  return atan2f(-s.a[0], sqrtf(s.a[1] * s.a[1] + s.a[2] * s.a[2])) * 57.2957795f;
}

// Original two-state Kalman pitch/bias estimator. Pitch is diagnostic.
// The detector uses signed gyro and acceleration changes, avoiding yaw integration.
class PitchKalman {
 public:
  void reset(float initial) {
    angle = initial;
    bias = p00 = p01 = p10 = p11 = 0;
  }
  float update(const MotionSample &s, float dt) {
    angle += dt * (s.g[1] - bias);
    p00 += dt * (dt * p11 - p01 - p10 + 0.001f);
    p01 -= dt * p11;
    p10 -= dt * p11;
    p11 += 0.003f * dt;
    float magnitude = sqrtf(s.a[0]*s.a[0] + s.a[1]*s.a[1] + s.a[2]*s.a[2]);
    float measured = pitchDegrees(s);
    if (magnitude < 0.85f || magnitude > 1.15f || fabsf(measured) > 80) return angle;
    float innovation = measured - angle;
    if (fabsf(innovation) > 90) {
      reset(measured);
      return angle;
    }
    float k0 = p00 / (p00 + 0.03f);
    float k1 = p10 / (p00 + 0.03f);
    angle += k0 * innovation;
    bias += k1 * innovation;
    float old00 = p00, old01 = p01;
    p00 -= k0 * old00;
    p01 -= k0 * old01;
    p10 -= k1 * old00;
    p11 -= k1 * old01;
    return angle;
  }
 private:
  float angle = 0, bias = 0, p00 = 0, p01 = 0, p10 = 0, p11 = 0;
};

class HitDetector {
 public:
  enum State { WAIT, SWING, RECOVER };
  void reset() {
    state = WAIT;
    primed = false;
    starts = quiet = 0;
    peak = maxDecel = previousSpeed = peakAccel = 0;
  }
  State getState() const { return state; }
  static uint8_t velocity(float peak, float decel, float accel = 0) {
    float strength = 0.4f * fminf(1, peak / Settings::PEAK_REFERENCE_DPS)
                   + 0.25f * fminf(1, decel / Settings::DECEL_REFERENCE_DPS2)
                   + 0.35f * fminf(1, accel / Settings::ACCEL_REFERENCE_G);
    int level = (strength >= Settings::SOFT_LIMIT) + (strength >= Settings::HARD_LIMIT);
    return Settings::VELOCITIES[level];
  }
  // Returns 0 for no hit, otherwise the velocity of a single confirmed event.
  uint8_t update(const MotionSample &s, uint32_t now, float dt, float dropDegrees) {
    if (dt <= 0 || dt > 0.020f) {
      reset();
      return 0;
    }
    float speed = dropDegrees / dt;
    float change = 0;
    if (primed) {
      for (int i = 0; i < 3; ++i) {
        float difference = s.a[i] - previousA[i];
        change += difference * difference;
      }
    }
    change = sqrtf(change);
    float decel = primed ? fmaxf(0, (previousSpeed - speed) / dt) : 0;
    for (int i = 0; i < 3; ++i) previousA[i] = s.a[i];
    previousSpeed = speed;
    primed = true;
    if (state == WAIT) {
      if (speed >= Settings::START_DPS) {
        if (starts == 0) {
          started = now;
          travel = 0;
          peak = speed;
          peakAccel = s.dynamicG;
        }
        travel += dropDegrees;
        peak = fmaxf(peak, speed);
        peakAccel = fmaxf(peakAccel, s.dynamicG);
        if (++starts >= Settings::START_SAMPLES) {
          state = SWING;
          maxDecel = 0;
        }
      } else {
        starts = 0;
      }
    } else if (state == SWING) {
      // Never count the reversal into an upstroke as a braking impact.
      if (speed < 0) {
        recover(now);
        return 0;
      }
      travel += dropDegrees;
      peak = fmaxf(peak, speed);
      peakAccel = fmaxf(peakAccel, s.dynamicG);
      maxDecel = fmaxf(maxDecel, decel);
      uint32_t elapsed = now - started;
      if (elapsed > Settings::MAX_SWING_MS) {
        recover(now);
      } else if (travel >= Settings::MIN_DROP_DEG && elapsed >= Settings::MIN_SWING_MS && decel >= Settings::DECEL_DPS2
                 && change >= Settings::ACCEL_CHANGE_G) {
        uint8_t result = velocity(peak, maxDecel, peakAccel);
        recover(now);  // Confirmation emits once, then enters recovery.
        return result;
      }
    } else {
      quiet = fabsf(speed) < Settings::REARM_DPS ? quiet + 1 : 0;
      if (uint32_t(now - started) >= Settings::RECOVERY_MS && quiet >= Settings::REARM_SAMPLES) {
        state = WAIT;
        starts = 0;
      }
    }
    return 0;
  }
 private:
  void recover(uint32_t now) {
    state = RECOVER;
    started = now;
    quiet = 0;
  }
  State state = WAIT;
  bool primed = false;
  int starts = 0, quiet = 0;
  uint32_t started = 0;
  float travel = 0;
  float peak = 0, maxDecel = 0, previousSpeed = 0, peakAccel = 0;
  float previousA[3] = {};
};
