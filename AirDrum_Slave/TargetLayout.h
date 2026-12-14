#pragma once
#include <math.h>

// Slot order follows the picture from left to right within each row.
class TargetLayout {
 public:
  float upper=20, lower=-20;
  bool setUpper(float value) {
    if(value<10 || value>65)return false;
    upper=value;return true;
  }
  bool setLower(float value) {
    if(value> -10 || value< -65)return false;
    lower=value;return true;
  }
  int select(float yaw,float elevation) const {
    if(!isfinite(yaw)||!isfinite(elevation))return -1;
    // Midpoints between the calibrated neutral and upper/lower poses.
    if(elevation>=upper/2)return column(yaw);
    if(elevation<=lower/2)return 7+column(yaw);
    // Keep old target indices stable so saved sounds are not shifted.
    const int middle[5]={5,12,13,6,14};
    return middle[column(yaw)];
  }
 private:
  // Centers: left90, left45, forward0, right45, right90. Ties prefer the inner column.
  static int column(float yaw) {
    if(yaw>67.5f)return 0;
    if(yaw>22.5f)return 1;
    if(yaw>=-22.5f)return 2;
    if(yaw>=-67.5f)return 3;
    return 4;
  }
};
