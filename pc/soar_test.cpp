// Soaring checks:
//   S1 a thermal's core lifts, its ring sinks, outside is dead air
//   S2 the column is dead at the surface and dies above its top
//   S3 thermals drift downwind and wrap instead of vanishing
//   S4 a glider that enters a thermal climbs, where it would otherwise sink
//   S5 the flight clock counts only while flying and keeps the best
#include <math.h>
#include <stdio.h>

#include "../src/content.h"
#include "../src/score.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
#include "../src/thermals.h"

static int gFail = 0;

// Flies hands-off from the launch site with the slope's lift disabled, so the
// only thing that can make it climb is the thermal field. Returns the height
// change over the glide.
static float GlideGain(bool withThermals, float* seconds) {
  Terrain terrain;
  terrain.SetStyle(0);
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);
  const Vec3 contour(-uphill.y, uphill.x, 0);
  const Vec3 p(site.x, site.y, site.z + 25.0f);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));

  World world;
  world.terrain = nullptr;  // no ridge lift: isolate the thermal
  world.turbulence = 0.0f;
  world.wind = Vec3(0, 0, 0);
  ThermalField field;
  field.Build(0);
  field.count = 1;
  // The column sits under the glider, so it is in the core from the throw.
  field.list[0].x = site.x + contour.x * 40.0f;
  field.list[0].y = site.y + contour.y * 40.0f;
  field.list[0].radius = 35.0f;
  field.list[0].core = 4.5f;
  if (withThermals) world.thermals = &field;

  Glider g;
  g.Init(PlaneDef(0), p, rot);
  g.SetYawDamper(1.0f);
  float ch[10] = {0};
  g.SetControls(ch);
  g.Relaunch(p, rot, 10.0f);

  const float start = g.Body().pos.z;
  float best = start;
  const float dt = 1.0f / 200.0f;
  int i = 0;
  for (; i != 200 * 25; ++i) {
    field.Update(dt, world.wind);
    g.Update(dt, world);
    if (g.Crashed()) break;
    best = fmaxf(best, g.Body().pos.z);
  }
  *seconds = i * dt;
  return best - start;
}

int main() {
  char buf[200];

  // S1: core lifts, ring sinks, far away is dead.
  {
    ThermalField f;
    f.Build(0);
    f.count = 1;
    Thermal& t = f.list[0];
    // Mid-height above the ground: the fade-in is over by 15 m AGL.
    const float agl = 120.0f;
    const Vec3 core(t.x, t.y, agl);
    const float centre = f.Lift(core, agl);
    const Vec3 ringPos(t.x + 2.2f * t.radius, t.y, agl);
    const float ring = f.Lift(ringPos, agl);
    const Vec3 farPos(t.x + 5.0f * t.radius, t.y, agl);
    const float far = f.Lift(farPos, agl);
    const bool s1 = centre > 0.85f * t.core && ring < -0.1f && fabsf(far) < 1e-4f;
    snprintf(buf, sizeof buf, "core +%.2f, ring %+.2f, far %+.3f m/s (core %.1f)",
             centre, ring, far, t.core);
    printf("S1 thermal core lifts, ring sinks, outside dead: %s  %s\n", s1 ? "PASS" : "FAIL", buf);
    if (!s1) ++gFail;
  }

  // S2: nothing at the surface, nothing above the top.
  {
    ThermalField f;
    f.Build(0);
    f.count = 1;
    const Thermal& t = f.list[0];
    const float surface = f.Lift(Vec3(t.x, t.y, 0.0f), 0.0f);
    const float low = f.Lift(Vec3(t.x, t.y, 5.0f), 5.0f);
    const float high = f.Lift(Vec3(t.x, t.y, t.top + 5.0f), t.top + 5.0f);
    const bool s2 = fabsf(surface) < 1e-4f && low > 0.0f && low < 0.5f * t.core &&
                    fabsf(high) < 1e-4f;
    snprintf(buf, sizeof buf, "surface %.3f, 5 m AGL %.2f, above top %.3f m/s", surface, low,
             high);
    printf("S2 column starts at the ground and dies at the top: %s  %s\n", s2 ? "PASS" : "FAIL",
           buf);
    if (!s2) ++gFail;
  }

  // S3: drift with the wind, and wrap rather than disappear.
  {
    ThermalField f;
    f.Build(0);
    f.count = 1;
    f.list[0].x = 400.0f;
    f.list[0].y = 0.0f;
    const Vec3 wind(6.0f, 0.0f, 0.0f);
    const float x0 = f.list[0].x;
    for (int i = 0; i != 200; ++i) f.Update(1.0f / 200.0f, wind);
    // One second of drift at 55% of 6 m/s.
    const float drift1s = f.list[0].x - x0;
    // Keep updating: the column must wrap, not drift away forever.
    for (int i = 0; i != 200 * 20; ++i) f.Update(1.0f / 200.0f, wind);
    const bool s3 = fabsf(drift1s - 6.0f * ThermalField::kDrift) < 0.05f &&
                    fabsf(f.list[0].x) <= ThermalField::kWrapX + 1e-3f;
    snprintf(buf, sizeof buf, "drift %.2f m/s, x after 21 s %.0f (wrap %.0f)", drift1s,
             f.list[0].x, ThermalField::kWrapX);
    printf("S3 thermals drift with the wind and wrap: %s  %s\n", s3 ? "PASS" : "FAIL", buf);
    if (!s3) ++gFail;
  }

  // S4: a thermal on the flight path turns a descent into a climb.
  {
    float tNo = 0, tYes = 0;
    const float gainNo = GlideGain(false, &tNo);
    const float gainYes = GlideGain(true, &tYes);
    const bool s4 = gainYes > 8.0f && gainYes > gainNo + 8.0f;
    snprintf(buf, sizeof buf, "without thermals %+.1f m, with %+.1f m (%.1f s)", gainNo, gainYes,
             tYes);
    printf("S4 a thermal on the path gives height: %s  %s\n", s4 ? "PASS" : "FAIL", buf);
    if (!s4) ++gFail;
  }

  // S5: the clock runs only while flying and keeps the best.
  {
    FlightScore s;
    s.Start();
    for (int i = 0; i != 100; ++i) s.Update(0.1f);  // 10 s
    const bool running = s.running && fabsf(s.current - 10.0f) < 0.01f;
    const bool record1 = s.Stop();
    const float firstBest = s.best;
    s.Update(5.0f);  // stopped: must not count
    const bool stopped = fabsf(s.current - 10.0f) < 0.01f;
    s.Start();
    for (int i = 0; i != 30; ++i) s.Update(0.1f);  // 3 s, worse than the best
    const bool noRecord = !s.Stop() && fabsf(s.best - firstBest) < 0.01f;
    s.Start();
    for (int i = 0; i != 200; ++i) s.Update(0.1f);  // 20 s, a record
    const bool record2 = s.Stop() && fabsf(s.best - 20.0f) < 0.01f;
    char t[8];
    FormatDuration(t, sizeof t, 125.0f);
    const bool fmt = t[0] == '2' && t[1] == ':' && t[2] == '0' && t[3] == '5';
    const bool s5 = running && record1 && stopped && noRecord && record2 && fmt;
    snprintf(buf, sizeof buf, "10 s record, 3 s no, 20 s record, 125 s -> %s", t);
    printf("S5 flight clock and best time: %s  %s\n", s5 ? "PASS" : "FAIL", buf);
    if (!s5) ++gFail;
  }

  printf(gFail == 0 ? "OK: soaring checks passed\n" : "FAILED %d check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
