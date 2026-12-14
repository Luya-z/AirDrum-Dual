#pragma once
#include "Motion.h"

// Gyro-only orientation propagation, initialized from stationary gravity.
// No magnetometer: heading drifts and cannot be recovered after missing motion.
class Heading {
 public:
  float elevation() const {
    return asinf(fmaxf(-1, fminf(1, 2*(x*z-w*y))))*57.2957795f;
  }
  float linearMagnitude(const MotionSample &s) const {
    float dx=s.a[0]-2*(x*z-w*y);
    float dy=s.a[1]-2*(y*z+w*x);
    float dz=s.a[2]-(1-2*(x*x+y*y));
    return sqrtf(dx*dx+dy*dy+dz*dz);
  }
  bool valid = false;
  bool begin(const MotionSample &gravity) {
    float roll = atan2f(gravity.a[1], gravity.a[2]);
    float pitch = atan2f(-gravity.a[0], sqrtf(gravity.a[1]*gravity.a[1] + gravity.a[2]*gravity.a[2]));
    float cr=cosf(roll/2), sr=sinf(roll/2), cp=cosf(pitch/2), sp=sinf(pitch/2);
    w=cr*cp; x=sr*cp; y=cr*sp; z=-sr*sp;
    valid = fabsf(cosf(pitch)) > 0.2f;
    return valid;
  }
  void invalidate() { valid = false; }
  void update(const MotionSample &s, float dt) {
    if (!valid) return;
    if (dt <= 0 || dt > 0.020f) { invalidate(); return; }
    float gx=s.g[0]*0.01745329252f, gy=s.g[1]*0.01745329252f, gz=s.g[2]*0.01745329252f;
    float rate=sqrtf(gx*gx+gy*gy+gz*gz);
    if (rate < 1e-8f) return;
    float h=rate*dt/2, k=sinf(h)/rate;
    float dw=cosf(h), dx=gx*k, dy=gy*k, dz=gz*k;
    float nw=w*dw-x*dx-y*dy-z*dz;
    float nx=w*dx+x*dw+y*dz-z*dy;
    float ny=w*dy-x*dz+y*dw+z*dx;
    float nz=w*dz+x*dy-y*dx+z*dw;
    float norm=sqrtf(nw*nw+nx*nx+ny*ny+nz*nz);
    w=nw/norm; x=nx/norm; y=ny/norm; z=nz/norm;
  }
  float yawDegrees() const {
    return atan2f(2*(w*z+x*y), 1-2*(y*y+z*z))*57.2957795f;
  }
  bool horizontal() const {
    float vertical=2*(x*z-w*y);
    return valid && vertical*vertical < 0.96f;
  }
 private:
  float w=1, x=0, y=0, z=0;
};
