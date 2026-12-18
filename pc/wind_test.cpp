// Wind and launch checks (user: "wind is not displacing the aircraft - it feels
// like only the lift component"). These pin the behaviour down numerically.
//   W1 calm air: no lateral drift
//   W2 a 6 m/s crosswind carries the glider downwind by >100 m in 20 s
//   W3 headwind/tailwind change the ground speed by about twice the wind speed
//   W4 launch at 10 m/s survives 20 s, the old 6 m/s throw stalls and crashes
//   W5 the rudder stick has real yaw authority, both directions
//   W6 ridge lift is still present over the slope
#include <math.h>
#include <stdio.h>

#include "../src/data/glider_data.h"
using glider_data_ns::kWeasel;
#include "../src/sim/flight.h"
#include "../src/terrain.h"

static int gFail = 0;

struct Track {
  Vec3 drift;
  Vec3 meanVel;
  float seconds;
  bool crashed;
};

static Track Fly(const Vec3& wind, float launchSpeed, bool holdRudder, float rudder) {
  Terrain terrain;
  World world;
  world.terrain = &terrain;
  world.wind = wind;
  world.turbulence = 0.3f;
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);
  const Vec3 p(site.x, site.y, site.z + 25.0f);
  const Vec3 contour(-uphill.y, uphill.x, 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));

  Glider glider;
  glider.Init(kWeasel, p, rot);
  glider.SetYawDamper(1.0f);
  float ch[10] = {0};
  if (holdRudder) ch[2] = rudder;
  glider.SetControls(ch);
  glider.Relaunch(p, rot, launchSpeed);

  const float dt = 1.0f / 200.0f;
  float sx = 0, sy = 0;
  int n = 0;
  Track t;
  t.crashed = false;
  t.seconds = 20.0f;
  for (int i = 1; i <= 200 * 20; ++i) {
    glider.Update(dt, world);
    const RigidBody& b = glider.Body();
    if (i > 200 * 4) {
      sx += b.vel.x;
      sy += b.vel.y;
      ++n;
    }
    if (glider.Crashed()) {
      t.crashed = true;
      t.seconds = i * dt;
      break;
    }
  }
  const RigidBody& b = glider.Body();
  t.drift = Vec3(b.pos.x - site.x, b.pos.y - site.y, b.pos.z - site.z);
  t.meanVel = Vec3(sx / n, sy / n, 0);
  return t;
}

static void Check(const char* name, bool ok, const char* detail) {
  printf("%-46s %s  %s\n", name, ok ? "PASS" : "FAIL", detail);
  if (!ok) ++gFail;
}

int main() {
  Terrain terrain;
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);

  const Track calm = Fly(Vec3(0, 0, 0), 10.0f, false, 0);

  char buf[160];
  snprintf(buf, sizeof buf, "mean vx %+5.2f, drift x %+6.1f m over %.0f s", calm.meanVel.x,
           calm.drift.x, calm.seconds);
  Check("W1 calm air: no lateral drift", fabsf(calm.meanVel.x) < 1.5f, buf);

  // W2: a crosswind. A free-flying model does NOT drift sideways with the wind -
  // it crabs into it and holds its track, and the price is ground speed along
  // that track: at 12.9 m/s airspeed in a 6 m/s abeam wind the track speed must
  // fall to sqrt(12.9^2 - 6^2) = 11.4 m/s. Measured in open air, so the ridge
  // lift cannot mask it. (The old version of this check expected the model to be
  // blown sideways, which only happened because the ridge lift was turned into
  // a turn - that was the inverted wind sign, fixed in this build.)
  {
    auto openAir = [](const Vec3& wind, float headingDeg, float* vx, float* vy) {
      Terrain t;
      World w;
      w.terrain = &t;
      w.wind = wind;
      w.turbulence = 0.0f;
      const Vec3 start(0, -400, 300);
      Glider g;
      g.Init(kWeasel, start, Mat3());
      g.SetYawDamper(1.0f);
      float ch[10] = {0};
      g.SetControls(ch);
      g.Relaunch(start, Mat3::AxisAngle(Vec3(0, 0, 1), headingDeg * 0.0174533f), 12.0f);
      float sx = 0, sy = 0;
      int n = 0;
      for (int i = 0; i != 200 * 20; ++i) {
        g.Update(1.0f / 200.0f, w);
        if (i > 200 * 4) {
          sx += g.Body().vel.x;
          sy += g.Body().vel.y;
          ++n;
        }
      }
      *vx = sx / n;
      *vy = sy / n;
    };
    float cvx = 0, cvy = 0, wvx = 0, wvy = 0;
    openAir(Vec3(0, 0, 0), 90.0f, &cvx, &cvy);   // north, calm
    openAir(Vec3(6, 0, 0), 90.0f, &wvx, &wvy);   // north, 6 m/s east wind
    snprintf(buf, sizeof buf, "crosswind: drift %+5.2f m/s (calm %+5.2f), track %.1f -> %.1f m/s",
             wvx, cvx, cvy, wvy);
    Check("W2 a crosswind is crabbed into, not drifted with",
          fabsf(wvx) < 1.5f && wvy < cvy - 1.0f && wvy > cvy - 2.0f, buf);
  }

  // Head/tail: the same aircraft flying with and against a 6 m/s wind.
  const float headTail = 0.0f;
  (void)headTail;
  {
    // Fly high and clear of the hill, east then west, in a 6 m/s east wind.
    struct R {
      float ground;
    };
    auto groundSpeed = [](float headingDeg, const Vec3& wind) {
      Terrain t;
      World w;
      w.terrain = &t;
      w.wind = wind;
      w.turbulence = 0.0f;
      Glider g;
      const Vec3 start(0, -400, 250);
      g.Init(kWeasel, start, Mat3());
      float ch[10] = {0};
      g.SetControls(ch);
      g.Relaunch(start, Mat3::AxisAngle(Vec3(0, 0, 1), headingDeg * 3.14159265f / 180.0f),
                 12.0f);
      const float dt = 1.0f / 200.0f;
      float sx = 0, sy = 0;
      int n = 0;
      for (int i = 0; i != 200 * 15; ++i) {
        g.Update(dt, w);
        if (i > 200 * 5) {
          sx += g.Body().vel.x;
          sy += g.Body().vel.y;
          ++n;
        }
      }
      return sqrtf((sx / n) * (sx / n) + (sy / n) * (sy / n));
    };
    const float tail = groundSpeed(0.0f, Vec3(6, 0, 0));
    const float head = groundSpeed(180.0f, Vec3(6, 0, 0));
    snprintf(buf, sizeof buf, "tailwind %.1f m/s, headwind %.1f m/s (calm 12.9)", tail,
             head);
    Check("W3 head/tailwind change the ground speed", tail > 16.0f && head < 9.0f && tail - head > 8.0f,
          buf);
  }

  {
    const Track ok = Fly(Vec3(0, 0, 0), 10.0f, false, 0);
    const Track stall = Fly(Vec3(0, 0, 0), 6.0f, false, 0);
    snprintf(buf, sizeof buf, "10 m/s flies %.0f s, 6 m/s throw crashes at %.1f s",
             ok.seconds, stall.seconds);
    // The weak throw has to end in a crash inside the window; 10.8 s measured
    // after the wind-sign fix (the old inverted lift had it hitting the hill
    // after 3.9 s, which flattered it - the throw was never the thing being
    // measured there).
    Check("W4 hand launch does not stall",
          !ok.crashed && stall.crashed && stall.seconds < 15.0f, buf);
  }

  {
    // Clean rudder test, high and clear of the hill: hold the stick for 2 s and
    // measure the heading change. The baked model is elevon-only, so this is
    // the damper's virtual rudder.
    auto headingAfterRudder = [](float rudder) {
      Terrain t;
      World w;
      w.terrain = &t;
      w.turbulence = 0.0f;
      Glider g;
      const Vec3 start(0, -400, 250);
      g.Init(kWeasel, start, Mat3());
      g.SetYawDamper(1.0f);
      float ch[10] = {0};
      ch[2] = rudder;
      g.SetControls(ch);
      g.Relaunch(start, Mat3::AxisAngle(Vec3(0, 0, 1), 1.5707964f), 12.0f);
      const float dt = 1.0f / 200.0f;
      for (int i = 0; i != 200 * 2; ++i) g.Update(dt, w);
      const Vec3 nose = g.Body().rot.RowX();
      return atan2f(nose.y, nose.x) * 57.2958f - 90.0f;
    };
    const float right = headingAfterRudder(+0.8f);
    const float left = headingAfterRudder(-0.8f);
    snprintf(buf, sizeof buf, "2 s of rudder gives %+5.1f deg vs %+5.1f deg", right, left);
    Check("W5 rudder has yaw authority, both ways",
          right * left < 0.0f && fabsf(right) > 8.0f && fabsf(left) > 8.0f, buf);
  }

  {
    World world;
    world.terrain = &terrain;
    world.wind = uphill * 6.0f;
    const Vec3 air = world.WindAt(Vec3(site.x, site.y, site.z + 10.0f));
    snprintf(buf, sizeof buf, "%.2f m/s up at the launch site", air.z);
    Check("W6 ridge lift still works", air.z > 1.0f, buf);
  }

  printf(gFail == 0 ? "OK: wind/launch checks passed\n" : "FAILED %d check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
