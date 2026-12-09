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

  // --- E4: PicaSim ground view - sane lens, model and horizon framed -------
  // Ported from PicaSim (src/cameras.h): FOV 70 deg, auto zoom 0.65 toward the
  // lens that just covers the model, and the aim lowered by 60% of the model's
  // height above the eye (scaled by 1-autoZoom).
  {
    const int H = SCR_H;
    const GroundView gv;
    const Vec3 eye(0, 0, 1.65f);  // PicaSim observerHeight
    const float radius = 0.82f;   // a 1.6 m span glider
    bool horizonInFrame = true, modelInFrame = true, lensSane = true;
    float minFov = 9.9f, maxFov = 0.0f, worstHorizon = -1e9f;
    float prevFov = 0.0f;
    for (int k = 0; k <= 60; ++k) {
      const float dist = 8.0f + k * 4.0f;           // 8 .. 248 m
      const float elev = -0.6f + (k % 20) * 0.05f;  // -34 .. +61 degrees
      const Vec3 target = eye + Vec3(cosf(elev) * dist, 0.0f, sinf(elev) * dist);
      const PilotAim a = AimPilotCamera(eye, target, radius, gv, 0.0f);
      minFov = fminf(minFov, a.fovY);
      maxFov = fmaxf(maxFov, a.fovY);

      Camera cam;
      cam.pos = eye;
      cam.forward = a.forward;
      cam.up = Vec3(0, 0, 1);
      cam.fovY = a.fovY;
      cam.Update();
      const float focal = (H * 0.5f) / tanf(cam.fovY * 0.5f);
      const float hy = H * 0.5f + focal * (cam.forward.z / cam.up.z);
      worstHorizon = fmaxf(worstHorizon, hy);
      // PicaSim biases the aim toward the horizon rather than clamping the
      // pitch: with a 25-43 deg lens the ground stays framed while the model is
      // within about 20 deg of the eye either way. Beyond that the view follows
      // the model, as it does in PicaSim - you are looking up (or down) at the
      // aeroplane.
      if (fabsf(elev) < 0.35f && (hy < 0.0f || hy > H - 1)) horizonInFrame = false;

      const float gap = fabsf(elev - a.pitch);
      if (!(gap < a.fovY * 0.5f)) modelInFrame = false;

      // Never a telescope, never a fisheye, and no violent breathing between
      // neighbouring distances (5 m apart here).
      if (a.fovY < 0.15f || a.fovY > 1.45f) lensSane = false;
      if (k > 0 && fabsf(a.fovY - prevFov) > 0.25f) lensSane = false;
      prevFov = a.fovY;
    }
    snprintf(buf, sizeof buf, "fov %.0f..%.0f deg, worst horizon row %.0f of %d",
             minFov * 57.2958f, maxFov * 57.2958f, worstHorizon, H);
    const bool e4 = horizonInFrame && modelInFrame && lensSane;
    printf("E4 ground view: sane lens, model and horizon framed: %s  %s\n",
           e4 ? "PASS" : "FAIL", buf);
    if (!e4) ++gFail;
  }

  // --- E5: the aim is biased toward the horizon ---------------------------
  {
    const GroundView gv;
    const Vec3 eye(0, 0, 1.65f);
    const Vec3 target = eye + Vec3(40.0f, 0.0f, 25.0f);  // 32 degrees up
    const Vec3 aim = GroundAimPoint(gv, eye, target);
    const float modelPitch = atan2f(25.0f, 40.0f);
    const float aimPitch = atan2f(aim.z - eye.z, 40.0f);
    const float lowered = modelPitch - aimPitch;
    const float keep = (aim.z - eye.z) / (target.z - eye.z);
    const float expect = 1.0f - 0.6f * (1.0f - gv.autoZoom);  // 0.79
    const bool e5 = fabsf(keep - expect) < 1e-4f && lowered > 0.05f;
    snprintf(buf, sizeof buf, "aim %.1f deg below the model, keeps %.2f of the offset",
             lowered * 57.2958f, keep);
    printf("E5 aim is biased toward the horizon: %s  %s\n", e5 ? "PASS" : "FAIL", buf);
    if (!e5) ++gFail;
  }

  // --- E6: the attitude window keeps the model in its own frame -----------
  {
    const Vec3 eye(0, 0, 1.65f);
    const float radius = 0.82f;
    bool allIn = true;
    float minFov = 9.9f, maxFov = 0.0f;
    for (int k = 0; k <= 40; ++k) {
      const float dist = 8.0f + k * 6.0f;  // 8 m .. 248 m
      const float elev = -0.6f + (k % 13) * 0.1f;
      const Vec3 target = eye + Vec3(cosf(elev) * dist, 0, sinf(elev) * dist);
      const float fov = ZoomViewFov(radius, dist);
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
      const float spanPx = focal * (1.6f / dist);
      if (spanPx < 12.0f) allIn = false;
    }
    snprintf(buf, sizeof buf, "fov %.2f..%.2f deg, span >= 12 px", minFov * 57.2958f,
             maxFov * 57.2958f);
    printf("E6 attitude window keeps the model framed at any range: %s  %s\n",
           allIn ? "PASS" : "FAIL", buf);
    if (!allIn) ++gFail;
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

  // --- E8: transmitter elevator direction --------------------------------
  {
    // The TX ELEV setting flips the raw channel before the model's own
    // convention, and both settings must still mean "up = climb" for the pilot.
    const float normal = StickElevatorTx(1.0f, false);   // standard radio
    const float inverted = StickElevatorTx(1.0f, true);  // reversed radio
    const float invertedDown = StickElevatorTx(-1.0f, true);
    const bool e8 = normal < 0.0f && inverted > 0.0f && invertedDown < 0.0f &&
                    fabsf(fabsf(normal) - kElevatorRate) < 1e-6f &&
                    fabsf(fabsf(inverted) - kElevatorRate) < 1e-6f;
    printf("E8 TX elevator direction flips the channel  %s\n", e8 ? "PASS" : "FAIL");
    if (!e8) ++gFail;
  }

  printf(gFail == 0 ? "OK: chase camera checks passed\n" : "FAILED %d check(s)\n",
         gFail);
  return gFail == 0 ? 0 : 1;
}
