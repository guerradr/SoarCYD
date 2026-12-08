// Numeric checks for the chase camera (user item: "yaw is very sensitive and
// tumbles from left to right"). No display needed.
//   C1 a 180 deg turn of travel is followed smoothly, never snapping
//   C2 the +/-pi wrap takes the short way round
//   C3 rolling and pitching the airframe does not move the camera yaw
//   C4 the camera tilt and up vector stay fixed (horizon level)
//   C5 frame-rate independence: 30 fps and 120 fps land in the same place
#include <math.h>
#include <stdio.h>

#include "chase_cam.h"
#include "sticks.h"
#include "wind_vane.h"

static int gFail = 0;
static const float kDeg = 57.29578f;

static Camera MakeCam(float yaw) {
  Camera cam;
  cam.fovY = 0.9f;
  cam.forward = Vec3(cosf(yaw), sinf(yaw), 0.0f);
  cam.up = Vec3(0, 0, 1);
  cam.Update();
  return cam;
}

static float WrapDeg(float a) {
  a = fmodf(a * kDeg, 360.0f);
  if (a > 180.0f) a -= 360.0f;
  if (a < -180.0f) a += 360.0f;
  return a;
}

int main() {
  const Vec3 bodyPos(10.0f, 20.0f, 50.0f);
  const Vec3 nose = Vec3(1, 0, 0);

  // --- C1 + C4: a 180 degree turn over one second ------------------------
  {
    ChaseCam cam;
    Camera view = MakeCam(0.0f);
    cam.Reset(view);
    const float dt = 1.0f / 60.0f;
    float worstStep = 0.0f, worstTilt = 0.0f, worstRoll = 0.0f;
    for (int i = 0; i <= 180; ++i) {
      const float t = i * dt;
      const float ang = 3.14159265f * (t < 1.0f ? t : 1.0f);
      const Vec3 vel(cosf(ang) * 12.0f, sinf(ang) * 12.0f, 0.0f);
      const float before = cam.yaw;
      cam.Update(bodyPos, vel, vel, dt, &view);
      worstStep = fmaxf(worstStep, fabsf(WrapDeg(cam.yaw - before)) / kDeg);
      worstTilt = fmaxf(worstTilt, fabsf(view.forward.z + sinf(ChaseCam::kPitch)));
      worstRoll = fmaxf(worstRoll, fabsf(view.view.r0.z));
    }
    // 2.5/s smoothing: the largest single 60 fps step is under 8 degrees, and
    // the yaw settles within 4 degrees two seconds after the turn stops.
    printf("C1 sharpest yaw step %.2f deg/frame (limit 8)\n", worstStep * kDeg);
    const bool c1 = worstStep * kDeg < 8.0f && fabsf(WrapDeg(cam.yaw - 3.14159265f)) < 4.0f;
    printf("C1 180 deg turn followed smoothly          %s\n", c1 ? "PASS" : "FAIL");
    if (!c1) ++gFail;

    printf("C4 fixed tilt error %.6f, roll (r0.z) %.6f\n", worstTilt, worstRoll);
    const bool c4 = worstTilt < 1e-5f && worstRoll < 1e-5f;
    printf("C4 horizon stays level (no roll)           %s\n", c4 ? "PASS" : "FAIL");
    if (!c4) ++gFail;
  }

  // --- C2: wrap around +/-180 takes the short way ------------------------
  {
    ChaseCam cam;
    Camera view = MakeCam((float)(179.0 / kDeg));
    cam.Reset(view);
    const float dt = 1.0f / 60.0f;
    const float hop = (float)(-179.0 / kDeg);
    const Vec3 vel(cosf(hop) * 12.0f, sinf(hop) * 12.0f, 0.0f);
    float travelled = 0.0f, prev = cam.yaw;
    for (int i = 0; i != 30; ++i) {
      cam.Update(bodyPos, vel, vel, dt, &view);
      travelled += fabsf(WrapDeg(cam.yaw - prev)) / kDeg;
      prev = cam.yaw;
    }
    printf("C2 total yaw travel for a 2 deg wrap: %.2f deg\n", travelled);
    const bool c2 = travelled < 10.0f && fabsf(WrapDeg(cam.yaw - hop)) < 2.0f;
    printf("C2 wrap takes the short way                %s\n", c2 ? "PASS" : "FAIL");
    if (!c2) ++gFail;
  }

  // --- C3: roll and pitch must not steer the camera ----------------------
  {
    ChaseCam cam;
    Camera view = MakeCam(0.5f);
    cam.Reset(view);
    const float dt = 1.0f / 60.0f;
    const Vec3 vel(cosf(0.5f) * 12.0f, sinf(0.5f) * 12.0f, -1.0f);
    float worst = 0.0f;
    for (int i = 0; i != 240; ++i) {
      const float roll = sinf(i * 0.11f) * 1.05f;   // +/- 60 deg
      const float pitch = sinf(i * 0.07f) * 0.70f;  // +/- 40 deg
      const Vec3 noseRolled(cosf(0.5f) * cosf(pitch), sinf(0.5f) * cosf(pitch),
                            sinf(pitch));
      const Vec3 span(-sinf(0.5f) * cosf(roll), cosf(0.5f) * cosf(roll), sinf(roll));
      (void)span;  // attitude would come from the body; only the nose is used
      const float before = cam.yaw;
      cam.Update(bodyPos, vel, noseRolled, dt, &view);
      worst = fmaxf(worst, fabsf(WrapDeg(cam.yaw - before)) / kDeg);
    }
    printf("C3 yaw drift while rolling/pitching: %.4f deg/frame\n", worst);
    const bool c3 = worst < 1e-4f;
    printf("C3 attitude swings do not move the yaw     %s\n", c3 ? "PASS" : "FAIL");
    if (!c3) ++gFail;
  }

  // --- C5: frame-rate independence --------------------------------------
  {
    float landed[2];
    const float rates[2] = {30.0f, 120.0f};
    for (int k = 0; k != 2; ++k) {
      ChaseCam cam;
      Camera view = MakeCam(0.0f);
      cam.Reset(view);
      const float dt = 1.0f / rates[k];
      const int steps = (int)(2.0f * rates[k]);
      for (int i = 0; i != steps; ++i)
        cam.Update(bodyPos, Vec3(0, 22.0f, 0), Vec3(0, 1, 0), dt, &view);
      landed[k] = cam.yaw;
    }
    printf("C5 30 fps yaw %.4f rad, 120 fps yaw %.4f rad\n", landed[0], landed[1]);
    const bool c5 = fabsf(landed[0] - landed[1]) < 0.01f &&
                    fabsf(WrapDeg(landed[1] - 1.5707964f)) < 1.0f;
    printf("C5 frame-rate independent smoothing        %s\n", c5 ? "PASS" : "FAIL");
    if (!c5) ++gFail;
  }

  // --- E1: stick expo -----------------------------------------------------
  {
    float worstMono = 1e9f;
    for (float x = -1.0f; x < 1.0f; x += 0.01f) {
      worstMono = fminf(worstMono, StickExpo(x + 0.01f) - StickExpo(x));
    }
    const float centre = StickExpo(0.25f) / 0.25f;  // slope near the centre
    const bool e1 = fabsf(StickExpo(1.0f) - 1.0f) < 1e-6f &&
                    fabsf(StickExpo(-1.0f) + 1.0f) < 1e-6f &&
                    fabsf(StickExpo(0.0f)) < 1e-6f &&
                    fabsf(StickExpo(-0.4f) + StickExpo(0.4f)) < 1e-6f &&
                    centre > 0.63f && centre < 0.68f && worstMono > 0.0f;
    printf("E1 expo: quarter stick %.0f%% of full, monotonic, odd, ends intact"
           "  %s\n", centre * 100.0f, e1 ? "PASS" : "FAIL");
    if (!e1) ++gFail;
  }

  // --- E2: touch stick axes -----------------------------------------------
  {
    // Radius 64, centre (86, 168): right and up must be positive, and the
    // full-deflection limit must hold. v0.18 had the aileron inverted.
    const TouchAxes right = TouchStickAxes(150, 168, 86, 168, 64.0f);
    const TouchAxes left = TouchStickAxes(22, 168, 86, 168, 64.0f);
    const TouchAxes up = TouchStickAxes(86, 104, 86, 168, 64.0f);
    const TouchAxes down = TouchStickAxes(86, 232, 86, 168, 64.0f);
    const TouchAxes far = TouchStickAxes(400, -400, 86, 168, 64.0f);
    const bool e2 = right.ail > 0.99f && fabsf(right.ele) < 1e-6f &&
                    left.ail < -0.99f && up.ele > 0.99f && down.ele < -0.99f &&
                    fabsf(far.ail) <= 1.0f && fabsf(far.ele) <= 1.0f;
    printf("E2 touch stick: right +%.2f ail, up +%.2f ele, clamped %.2f/%.2f  %s\n",
           right.ail, up.ele, far.ail, far.ele, e2 ? "PASS" : "FAIL");
    if (!e2) ++gFail;
  }

  // --- E3: wind vane projection -------------------------------------------
  {
    // Screen +x right, +y down. A northbound glider: headwind blows south
    // (needle points down the dial, tail up where the wind comes from), a
    // tailwind blows north (needle up), and an east wind from the left blows
    // right (needle right).
    const Vec3 north(0, 1, 0);
    float sx, sy;
    const bool head = WindVaneDir(Vec3(0, -6, 0), north, &sx, &sy);
    const bool headDown = head && fabsf(sx) < 1e-4f && sy > 0.99f;
    const bool tail = WindVaneDir(Vec3(0, 6, 0), north, &sx, &sy);
    const bool tailUp = tail && fabsf(sx) < 1e-4f && sy < -0.99f;
    const bool cross = WindVaneDir(Vec3(6, 0, 0), north, &sx, &sy);
    const bool crossRight = cross && sx > 0.99f && fabsf(sy) < 1e-4f;
    const bool calm = !WindVaneDir(Vec3(0, 0, 0), north, &sx, &sy);
    const bool e3 = headDown && tailUp && crossRight && calm;
    printf("E3 wind vane: headwind down, tailwind up, crosswind right, calm empty  %s\n",
           e3 ? "PASS" : "FAIL");
    if (!e3) ++gFail;
  }

  printf(gFail == 0 ? "OK: chase camera checks passed\n" : "FAILED %d check(s)\n",
         gFail);
  return gFail == 0 ? 0 : 1;
}
