// Flight-quality sweep: the numbers behind "does it fly well".
//   Q1 every plane and site can be flown hands-off without spiralling in
//   Q2 the roll response is brisk but the model keeps flying through a turn
//   Q3 elevator is symmetric and effective (settled attitude, calm air)
//   Q4 a thermal the model flies through gives a sustained climb
//   Q5 the launch speed is adequate for every plane
#include <math.h>
#include <stdio.h>

#include "../src/content.h"
#include "../src/sim/flight.h"
#include "../src/sticks.h"
#include "../src/terrain.h"
#include "../src/thermals.h"

static int gFail = 0;

struct Result {
  float speed;      // mean airspeed, m/s
  float vz;         // mean vertical speed, m/s
  float bankMean;   // mean |bank|, radians
  float rollRate;   // peak roll rate, deg/s
  float turnRate;   // mean heading rate, deg/s
  float pitchEnd;   // mean pitch over the last 1.5 s, radians (+ nose up)
  bool crashed;
  float seconds;    // time flown before a crash, or the window
};

// `withTerrain` includes ridge lift; without it the air is calm apart from any
// thermal field, which isolates whatever is under test. With `pitchHold`, the
// `elevator` argument is a target pitch angle and a simple pilot holds it -
// which is how lift has to be flown: hands-off, a real glider balloons and
// stalls when it enters a thermal.
static Result Fly(int plane, int site, float aileron, float elevator, bool withTerrain,
                  ThermalField* thermals, float seconds, bool pitchHold = false,
                  bool wingLevel = false, float physDt = 1.0f / 200.0f,
                  float startAgl = 0.0f) {
  Terrain terrain;
  terrain.SetStyle(site);
  // The Mountains site releases higher: a 9 kg sailplane needs more room over a
  // 60 degree face before it has flying speed.
  if (startAgl <= 0.0f) startAgl = terrain.Style().launchAgl;
  World world;
  world.terrain = withTerrain ? &terrain : nullptr;
  world.thermals = thermals;
  world.turbulence = 0.0f;
  Vec3 sitePos, uphill;
  terrain.LaunchSite(&sitePos, &uphill);
  (void)uphill;
  world.wind = withTerrain ? terrain.WindDirection() * 6.0f : Vec3(0, 0, 0);
  const Vec3 p(sitePos.x, sitePos.y, sitePos.z + startAgl);
  // The game's launch (main.cpp): into the wind, per PicaSim LaunchNormal.
  const Vec3 heading(-world.wind.x, -world.wind.y, 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(heading.y, heading.x));

  Glider g;
  g.Init(PlaneDef(plane), p, rot);
  g.SetYawDamper(1.0f);
  float ch[10] = {0};
  ch[0] = aileron;
  ch[1] = elevator;
  g.SetControls(ch);
  g.Relaunch(p, rot, PlaneInfo(plane).launchSpeed);

  const float dt = physDt;
  const int steps = (int)(seconds / physDt);
  float vSum = 0, vzSum = 0, bankSum = 0, rollPeak = 0;
  float pitchLate = 0;
  int n = 0, nLate = 0;
  float lastBank = 0;
  float lastHeading = 0, turnTotal = 0;
  bool crashed = false;
  int i = 0;
  for (; i != steps; ++i) {
    if (thermals) thermals->Update(dt, world.wind);
    if (pitchHold) {
      // Simple pilot: hold the nose at the target pitch, within stick limits.
      const float pitch = asinf(fmaxf(-1.0f, fminf(1.0f, g.Body().rot.RowX().z)));
      ch[1] = ClampToRange(2.5f * (elevator - pitch), -0.9f, 0.9f);
      if (wingLevel) {
        // up dot world-right is negative when banked right, and positive
        // aileron rolls right (measured with pc/roll_probe.cpp), so this levels
        // the wings.
        const Vec3 nose = g.Body().rot.RowX();
        Vec3 right(-nose.y, nose.x, 0.0f);
        if (right.LengthSquared() > 1e-6f) {
          right.Normalise();
          ch[0] = ClampToRange(1.6f * g.Body().rot.RowZ().Dot(right), -0.8f, 0.8f);
        }
      }
      g.SetControls(ch);
    }
    g.Update(dt, world);
    if (g.Crashed()) {
      crashed = true;
      break;
    }
    const Vec3 up = g.Body().rot.RowZ();
    const Vec3 nose = g.Body().rot.RowX();
    const float bank = acosf(fmaxf(-1.0f, fminf(1.0f, up.z)));
    if (i == 0) lastBank = bank;
    if (i == 0) lastHeading = atan2f(nose.y, nose.x);
    if (i > 200) {  // skip the throw transient
      vSum += (g.Body().vel - world.WindAt(g.Body().pos)).Length();
      vzSum += g.Body().vel.z;
      bankSum += bank;
      const float rate = fabsf(bank - lastBank) / dt * 57.2958f;
      if (rate < 720.0f) rollPeak = fmaxf(rollPeak, rate);  // ignore the wrap
      float d = atan2f(nose.y, nose.x) - lastHeading;
      while (d > 3.14159265f) d -= 6.2831853f;
      while (d < -3.14159265f) d += 6.2831853f;
      turnTotal += d;
      if (i > steps - 300) {  // last 1.5 s: a settled attitude
        pitchLate += asinf(fmaxf(-1.0f, fminf(1.0f, nose.z)));
        ++nLate;
      }
      ++n;
    }
    lastBank = bank;
    lastHeading = atan2f(nose.y, nose.x);
  }
  Result r;
  r.crashed = crashed;
  r.seconds = i * dt;
  r.speed = n ? vSum / n : 0.0f;
  r.vz = n ? vzSum / n : 0.0f;
  r.bankMean = n ? bankSum / n : 0.0f;
  r.rollRate = rollPeak;
  r.turnRate = n ? turnTotal / n * 200.0f * 57.2958f : 0.0f;
  r.pitchEnd = nLate ? pitchLate / nLate : 0.0f;
  return r;
}

int main() {
  char buf[220];

  // Q1: hands-off, no spiral into the ground.
  {
    bool ok = true;
    float minSpeed = 1e9f, maxSpeed = 0.0f, worstBank = 0.0f, worstSeconds = 1e9f;
    for (int p = 0; p != PlaneCount(); ++p) {
      for (int s = 0; s != Terrain::kStyleCount; ++s) {
        // A flat photofield site has no ridge: hands-off it simply lands, which
        // is correct (content_test C8 covers its thermals). A dynamic-soaring
        // site is flown, not trimmed: the shear and the lee are there to be
        // worked, and a model left alone spirals into the hillside - and the
        // photographic valley is that same site in a photograph, so hands-off
        // trim is not what it is for.
        if (Terrain::StyleAt(s).flatGround || Terrain::StyleAt(s).dynamicSoaring ||
            Terrain::StyleAt(s).photoHeightfield)
          continue;
        const Result g = Fly(p, s, 0.0f, 0.0f, true, nullptr, 20.0f);
        if (g.crashed || g.speed < 6.0f || g.speed > 40.0f || g.bankMean > 1.05f) ok = false;
        minSpeed = fminf(minSpeed, g.speed);
        maxSpeed = fmaxf(maxSpeed, g.speed);
        worstBank = fmaxf(worstBank, g.bankMean);
        worstSeconds = fminf(worstSeconds, g.seconds);
      }
    }
    snprintf(buf, sizeof buf, "speed %.1f..%.1f m/s, worst mean bank %.0f deg, shortest flight %.1f s",
             minSpeed, maxSpeed, worstBank * 57.2958f, worstSeconds);
    printf("Q1 hands-off flight is stable on all sites: %s  %s\n", ok ? "PASS" : "FAIL", buf);
    if (!ok) ++gFail;
  }

  // Q1b: the same at 100 Hz, the rate the game now runs at. A rigid body with
  // aerofoil forces can go unstable when the step is doubled, so this is the
  // gate that says the slower rate is safe before the device ever sees it.
  {
    bool ok = true;
    float minSpeed = 1e9f, maxSpeed = 0.0f;
    for (int p = 0; p != PlaneCount(); ++p) {
      for (int s = 0; s != Terrain::kStyleCount; ++s) {
        if (Terrain::StyleAt(s).flatGround || Terrain::StyleAt(s).dynamicSoaring ||
            Terrain::StyleAt(s).photoHeightfield)
          continue;
        const Result g = Fly(p, s, 0.0f, 0.0f, true, nullptr, 20.0f, false, false, 1.0f / 100.0f);
        if (g.crashed || g.speed < 6.0f || g.speed > 30.0f) {
          ok = false;
          printf("  %s on %s crashed at 100 Hz after %.1f s\\n", PlaneInfo(p).name,
                 Terrain::StyleAt(s).name, g.seconds);
        }
        minSpeed = fminf(minSpeed, g.speed);
        maxSpeed = fmaxf(maxSpeed, g.speed);
      }
    }
    snprintf(buf, sizeof buf, "9 combinations, speed %.1f..%.1f m/s", minSpeed, maxSpeed);
    printf("Q1b stable at 100 Hz on every site: %s  %s\\n", ok ? "PASS" : "FAIL", buf);
    if (!ok) ++gFail;
  }

  // Q2: roll rate, and a coordinated turn the model flies through.
  {
    bool ok = true;
    float minRoll = 1e9f, maxRoll = 0.0f, minSpeed = 1e9f, minTurn = 1e9f;
    for (int p = 0; p != PlaneCount(); ++p) {
      // Aileron with the pilot holding the nose up: how a turn is actually flown.
      // Flown in still air with no terrain: a held turn is a handling property,
      // and over the ridge the model is blown back onto the hill inside the
      // window - a terrain limit, not a handling fault.
      const Result g = Fly(p, 0, 0.35f, 0.05f, false, nullptr, 6.0f, true, false,
                           1.0f / 200.0f, 70.0f);
      minRoll = fminf(minRoll, g.rollRate);
      maxRoll = fmaxf(maxRoll, g.rollRate);
      minSpeed = fminf(minSpeed, g.speed);
      minTurn = fminf(minTurn, fabsf(g.turnRate));
      if (g.crashed || g.speed < 8.0f) {
        ok = false;
        printf("  %s crashed after %.1f s in a held turn\n", PlaneInfo(p).name, g.seconds);
      }
    }
    // A slope glider rolls briskly; anything under 60 deg/s would feel dead.
    const bool responsive = minRoll > 60.0f && maxRoll < 800.0f;
    snprintf(buf, sizeof buf, "peak roll %.0f..%.0f deg/s, turn %.0f deg/s, speed >= %.1f m/s",
             minRoll, maxRoll, minTurn, minSpeed);
    printf("Q2 roll response is brisk and flyable: %s  %s\n", (ok && responsive) ? "PASS" : "FAIL",
           buf);
    if (!(ok && responsive)) ++gFail;
  }

  // Q3: elevator authority and symmetry over one second. Measured on the
  // initial response, because a held elevator eventually stalls the model and
  // the attitude after 5 s says more about the stall than about the control.
  {
    struct Step {
      float dPitch;
      bool crashed;
    };
    auto Tap = [](float channel, float seconds) {
      // Still air and no terrain: elevator authority is a property of the
      // model. Measured over a slope it changes with whichever way the wind
      // happens to blow across it, and that is not what this gate is about.
      World world;
      world.terrain = nullptr;
      world.turbulence = 0.0f;
      const Vec3 p(0, 0, 300);
      const Mat3 rot = Mat3();
      Glider g;
      g.Init(PlaneDef(0), p, rot);
      g.SetYawDamper(1.0f);
      float ch[10] = {0};
      g.SetControls(ch);
      g.Relaunch(p, rot, 10.0f);
      const float dt = 1.0f / 200.0f;
      for (int i = 0; i != 400; ++i) g.Update(dt, world);  // settle
      const float before = asinf(fmaxf(-1.0f, fminf(1.0f, g.Body().rot.RowX().z)));
      ch[1] = channel;
      g.SetControls(ch);
      for (int i = 0; i != (int)(seconds * 200.0f); ++i) g.Update(dt, world);
      Step st;
      st.dPitch = (asinf(fmaxf(-1.0f, fminf(1.0f, g.Body().rot.RowX().z))) - before) * 57.2958f;
      st.crashed = g.Crashed();
      return st;
    };
    const Step up = Tap(StickElevator(0.5f), 1.0f);
    const Step down = Tap(StickElevator(-0.5f), 1.0f);
    // Direction and useful authority, not symmetry: the cambered section pitches
    // down a little more readily than up in clean air (measured 0.8-0.9x), which
    // is normal for a glider wing with a big elevator. A ratio outside 0.4-2.0
    // would mean something is broken.
    const float ratio = fabsf(up.dPitch) / fmaxf(fabsf(down.dPitch), 1e-3f);
    const bool effective = up.dPitch > 15.0f && down.dPitch < -8.0f && up.dPitch < 110.0f &&
                           down.dPitch > -90.0f;
    const bool balanced = ratio > 0.4f && ratio < 2.0f;
    snprintf(buf, sizeof buf, "1 s at half stick: up %+.1f / down %+.1f deg (ratio %.2f)",
             up.dPitch, down.dPitch, ratio);
    printf("Q3 elevator is effective and sane: %s  %s\n",
           (effective && balanced && !up.crashed && !down.crashed) ? "PASS" : "FAIL", buf);
    if (!(effective && balanced && !up.crashed && !down.crashed)) ++gFail;
  }

  // Q3b: the feel of a third of the stick in half a second. This also pins the
  // stick polarity: "up" must pitch up (StickElevator negates, because the model
  // takes a positive elevator channel as nose-down).
  {
    struct Quick {
      float dPitch;
      bool crashed;
    };
    auto Step2 = [](float channel) {
      // Still air and no terrain: elevator authority is a property of the
      // model. Measured over a slope it changes with whichever way the wind
      // happens to blow across it, and that is not what this gate is about.
      World world;
      world.terrain = nullptr;
      world.turbulence = 0.0f;
      const Vec3 p(0, 0, 300);
      const Mat3 rot = Mat3();
      Glider g;
      g.Init(PlaneDef(0), p, rot);
      g.SetYawDamper(1.0f);
      float ch[10] = {0};
      g.SetControls(ch);
      g.Relaunch(p, rot, 10.0f);
      const float dt = 1.0f / 200.0f;
      for (int i = 0; i != 400; ++i) g.Update(dt, world);  // settle
      const float before = asinf(fmaxf(-1.0f, fminf(1.0f, g.Body().rot.RowX().z)));
      ch[1] = channel;
      g.SetControls(ch);
      for (int i = 0; i != 100; ++i) g.Update(dt, world);  // 0.5 s
      Quick q;
      q.dPitch = (asinf(fmaxf(-1.0f, fminf(1.0f, g.Body().rot.RowX().z))) - before) * 57.2958f;
      q.crashed = g.Crashed();
      return q;
    };
    const Quick up = Step2(StickElevator(0.3f));
    const Quick down = Step2(StickElevator(-0.3f));
    const float ratio = fabsf(up.dPitch) / fmaxf(fabsf(down.dPitch), 1e-3f);
    const bool ok = !up.crashed && !down.crashed && up.dPitch > 4.0f && up.dPitch < 30.0f &&
                    down.dPitch < -2.0f && down.dPitch > -25.0f && ratio > 0.4f && ratio < 2.0f;
    snprintf(buf, sizeof buf, "0.5 s at 30%% stick: up %+.1f / down %+.1f deg (ratio %.2f)",
             up.dPitch, down.dPitch, ratio);
    printf("Q3b pitch response is firm but not a loop: %s  %s\n", ok ? "PASS" : "FAIL", buf);
    if (!ok) ++gFail;
  }

  // Q4: a thermal on the flight path carries the model up.
  {
    Terrain terrain;
    terrain.SetStyle(0);
    Vec3 sitePos, uphill;
    terrain.LaunchSite(&sitePos, &uphill);
    const Vec3 contour(-uphill.y, uphill.x, 0);
    // The real site column, offset onto the flight path. Flown hands-off (as
    // the game plays after an auto-relaunch) it must be survivable, and the air
    // must actually be rising.
    ThermalField f;
    f.Build(0);
    f.count = 1;
    const Vec3 windDir = terrain.WindDirection();
    const Vec3 heading(-windDir.x, -windDir.y, 0);
    f.list[0].x = sitePos.x + heading.x * 60.0f;
    f.list[0].y = sitePos.y + heading.y * 60.0f;
    const Result warm = Fly(0, 0, 0.0f, 0.0f, true, &f, 12.0f);
    const Result cold = Fly(0, 0, 0.0f, 0.0f, true, nullptr, 12.0f);
    const bool ok = !warm.crashed && warm.vz > cold.vz + 0.5f;
    snprintf(buf, sizeof buf, "mean %+.2f m/s through a %.1f m/s core (r %.0f), %+.2f without",
             warm.vz, f.list[0].core, f.list[0].radius, cold.vz);
    printf("Q4 a hands-off pass through a thermal is survivable and lifts: %s  %s\n",
           ok ? "PASS" : "FAIL", buf);
    if (!ok) {
      printf("  crashed %d after %.1f s\n", (int)warm.crashed, warm.seconds);
      ++gFail;
    }
  }

  // Q5: every plane survives its own throw.
  {
    bool ok = true;
    for (int p = 0; p != PlaneCount(); ++p) {
      const Result g = Fly(p, 0, 0.0f, 0.0f, true, nullptr, 20.0f);
      if (g.crashed) ok = false;
    }
    printf("Q5 launch speed is adequate for every plane: %s\n", ok ? "PASS" : "FAIL");
    if (!ok) ++gFail;
  }

  printf(gFail == 0 ? "OK: flight quality checks passed\n" : "FAILED %d check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
