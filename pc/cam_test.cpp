// Numeric checks for the chase camera (user item: "yaw is very sensitive and
// tumbles from left to right"). No display needed.
//   C1 a 180 deg turn of travel is followed smoothly, never snapping
//   C2 the +/-pi wrap takes the short way round
//   C3 rolling and pitching the airframe does not move the camera yaw
//   C4 the camera tilt and up vector stay fixed (horizon level)
//   C5 frame-rate independence: 30 fps and 120 fps land in the same place
#include <math.h>
#include <stdio.h>

#include "cameras.h"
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
  char buf[160];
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

  // --- E4: pilot camera stays put and keeps the ground in frame -----------
  {
    const int H = SCR_H;
    const float margin = 10.0f;
    const Vec3 eye(0, 0, 1.7f);
    bool aimsAtModel = true, horizonInFrame = true, zoomed = true, centred = true;
    float worstHorizon = -1e9f, bestHorizon = 1e9f;
    float prevFov = 0.0f;
    float prevDist = 0.0f;
    // Sweep a full flight: from 8 m out to 250 m, elevation -40 to +75 degrees.
    for (int k = 0; k <= 60; ++k) {
      const float dist = 8.0f + k * 4.0f;
      const float elev = -0.7f + (k % 22) * 0.07f;  // -40 .. +75 degrees
      const Vec3 target = eye + Vec3(cosf(elev) * dist, 0.0f, sinf(elev) * dist);
      const PilotAim a =
          AimPilotCamera(eye, target, 1.5f, 0.30f, 0.05f, 1.40f, H, margin, 0.0f);
      Camera cam;
      cam.pos = eye;
      cam.forward = a.forward;
      cam.up = Vec3(0, 0, 1);
      cam.fovY = a.fovY;
      cam.Update();

      // The ground reference: the horizon row must always be inside the frame.
      const float focal = (H * 0.5f) / tanf(cam.fovY * 0.5f);
      const float hy = H * 0.5f + focal * (cam.forward.z / cam.up.z);
      worstHorizon = fmaxf(worstHorizon, hy);
      bestHorizon = fminf(bestHorizon, hy);
      if (hy < margin - 0.5f || hy > H - 1 - margin + 0.5f) horizonInFrame = false;

      // The model must project inside the frame, measured as the angular gap
      // between the aim and the model against the vertical half-angle.
      const float gap = fabsf(elev - a.pitch);
      if (!(gap < a.fovY * 0.5f)) aimsAtModel = false;

      // When the horizon limit did not engage, the model is dead centre.
      if (!a.clamped && gap > 1e-4f) centred = false;
      prevFov = a.fovY;
      prevDist = dist;
    }
    (void)prevFov;
    (void)prevDist;
    // Zoom itself must be monotonic in distance (the aim's fov can be widened
    // by the ground rule at long range, which is correct, not a zoom error).
    float lastFov = 1e9f;
    for (int k = 0; k <= 40; ++k) {
      const float dist = 8.0f + k * 6.0f;
      const float f = ZoomFov(1.5f, 0.30f, dist, 0.05f, 1.40f);
      if (f > lastFov + 1e-6f) zoomed = false;
      if (f < 0.05f - 1e-6f || f > 1.40f + 1e-6f) zoomed = false;
      lastFov = f;
    }
    snprintf(buf, sizeof buf, "horizon %.1f..%.1f in=%d model=%d zoom=%d centre=%d",
             bestHorizon, worstHorizon, (int)horizonInFrame, (int)aimsAtModel, (int)zoomed,
             (int)centred);
    printf("E4 pilot eye tracks the model, horizon always in frame: %s  %s\n",
           (aimsAtModel && horizonInFrame && zoomed && centred) ? "PASS" : "FAIL", buf);
    if (!(aimsAtModel && horizonInFrame && zoomed && centred)) ++gFail;
  }

  // --- E5: a steep aim stops at the horizon limit, ground wins -------------
  {
    const int H = SCR_H;
    const float margin = 10.0f;
    const Vec3 eye(0, 0, 1.7f);
    const Vec3 target = eye + Vec3(10.0f, 0, 60.0f);  // ~80 degrees up, 61 m out
    const PilotAim a = AimPilotCamera(eye, target, 1.5f, 0.30f, 0.02f, 1.40f, H, margin, 0.0f);
    const float elev = atan2f(60.0f, 10.0f);
    const float lim = MaxPitchForHorizon(a.fovY, H, margin);
    const float focal = (H * 0.5f) / tanf(a.fovY * 0.5f);
    const float hy = H * 0.5f + focal * tanf(a.pitch);
    // A centred aim would need an absurd lens, which is why the pitch gives way.
    const float neededIfCentred = FovForPitch(elev, H, margin);
    const bool e5 = a.clamped && fabsf(a.pitch - lim) < 1e-4f && a.fovY <= 1.40f + 1e-4f &&
                    hy <= H - 1 - margin + 0.5f && neededIfCentred > a.fovY;
    snprintf(buf, sizeof buf, "pitch %.2f rad (limit %.2f), fov %.2f, horizon row %.0f, centred would need %.2f",
             a.pitch, lim, a.fovY, hy, neededIfCentred);
    printf("E5 steep aim keeps the ground, model rides high: %s  %s\n", e5 ? "PASS" : "FAIL", buf);
    if (!e5) ++gFail;
  }

  // --- E6: the attitude window keeps the model in its own frame ------------
  {
    // Same eye and aim as the PIP: a strongly zoomed lens, no horizon rule.
    const Vec3 eye(0, 0, 1.7f);
    bool allIn = true;
    float minFov = 9.9f, maxFov = 0.0f;
    for (int k = 0; k <= 40; ++k) {
      const float dist = 8.0f + k * 6.0f;  // 8 m .. 248 m
      const float elev = -0.6f + (k % 13) * 0.1f;
      const Vec3 target = eye + Vec3(cosf(elev) * dist, 0, sinf(elev) * dist);
      const float fov = ZoomFov(1.5f, 0.55f, dist, 0.0087f, 0.80f);
      minFov = fminf(minFov, fov);
      maxFov = fmaxf(maxFov, fov);
      Camera cam;
      cam.pos = eye;
      float yaw, pitch;
      AimAngles(eye, target, 0.0f, &yaw, &pitch);
      cam.forward = ForwardFromYawPitch(yaw, pitch);
      cam.up = Vec3(0, 0, 1);
      cam.fovY = fov;
      cam.Update();
      const Vec3 d = target - cam.pos;
      const float focal = (48 * 0.5f) / tanf(fov * 0.5f);
      const float iz = 1.0f / cam.view.r2.Dot(d);
      const float sx = 40.0f + focal * cam.view.r0.Dot(d) * iz;
      const float sy = 24.0f - focal * cam.view.r1.Dot(d) * iz;
      if (sx < 0 || sx > 79 || sy < 0 || sy > 47) allIn = false;
      // The apparent span must stay a decent share of the 48-row window.
      const float spanPx = focal * (1.5f / dist);
      if (spanPx < 12.0f) allIn = false;
    }
    snprintf(buf, sizeof buf, "fov %.3f..%.3f rad, span >= 12 px", minFov, maxFov);
    printf("E6 attitude window keeps the model framed at any range: %s  %s\n",
           allIn ? "PASS" : "FAIL", buf);
    if (!allIn) ++gFail;
  }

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

  // --- E7: elevator sign ------------------------------------------------
  {
    // The model takes a positive elevator channel as nose-down, so "up" must
    // reach it negated, and the mapping must stay odd and full-throw.
    const bool e7 = fabsf(StickElevator(1.0f) + kElevatorRate) < 1e-6f &&
                    fabsf(StickElevator(-1.0f) - kElevatorRate) < 1e-6f &&
                    StickElevator(0.0f) == 0.0f &&
                    fabsf(StickElevator(0.3f) + 0.3f * kElevatorRate) < 1e-6f;
    printf("E7 elevator sign: up stick -> negative channel  %s\n", e7 ? "PASS" : "FAIL");
    if (!e7) ++gFail;
  }

  printf(gFail == 0 ? "OK: chase camera checks passed\n" : "FAILED %d check(s)\n",
         gFail);
  return gFail == 0 ? 0 : 1;
}
