// Physics regression gate (v0.39):
//   P1 reference trajectories over 20 s across planes/sites/inputs stay within
//      0.05 m position and 0.01 m/s speed of the pre-optimisation baseline
//   P2 real-time stepping: 10 s of wall time at 15 fps advances 10.0 s of
//      flight (within 1%) with no dropped steps
//   P3 a long stall is capped and never produces runaway substeps
#include <math.h>
#include <stdio.h>

#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/sim/step_policy.h"
#include "../src/terrain.h"
#include "../src/thermals.h"

namespace {
int gFail = 0;

void Check(const char* name, bool ok, const char* detail) {
  printf("%-56s %s  %s\n", name, ok ? "PASS" : "FAIL", detail);
  if (!ok) ++gFail;
}

struct Scenario {
  int plane, site;
  float ail, ele, rud;
  const char* name;
};

struct Ref {
  int t;
  float x, y, z, speed;
};

// Captured before the v0.39 physics optimisation (pc/traj_probe.cpp).
const Ref kRef[7][4] = {
    {// Weasel Meadow
     {5, 83.5906f, -1.3260f, 70.6801f, 6.3959f},
     {10, 121.8852f, -3.2952f, 62.2235f, 5.7430f},
     {15, 152.3277f, 6.2057f, 52.1441f, 8.9766f},
     {20, 183.7296f, 17.6921f, 54.7064f, 6.3092f}},
    {// Weasel Alpine
     {5, 87.8447f, -2.1000f, 95.8728f, 4.2863f},
     {10, 123.6107f, -14.5161f, 88.7397f, 7.9623f},
     {15, 144.0645f, -43.6813f, 84.3209f, 12.3782f},
     {20, 137.7629f, -108.5361f, 80.6251f, 13.3071f}},
    {// Ridge Coast
     {5, 93.2310f, -0.4999f, 59.7266f, 5.8338f},
     {10, 142.4756f, -1.8391f, 42.3283f, 9.8343f},
     {15, 170.2609f, 0.3341f, 38.4051f, 10.8785f},
     {20, 219.9291f, -1.1373f, 41.0065f, 5.7024f}},
    {// Micro Mountains
     {5, 69.7444f, 1.0242f, 148.7779f, 2.2039f},
     {10, 99.1414f, 6.1307f, 137.9613f, 8.1424f},
     {15, 126.1647f, 9.4830f, 132.9331f, 8.5305f},
     {20, 166.9991f, 12.1913f, 127.7944f, 6.7804f}},
    {// ASW15 Meadow
     {5, 130.1418f, -0.6859f, 66.8107f, 14.6438f},
     {10, 199.0596f, -5.0945f, 66.7815f, 13.5862f},
     {15, 261.9685f, -51.5568f, 49.6031f, 20.9522f},
     {20, 268.7846f, -175.4940f, 28.4837f, 29.8346f}},
    {// Weasel Meadow input (crashes; pose updated once for the v0.46 contact solver)
     {5, 67.0082f, -2.3673f, 31.9058f, 0.0000f},
     {10, 67.0082f, -2.3673f, 31.9058f, 0.0000f},
     {15, 67.0082f, -2.3673f, 31.9058f, 0.0000f},
     {20, 67.0082f, -2.3673f, 31.9058f, 0.0000f}},
    {// Weasel MtnPhoto (heightfield terrain)
     {5, -608.5371f, 706.8360f, 138.7103f, 4.5796f},
     {10, -589.5148f, 669.4705f, 139.7992f, 7.5340f},
     {15, -594.8771f, 637.6707f, 134.8290f, 12.2478f},
     {20, -618.6328f, 594.5633f, 142.5382f, 8.9855f}},
};
}  // namespace

int main() {
  char buf[240];

  // P1: the same deterministic setup as the reference probe.
  const Scenario sc[] = {
      {0, 0, 0.0f, 0.0f, 0.0f, "Weasel Meadow"},
      {0, 1, 0.0f, 0.0f, 0.0f, "Weasel Alpine"},
      {1, 2, 0.0f, 0.0f, 0.0f, "Ridge Coast"},
      {2, 4, 0.0f, 0.0f, 0.0f, "Micro Mountains"},
      {3, 0, 0.0f, 0.0f, 0.0f, "ASW15 Meadow"},
      {0, 0, 0.25f, -0.15f, 0.2f, "Weasel Meadow input"},
      {0, 5, 0.0f, 0.0f, 0.0f, "Weasel MtnPhoto"},
  };
  const int nSc = (int)(sizeof(sc) / sizeof(sc[0]));
  float worstPos = 0.0f, worstSpeed = 0.0f;
  const char* worstName = "";
  bool ok = true;
  for (int k = 0; k != nSc; ++k) {
    Terrain t;
    t.SetStyle(sc[k].site);
    World w;
    w.terrain = &t;
    w.turbulence = 0.3f;
    w.wind = t.WindDirection() * 6.0f;
    const TerrainStyle& st = t.Style();
    w.shearZ = st.dynamicSoaring ? st.height : 0.0f;
    w.shearSpan = st.dynamicSoaring ? 40.0f : 0.0f;
    w.leeSink = st.dynamicSoaring;
    ThermalField tf;
    tf.Build(sc[k].site);
    w.thermals = &tf;

    Vec3 site, uphill;
    t.LaunchSite(&site, &uphill);
    const Vec3 p(site.x, site.y, site.z + st.launchAgl);
    const Vec3 wd = t.WindDirection();
    const Vec3 heading(-wd.x, -wd.y, 0.0f);
    const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(heading.y, heading.x));
    Glider g;
    g.Init(PlaneDef(sc[k].plane), p, rot);
    g.SetYawDamper(1.0f);
    g.SetElevatorScale(PlaneElevatorScale(sc[k].plane));
    g.Relaunch(p, rot, PlaneInfo(sc[k].plane).launchSpeed);
    float ch[10] = {sc[k].ail, sc[k].ele, sc[k].rud, 0};
    g.SetControls(ch);
    int refIdx = 0;
    for (int s = 1; s <= 2000; ++s) {
      g.Update(1.0f / 100.0f, w);
      if (s % 500 != 0) continue;
      const Ref& r = kRef[k][refIdx++];
      const RigidBody& b = g.Body();
      const float dx = b.pos.x - r.x, dy = b.pos.y - r.y, dz = b.pos.z - r.z;
      const float dp = sqrtf(dx * dx + dy * dy + dz * dz);
      const float ds = fabsf(g.Speed() - r.speed);
      if (dp > worstPos) {
        worstPos = dp;
        worstName = sc[k].name;
      }
      if (ds > worstSpeed) worstSpeed = ds;
      if (dp > 0.05f || ds > 0.01f) {
        ok = false;
        printf("  P1 drift %s t=%d pos %.4f m speed %.4f m/s\n", sc[k].name, r.t, dp, ds);
      }
    }
  }
  snprintf(buf, sizeof buf, "worst pos %.4f m (%s), worst speed %.4f m/s (limits 0.05 / 0.01)",
           worstPos, worstName, worstSpeed);
  Check("P1 reference trajectories preserved over 20 s", ok, buf);

  // P2: 10 s of wall time at 15 fps = 150 frames of 1/15 s.
  {
    PhysicsStepper st;
    float total = 0.0f;
    int dropped = 0, maxSteps = 0;
    int minSteps = 999;
    for (int f = 0; f != 150; ++f) {
      int d = 0;
      const int n = st.Advance(1.0f / 15.0f, 0.01f, &d);
      total += (float)n * 0.01f;
      dropped += d;
      if (n > maxSteps) maxSteps = n;
      if (n < minSteps) minSteps = n;
    }
    const bool ok15 = fabsf(total - 10.0f) <= 0.1f && dropped == 0 && maxSteps <= PhysicsStepper::kMaxSteps &&
                      minSteps >= 6;
    snprintf(buf, sizeof buf, "flight %.3f s in 10.0 s wall, steps/frame %d..%d, dropped %d",
             total, minSteps, maxSteps, dropped);
    Check("P2 15 fps loop advances real-time flight (10 s)", ok15, buf);
  }

  // P3: a 5 s stall is capped at kMaxFrameDt; steady frames stay bounded.
  {
    PhysicsStepper st;
    int d = 0;
    const int nStall = st.Advance(5.0f, 0.01f, &d);
    bool okCap = nStall <= PhysicsStepper::kMaxSteps && d == 0;
    float total = (float)nStall * 0.01f;
    for (int f = 0; f != 90; ++f) {
      int dd = 0;
      const int n = st.Advance(1.0f / 15.0f, 0.01f, &dd);
      total += (float)n * 0.01f;
      if (n > PhysicsStepper::kMaxSteps) okCap = false;
      if (dd != 0) okCap = false;
    }
    // 0.25 s cap + 6 s at 15 fps = 6.25 s (within one step), not 11 s.
    okCap = okCap && fabsf(total - 6.25f) <= 0.05f;
    snprintf(buf, sizeof buf, "stall 5 s -> %d steps (cap %d), total %.2f s", nStall,
             PhysicsStepper::kMaxSteps, total);
    Check("P3 long-stall cap prevents runaway substeps", okCap, buf);
  }

  if (gFail == 0) printf("OK: physics checks passed\n");
  else printf("FAILED %d physics check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
