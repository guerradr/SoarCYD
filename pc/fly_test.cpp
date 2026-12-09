// PC-side flight test: flies the Weasel with the CYD port's flight model and
// checks it is stable, glides, and responds to controls. No display needed.
#include <math.h>
#include <stdio.h>

#include "../src/data/glider_data.h"
using glider_data_ns::kWeasel;
#include "../src/sim/flight.h"
#include "../src/terrain.h"

static bool is_finite(const Vec3& v) { return isfinite(v.x) && isfinite(v.y) && isfinite(v.z); }

int main() {
  Terrain terrain;
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);
  printf("terrain at launch: %.1f m (launch z %.1f)\n", terrain.Height(site.x, site.y), site.z);

  World world;
  world.terrain = &terrain;
  world.wind = Vec3(0, 0, 0);

  Glider glider;
  const Vec3 launch(site.x, site.y, site.z + 100.0f);
  glider.Init(kWeasel, launch, Mat3());
  const Vec3 contour(-uphill.y, uphill.x, 0);
  const Mat3 launchRot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(contour.y, contour.x));

  // Trim: controls centred.
  float ch[10] = {0};
  glider.SetControls(ch);
  glider.Relaunch(launch, launchRot, 9.0f);

  const float dt = 1.0f / 200.0f;
  float t = 0;
  float minZ = 1e9f, maxSpeed = 0, minSpeed = 1e9f;
  bool ok = true;
  // Ridge lift: wind blowing uphill over the slope must make the air rise.
  {
    World windy = world;
    windy.wind = uphill * 6.0f;
    const Vec3 air = windy.WindAt(Vec3(site.x, site.y, site.z + 10.0f));
    printf("ridge lift at launch: %.1f m/s up\n", air.z);
    if (air.z < 1.0f) {
      printf("FAIL: no ridge lift over the hill\n");
      ok = false;
    }
  }
  int flewSteps = 0;
  for (int step = 0; step != 200 * 20; ++step) {
    glider.Update(dt, world);
    t += dt;
    flewSteps = step;
    if (glider.Crashed()) {
      printf("crashed at t=%.2f (expected on a slope map)\n", t);
      break;
    }
    const RigidBody& b = glider.Body();
    if (!is_finite(b.pos) || !is_finite(b.vel) || !is_finite(b.angVel)) {
      printf("NaN at t=%.3f\n", t);
      ok = false;
      break;
    }
    minZ = fminf(minZ, b.pos.z);
    maxSpeed = fmaxf(maxSpeed, b.vel.Length());
    minSpeed = fminf(minSpeed, b.vel.Length());
    if (step % 400 == 0) {
      printf("t=%5.2f pos=(%7.2f %7.2f %7.2f) speed=%5.2f vel=(%5.2f %5.2f %5.2f) angVel=%5.2f\n",
             t, b.pos.x, b.pos.y, b.pos.z, b.vel.Length(), b.vel.x, b.vel.y, b.vel.z,
             b.angVel.Length());
    }
  }
  printf("flew %.2f s, speed range %.2f..%.2f m/s, min altitude %.2f\n", flewSteps * dt, minSpeed,
         maxSpeed, minZ);
  if (flewSteps * dt < 5.0f || minSpeed < 2.0f || maxSpeed > 40.0f) ok = false;

  // Control response: elevator in both directions must move the pitch the opposite way.
  float pitchs[2];
  const float elev[2] = {0.6f, -0.6f};
  for (int k = 0; k != 2; ++k) {
    glider.Relaunch(launch, launchRot, 9.0f);
    for (int i = 0; i != 10; ++i) ch[i] = 0;
    ch[1] = elev[k];
    glider.SetControls(ch);
    for (int step = 0; step != 100; ++step) glider.Update(dt, world);
    pitchs[k] = asinf(ClampToRange(glider.Body().rot.RowX().z, -1.0f, 1.0f));
  }
  printf("elevator: +0.6 -> %.1f deg, -0.6 -> %.1f deg\n", pitchs[0] * 57.2958f,
         pitchs[1] * 57.2958f);
  if (!(fabsf(pitchs[0] - pitchs[1]) > 0.05f)) {
    printf("FAIL: elevator has no clear symmetric effect\n");
    ok = false;
  }

  // Crash promptness: dive straight at the windward slope. The wing-tip check
  // must fire before the glider sinks into the hill.
  {
    for (int i = 0; i != 10; ++i) ch[i] = 0;
    ch[1] = -0.15f;  // slight down elevator
    glider.SetControls(ch);
    const Vec3 start(site.x - 90.0f, site.y, terrain.Height(site.x - 90.0f, site.y) + 8.0f);
    const Mat3 intoHill = Mat3::AxisAngle(Vec3(0, 0, 1), 0.0f);  // uphill is +x
    glider.Relaunch(start, intoHill, 14.0f);
    float worst = 0.0f, crashPen = -1.0f, crashT = -1.0f;
    float cdt = 0.0f;
    for (int step = 0; step != 200 * 15; ++step) {
      glider.Update(dt, world);
      cdt += dt;
      const RigidBody& b = glider.Body();
      float pen = terrain.Height(b.pos.x, b.pos.y) - b.pos.z;
      const Vec3 span = b.rot.RowY();
      for (int k = -1; k <= 1; k += 2) {
        const Vec3 tip = b.pos + span * (k * 0.8f);
        pen = fmaxf(pen, terrain.Height(tip.x, tip.y) - tip.z);
      }
      worst = fmaxf(worst, pen);
      if (glider.Crashed()) {
        crashPen = pen;
        crashT = cdt;
        break;
      }
    }
    printf("dive at the slope: crash at t=%.2f s, penetration %.2f m at"
           " impact, worst %.2f m\n", crashT, crashPen, worst);
    if (crashT < 0.2f || crashT > 12.0f || worst > 0.6f) {
      printf("FAIL: crash detection is late or never fires\n");
      ok = false;
    }
  }

  printf(ok ? "OK: flight test passed\n" : "FAIL: flight test\n");
  return ok ? 0 : 1;
}
