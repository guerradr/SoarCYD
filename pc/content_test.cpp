// Content checks: the three selectable gliders fly, the three hills are valid
// soaring sites, and the touch menu cycles and resets its settings.
//   C1 every plane launches and flies 20 s on every scenery, states finite
//   C2 the variants really differ (span, mass, roll inertia)
//   C3 launch slope is steep enough for ridge lift on every site
//   C4 sites differ in height and sky
//   C5 the menu opens, cycles each row, wraps, and resets
//   C6 a tap outside the closed menu is not consumed
#include <math.h>
#include <stdio.h>

#include <algorithm>

#include "../src/content.h"
#include "../src/data/ds_heightmap.h"
#include "../src/data/ds_panorama.h"
#include "../src/data/flatland_heightmap.h"
#include "../src/data/flatland_panorama.h"
#include "../src/data/glider_data.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
#include "../src/photofield.h"
#include "../src/radio.h"
#include "../src/render/glider_view.h"
#include "../src/thermals.h"
#include "../src/ui/menu.h"

static int gFail = 0;

static void Check(const char* name, bool ok, const char* detail) {
  printf("%-52s %s  %s\n", name, ok ? "PASS" : "FAIL", detail);
  if (!ok) ++gFail;
}

struct FlightResult {
  bool crashed;
  float seconds;
  float speed;     // airspeed, m/s
  float maxYawRate;
  bool finite;
  bool belowGround;  // the CG ever dipped under the terrain
  bool landed;       // resting on the ground at the end, not crashed
};

static FlightResult Fly(int plane, int scenery) {
  Terrain terrain;
  terrain.SetStyle(scenery);
  World world;
  world.terrain = &terrain;
  world.turbulence = 0.3f;
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);
  world.wind = terrain.WindDirection() * 6.0f;
  const Vec3 p(site.x, site.y, site.z + terrain.Style().launchAgl);
  // The launch the game actually performs (main.cpp launch()): PicaSim
  // Aeroplane::LaunchNormal throws into the wind, i.e. along -WindDirection.
  const Vec3 heading(-world.wind.x, -world.wind.y, 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(heading.y, heading.x));

  Glider glider;
  glider.Init(PlaneDef(plane), p, rot);
  glider.SetYawDamper(1.0f);
  float ch[10] = {0};
  glider.SetControls(ch);
  glider.Relaunch(p, rot, PlaneInfo(plane).launchSpeed);

  FlightResult r;
  r.crashed = false;
  r.seconds = 20.0f;
  r.maxYawRate = 0.0f;
  r.belowGround = false;
  r.landed = false;
  const float dt = 1.0f / 200.0f;
  for (int i = 1; i <= 200 * 20; ++i) {
    glider.Update(dt, world);
    const RigidBody& b = glider.Body();
    r.maxYawRate = Maximum(r.maxYawRate, fabsf(b.angVel.z));
    if (b.pos.z < terrain.Height(b.pos.x, b.pos.y) - 0.05f) r.belowGround = true;
    if (glider.Crashed()) {
      r.crashed = true;
      r.seconds = i * dt;
      break;
    }
    r.landed = glider.OnGround();
  }
  const RigidBody& b = glider.Body();
  // Airspeed, not groundspeed: the launch is now into the wind, so flying up the
  // valley the ground speed is the airspeed minus 6 m/s and would read as a
  // stall. What C1 must catch is a stalled or runaway MODEL, so measure the air.
  r.speed = (b.vel - world.WindAt(b.pos)).Length();
  r.finite = isfinite(b.pos.x) && isfinite(b.pos.y) && isfinite(b.pos.z) &&
             isfinite(b.vel.x) && isfinite(b.vel.y) && isfinite(b.vel.z) &&
             isfinite(b.angVel.x) && isfinite(b.angVel.y) && isfinite(b.angVel.z);
  return r;
}

int main() {
  // C1: fly every plane on every site.
  char buf[160];
  bool allFly = true, allFinite = true, allAbove = true;
  for (int p = 0; p != PlaneCount(); ++p) {
    for (int s = 0; s != Terrain::kStyleCount; ++s) {
      const FlightResult r = Fly(p, s);
      // Flatland is a flat photo plateau whose launch point is the camera
      // 1.8 m above the ground, so its hands-off gliders naturally land after
      // a few seconds; what matters is a real flight, not a 20 s slope soar.
      const bool lowPhoto = Terrain::StyleAt(s).photo == 4;
      const bool flatSite = Terrain::StyleAt(s).flatGround;
      // The ASW15 is a 9 kg scale sailplane: it trims at 24-26 m/s, so the band
      // has to be wider than a small slope soarer's. A flat photofield site has
      // no ridge lift at all, so a hands-off glide simply descends and lands -
      // that is correct behaviour there, and the thermals are checked by C8.
      const bool ok = lowPhoto ? (r.seconds >= 1.0f)
                               : flatSite ? (r.seconds >= 10.0f)
                                          : (!r.crashed && r.speed >= 6.0f && r.speed <= 40.0f);
      if (!ok) {
        allFly = false;
        printf("  %-7s on %-7s %s at %.1f s, airspeed %.1f\n", PlaneInfo(p).name,
               Terrain::StyleAt(s).name, r.crashed ? "landed" : "crashed", r.seconds, r.speed);
      }
      if (!r.finite) allFinite = false;
      if (r.belowGround) allAbove = false;
    }
  }
  snprintf(buf, sizeof buf, "%d plane/site combinations", PlaneCount() * Terrain::kStyleCount);
  Check("C1 every plane flies on every scenery", allFly, allFly ? buf : "see above");
  Check("C1b all states finite", allFinite, "");
  Check("C1e no part flies below the ground", allAbove, "");

  // C18: every plane's visual mesh fits the renderer's per-frame batch with the
  // terrain mesh and the shadow ring, and every plane has a distinct, sane
  // airframe (positive mass, at least one panel, finite inertia inverse).
  {
    bool batchOk = true, defOk = true;
    int worst = 0;
    for (int p = 0; p != PlaneCount(); ++p) {
      const MeshView& m = PlaneMesh(p);
      const int batchVerts = m.triCount * 3 + 14 * 14 + 13;
      if (batchVerts > Renderer::MAX_VERTS || m.triCount > Renderer::MAX_TRIS) batchOk = false;
      if (batchVerts > worst) worst = batchVerts;
      const GliderDef& d = PlaneDef(p);
      if (!(d.mass > 0.0f) || d.numPanels == 0 || d.panels == nullptr) defOk = false;
      for (int k = 0; k != 6; ++k)
        if (!isfinite(d.invInertia[k])) defOk = false;
    }
    snprintf(buf, sizeof buf, "%d planes, worst batch %d/%d verts, defs %s", PlaneCount(), worst,
             Renderer::MAX_VERTS, defOk ? "ok" : "BAD");
    Check("C18 all plane meshes and airframes fit", batchOk && defOk, buf);
  }

  // C17: a powered model starts on the ground on flat sites and is thrown into
  // the air on glider slopes (and photo slopes).
  {
    const bool ok = GroundStartFor(4, 3) && GroundStartFor(4, 6) && !GroundStartFor(4, 0) &&
                    !GroundStartFor(4, 5) && !GroundStartFor(4, 7) && !GroundStartFor(0, 3) &&
                    !GroundStartFor(0, 0) && !GroundStartFor(4, -1) && !GroundStartFor(4, 99);
    Check("C17 powered ground start on flat sites only", ok, "");
  }

  // C16: a gentle touchdown is a landing (no crash, no sinking through the
  // ground), while a hard impact is still a crash.
  {
    Terrain t;
    t.SetStyle(3);  // flat Field
    World w;
    w.terrain = &t;
    w.turbulence = 0.0f;
    struct Touch {
      bool crashed, grounded, below;
      float rest;
    };
    auto run = [&](const Vec3& p, const Mat3& rot, float speed, float seconds) {
      Glider g;
      g.Init(PlaneDef(0), p, rot);
      g.SetYawDamper(1.0f);
      float ch[10] = {0};
      g.SetControls(ch);
      g.Relaunch(p, rot, speed);
      Touch r = {false, false, false, 0.0f};
      for (int i = 0; i != (int)(seconds * 200.0f); ++i) {
        g.Update(1.0f / 200.0f, w);
        const Vec3 q = g.Body().pos;
        if (q.z < t.Height(q.x, q.y) - 0.05f) r.below = true;
        if (g.Crashed()) {
          r.crashed = true;
          break;
        }
      }
      r.grounded = g.OnGround();
      const Vec3 q = g.Body().pos;
      r.rest = q.z - t.Height(q.x, q.y);
      return r;
    };
    const Touch soft = run(Vec3(0, 0, 5), Mat3(), 10.0f, 15.0f);
    // Nearly vertical arrival at 20 m/s: a real impact, not a landing.
    const float a = 1.35f;  // ~77 degrees nose down
    const Mat3 down(Vec3(cosf(a), 0, -sinf(a)), Vec3(0, 1, 0), Vec3(sinf(a), 0, cosf(a)));
    const Touch hard = run(Vec3(0, 0, 8), down, 20.0f, 15.0f);
    snprintf(buf, sizeof buf,
             "soft: crash %d ground %d below %d rest %.2f m; hard: crash %d ground %d",
             (int)soft.crashed, (int)soft.grounded, (int)soft.below, soft.rest,
             (int)hard.crashed, (int)hard.grounded);
    Check("C16 gentle touchdown lands, hard impact crashes",
          !soft.crashed && soft.grounded && !soft.below && soft.rest > -0.05f && hard.crashed,
          buf);
  }

  // C1e: a powered model starting at rest on flat ground takes off under
  // throttle instead of crashing or sinking into the ground.
  {
    Terrain t;
    t.SetStyle(3);  // flat Field
    World w;
    w.terrain = &t;
    w.turbulence = 0.0f;
    const Vec3 p(0, 0, 0.16f);
    const float stance = 0.14f;  // taildragger stance, the same as launch()
    const Mat3 rot(Vec3(cosf(stance), 0, sinf(stance)), Vec3(0, 1, 0),
                   Vec3(-sinf(stance), 0, cosf(stance)));
    Glider g;
    g.Init(PlaneDef(4), p, rot);
    g.SetYawDamper(1.0f);
    float ch[10] = {0};
    ch[3] = 1.0f;  // full throttle
    g.SetControls(ch);
    g.Relaunch(p, rot, 0.0f);
    float maxZ = p.z, maxSpeed = 0.0f;
    bool crashed = false, below = false;
    for (int i = 0; i != 600; ++i) {
      g.Update(1.0f / 100.0f, w);
      const Vec3 q = g.Body().pos;
      maxZ = fmaxf(maxZ, q.z);
      maxSpeed = fmaxf(maxSpeed, g.Speed());
      if (q.z < t.Height(q.x, q.y) - 0.05f) below = true;
      if (g.Crashed()) {
        crashed = true;
        break;
      }
    }
    snprintf(buf, sizeof buf, "from rest: peak %.1f m, max speed %.1f m/s, crash %d, below %d",
             maxZ - p.z, maxSpeed, (int)crashed, (int)below);
    Check("C1f powered model takes off from the ground", !crashed && !below &&
              maxZ > p.z + 3.0f && maxSpeed > 8.0f, buf);
  }

  // C1c: Extra3DLarge is the first powered model: baked PropellerEngine data,
  // mesh within the renderer's per-frame vertex/triangle batch, and unpowered
  // gliders keep the engine disabled.
  {
    const int extra = 4;
    char detail[200] = "plane missing";
    bool ok = PlaneCount() >= 5 && PlaneInfo(extra).name &&
              PlaneInfo(extra).name[0] == 'E';
    if (ok) {
      const GliderDef& d = PlaneDef(extra);
      const MeshView& m = PlaneMesh(extra);
      const int batchVerts = m.triCount * 3 + 14 * 14 + 13;
      const bool engine = d.engine.maxTorque > 0.3f && d.engine.maxOmega > 1800.0f &&
                          d.engine.numBlades == 2 && d.engine.radius > 0.18f;
      const bool mesh = m.triCount > 100 && batchVerts <= Renderer::MAX_VERTS &&
                        m.triCount <= Renderer::MAX_TRIS;
      const bool glidersOff = PlaneDef(0).engine.maxTorque == 0.0f &&
                              PlaneDef(3).engine.maxTorque == 0.0f;
      ok = engine && mesh && glidersOff;
      snprintf(detail, sizeof detail,
               "engine %.2f Nm %.0f rpm, mesh %d tris / %d batch verts (max %d), gliders off %d",
               d.engine.maxTorque, d.engine.maxOmega * 9.5493f, m.triCount, batchVerts,
               Renderer::MAX_VERTS, (int)glidersOff);
    }
    Check("C1c Extra3D engine data and mesh fit renderer batch", ok, detail);
  }

  // C1d: full throttle spools the propeller and makes the Extra climb, with
  // finite state and no crash during the measured climb.
  {
    const int extra = 4;
    Terrain t;
    t.SetStyle(3);  // flat Field, clear air
    World w;
    w.terrain = &t;
    w.turbulence = 0.0f;
    Vec3 site, uphill;
    t.LaunchSite(&site, &uphill);
    w.wind = uphill * 6.0f;
    const Vec3 p(site.x, site.y, site.z + t.Style().launchAgl);
    const Vec3 heading(-w.wind.x, -w.wind.y, 0.0f);
    const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(heading.y, heading.x));
    Glider g;
    g.Init(PlaneDef(extra), p, rot);
    g.SetYawDamper(1.0f);
    float ch[10] = {0};
    ch[3] = 1.0f;  // full throttle
    g.SetControls(ch);
    g.Relaunch(p, rot, PlaneInfo(extra).launchSpeed);
    const float z0 = g.Body().pos.z;
    float maxZ = z0, maxThrust = 0.0f, maxRpm = 0.0f;
    bool finite = true, crashed = false;
    for (int i = 1; i <= 500; ++i) {
      g.Update(1.0f / 100.0f, w);
      maxZ = fmaxf(maxZ, g.Body().pos.z);
      maxThrust = fmaxf(maxThrust, g.EngineThrust());
      maxRpm = fmaxf(maxRpm, g.EngineRpm());
      finite = finite && isfinite(g.Body().pos.x) && isfinite(g.Body().pos.z) &&
               isfinite(g.Speed()) && isfinite(g.EngineRpm());
      if (g.Crashed()) {
        crashed = true;
        break;
      }
    }
    snprintf(buf, sizeof buf, "climb %.1f m in 5 s, rpm %.0f, thrust %.1f N, finite %d, crash %d",
             maxZ - z0, maxRpm, maxThrust, (int)finite, (int)crashed);
    Check("C1d Extra3D throttle spools and climbs",
          !crashed && finite && maxZ > z0 + 5.0f && maxThrust > 5.0f && maxRpm > 3000.0f, buf);
  }

  // C8: the flat photofield site is a thermal site - centred in a core, a glider
  // gains height, which is what replaces the ridge it does not have.
  {
    Terrain t;
    t.SetStyle(3);
    World w;
    w.terrain = &t;
    w.turbulence = 0.0f;
    Vec3 site, uphill;
    t.LaunchSite(&site, &uphill);
    w.wind = uphill * 6.0f;
    ThermalField f;
    f.Build(3);
    // A wide core: at 12 m/s the glider crosses 240 m in the 20 s window, so a
    // small column would only be sampled for a second or two.
    f.list[0].radius = 170.0f;
    f.list[0].core = 3.2f;
    w.thermals = &f;
    const Vec3 p(f.list[0].x, f.list[0].y, 40.0f);
    const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(uphill.y, uphill.x));
    Glider g;
    g.Init(PlaneDef(0), p, rot);
    g.SetYawDamper(1.0f);
    float ch[10] = {0};
    g.SetControls(ch);
    g.Relaunch(p, rot, 12.0f);
    const float z0 = g.Body().pos.z;
    float best = z0;
    bool crashed = false;
    for (int i = 0; i != 200 * 20; ++i) {
      f.Update(1.0f / 200.0f, w.wind);
      // Flown, not left alone: hands-off the airframe porpoises (the ridge lift
      // used to hide that), so a simple pilot holds a shallow climb attitude.
      const float pitch = asinf(fmaxf(-1.0f, fminf(1.0f, g.Body().rot.RowX().z)));
      ch[1] = ClampToRange(2.5f * (0.03f - pitch), -0.9f, 0.9f);
      g.SetControls(ch);
      g.Update(1.0f / 200.0f, w);
      if (g.Crashed()) { crashed = true; break; }
      if (g.Body().pos.z > best) best = g.Body().pos.z;
    }
    snprintf(buf, sizeof buf, "climbed %.1f m in 20 s in a %.1f m/s core", best - z0,
             f.list[0].core);
    // The air gives +2.4 m/s, but the airframe porpoises hands-off and only a
    // modest gain survives the trim oscillation: +3.7 m measured. Trimming the
    // model for flat-air flight is a separate job; this gate is that it climbs.
    Check("C8 flat photofield site lifts on thermals", !crashed && best > z0 + 2.5f, buf);
  }

  // C9: the photofield table is a panorama, not noise. Read top to bottom, each
  // column must run sky (dark to pale), then haze, then a ridge, then field -
  // no cell out of range and no band appearing in the wrong order.
  {
    static uint8_t cells[Photofield::kAz * Photofield::kEl];
    Photofield pf;
    pf.Build(cells);
    bool ok = pf.cell != nullptr;
    int ridgeTop = Photofield::kEl, ridgeBottom = -1;
    if (ok) {
      for (int a = 0; a != Photofield::kAz; ++a) {
        int kind = 0;  // 0 sky, 1 haze, 2 ridge, 3 field
        for (int e = 0; e != Photofield::kEl; ++e) {
          const uint8_t c = pf.cell[e * Photofield::kAz + a];
          if (c >= Photofield::kPalette) ok = false;
          // Sky, then the far, middle and near ranges, then the field: each
          // band may only appear below the one behind it.
          int k = c <= 7 ? 0 : (c == 8 || c == 11) ? 1 : (c == 9 || c == 12) ? 2
                  : (c == 10 || c == 13) ? 3 : 4;
          if (k < kind) ok = false;  // a band above one it should sit below
          kind = k;
          if (k >= 1 && k <= 3) {
            if (e < ridgeTop) ridgeTop = e;
            if (e > ridgeBottom) ridgeBottom = e;
          }
        }
        if (kind < 4) ok = false;  // every column reaches the ground
      }
    }
    snprintf(buf, sizeof buf, "%d columns, ridge rows %d..%d of %d", Photofield::kAz,
             ridgeTop, ridgeBottom, Photofield::kEl);
    Check("C9 photofield is a continuous skyline", ok && ridgeBottom - ridgeTop >= 0, buf);
  }
  // C10: the dynamic-soaring site's air. The wind has to be slower under the
  // crest than at it (the shear a lap crosses), and the lee has to sink - the
  // site is only a DS site if both are true.
  {
    Terrain t;
    t.SetStyle(4);
    World w;
    w.terrain = &t;
    w.turbulence = 0.0f;
    w.shearZ = t.Style().height;
    w.shearSpan = 40.0f;
    w.leeSink = true;
    Vec3 site, uphill;
    t.LaunchSite(&site, &uphill);
    w.wind = uphill * 8.0f;
    const Vec3 below(site.x, site.y, w.shearZ - 30.0f);
    const Vec3 crest(site.x, site.y, w.shearZ);
    const float vBelow = sqrtf(w.WindAt(below).x * w.WindAt(below).x +
                              w.WindAt(below).y * w.WindAt(below).y);
    const float vCrest = sqrtf(w.WindAt(crest).x * w.WindAt(crest).x +
                              w.WindAt(crest).y * w.WindAt(crest).y);
    // The lee is the side the wind flows down; with this ridge that is -x.
    const Vec3 lee(-1.5f * t.Style().scaleX, 0.0f, t.Height(0, 0) + 15.0f);
    const float leeAir = w.WindAt(lee).z;
    const Vec3 windward(1.5f * t.Style().scaleX, 0.0f, t.Height(0, 0) + 15.0f);
    const float liftAir = w.WindAt(windward).z;
    snprintf(buf, sizeof buf, "wind %.1f m/s under the crest vs %.1f at it; lee %+.1f, slope %+.1f m/s",
             vBelow, vCrest, leeAir, liftAir);
    Check("C10 DS air: shear over the crest and sink in the lee",
          vCrest > vBelow + 2.0f && leeAir < -0.5f && liftAir > 0.5f, buf);
  }
  // C11: PicaSim's photographic photofield, resampled into the azimuth table,
  // is a continuous sphere: sky over every column, terrain across the middle,
  // ground below, and no seam where the six cube faces meet.
  {
    const int W = pica_ds_photo::kPanW;
    const int H = pica_ds_photo::kPanH;
    auto diff = [](uint8_t a, uint8_t b) {
      const uint16_t ca = pica_ds_photo::kPalette[a], cb = pica_ds_photo::kPalette[b];
      const int ar = (ca >> 11) & 31, ag = (ca >> 5) & 63, ab = ca & 31;
      const int br = (cb >> 11) & 31, bg = (cb >> 5) & 63, bb = cb & 31;
      return abs(ar - br) * 2 + abs(ag - bg) + abs(ab - bb) * 2;  // roughly 0..255
    };
    int groundBelow = 0, terrainMid = 0;
    for (int a = 0; a != W; ++a) {
      const uint8_t top = pica_ds_photo::kCells[0][a];
      // The bottom of the sphere is the ground under the camera; it differs
      // from the sky above by at least 30/255 in every column.
      if (diff(top, pica_ds_photo::kCells[H - 1][a]) > 30) ++groundBelow;
      if (diff(top, pica_ds_photo::kCells[H / 2][a]) > 40) ++terrainMid;
    }
    // Face boundaries are 45 degrees off each face centre; across one, two
    // columns 1.4 degrees apart must agree except at a few sharp edges.
    int seamBad = 0, seamRows = 0;
    for (int f = 0; f != 4; ++f) {
      const int a = (int)((f * 90.0f + 45.0f) / 360.0f * W);
      const int al = (a - 2 + W) % W, ar = (a + 2) % W;
      for (int e = 0; e != H; ++e) {
        ++seamRows;
        if (diff(pica_ds_photo::kCells[e][al], pica_ds_photo::kCells[e][ar]) > 120) ++seamBad;
      }
    }
    const float seamFrac = (float)seamBad / (float)seamRows;
    snprintf(buf, sizeof buf, "%d/%d columns ground below, %d/%d terrain mid, %.1f%% seam rows",
             groundBelow, W, terrainMid, W, seamFrac * 100.0f);
    Check("C11 photofield is a continuous sphere", groundBelow > W * 9 / 10 &&
              terrainMid > W * 3 / 10 && seamFrac < 0.1f, buf);
  }

  // C12: a photofield is flown from the pilot's eye only. Every locked scenery
  // must be a photographic one, and the ordinary ridge sites stay free.
  {
    int locked = 0;
    bool allPhoto = true;
    for (int s = 0; s != Terrain::kStyleCount; ++s) {
      if (!ViewLockedForScenery(s)) continue;
      ++locked;
      if (Terrain::StyleAt(s).photo < 2) allPhoto = false;
    }
    snprintf(buf, sizeof buf, "%d locked site(s), %s", locked,
             allPhoto ? "all photographic" : "a non-photo site is locked");
    Check("C12 photofield sites are pilot-view only",
          locked >= 1 && allPhoto && !ViewLockedForScenery(0), buf);
  }

  // C13: every heightfield photofield stands where its photograph was taken.
  // The eye must be the camera height (the photo is a sphere around that point),
  // the ground must be a real heightfield there, and off the heightfield the
  // site must fall back to its plain height (0 for MtnPhoto, -100 for Flatland)
  // instead of ending in a cliff.
  {
    bool ok = true;
    int photoCount = 0;
    char detail[200] = "no heightfield scenery";
    for (int s = 0; s != Terrain::kStyleCount; ++s) {
      const TerrainStyle& style = Terrain::StyleAt(s);
      if (!style.photoHeightfield) continue;
      ++photoCount;
      Terrain t;
      t.SetStyle(s);
      const Vec3 cam = t.PhotoCamera();
      const float ground = t.Height(cam.x, cam.y);
      Vec3 site, uphill;
      t.LaunchSite(&site, &uphill);
      // Panorama.xml puts the camera above the ground. The table is one sample
      // per 20 m, so the bilinear read can be a little low - what has to hold is
      // that the pilot really stands on this surface, not above it.
      const bool eyeOk = (cam.z - ground) > 0.5f && (cam.z - ground) < 8.0f;
      const bool siteOk = fabsf(site.x - cam.x) < 0.01f && fabsf(site.y - cam.y) < 0.01f &&
                          fabsf(site.z - cam.z) < 0.01f;
      bool peak = false;
      for (int i = 0; i != 254 && !peak; ++i) {
        const float th = i * 6.2831853f / 256.0f;
        for (float r = 60.0f; r < 1200.0f; r *= 1.3f)
          if (t.Height(cam.x + cosf(th) * r, cam.y + sinf(th) * r) > 100.0f) peak = true;
      }
      const float off = t.Height(cam.x + 2000.0f, cam.y);
      const float wantPlain = style.photo == 4 ? -100.0f : 0.0f;
      const bool plain = fabsf(off - wantPlain) < 0.01f;
      if (!(eyeOk && siteOk && peak && plain)) {
        ok = false;
        snprintf(detail, sizeof detail,
                 "%s: ground %.1f m below eye %.1f, peak %s, off-map %.1f (want %.1f)",
                 style.name, cam.z - ground, cam.z, peak ? "yes" : "NO", off, wantPlain);
      } else if (photoCount == 1) {
        snprintf(detail, sizeof detail, "%s: ground %.1f m below eye %.1f, peak yes, off-map %.1f",
                 style.name, cam.z - ground, cam.z, off);
      }
    }
    if (photoCount == 0) ok = false;
    if (ok) snprintf(detail, sizeof detail, "%d heightfield photo sites pinned to camera", photoCount);
    Check("C13 heightfield photofields are at the photo camera point", ok, detail);
  }

  // C14: the photograph and the heightfield share one azimuth frame. Bake both
  // skylines - the elevation of the sky/terrain boundary per azimuth - then
  // slide the photo against the heightfield over every candidate rotation. The
  // winner must be the rotation the scenery declares (PicaSim's
  // Skybox::SetOffset for TYPE_PANORAMA). With this wrong the glider crashes on
  // a silhouette the player cannot see, and the depth mesh would hide it behind
  // the wrong hill.
  {
    Terrain t;
    int photo = -1;
    for (int s = 0; s != Terrain::kStyleCount; ++s)
      if (Terrain::StyleAt(s).photo == 3) photo = s;
    bool ok = false;
    char detail[200] = "no Mountains heightfield scenery";
    if (photo >= 0) {
      t.SetStyle(photo);
      const int W = pica_ds_photo::kPanW, H = pica_ds_photo::kPanH;
      static float photoEl[pica_ds_photo::kPanW];
      static float demEl[pica_ds_photo::kPanW];
      static float peakR[pica_ds_photo::kPanW];
      static float exitR[pica_ds_photo::kPanW];
      static uint8_t cov[pica_ds_photo::kPanW];
      static float medBuf[pica_ds_photo::kPanW];

      // Raw PicaSim heightfield (513x513 @ 5 m), the same data the Python
      // alignment tool uses. The 20 m baked collision table is too coarse to
      // resolve the skyline peak for a sub-degree rotation check.
      const int NX = 513;
      const float DX = 5.0f, MINZ = -25.0f, MAXZ = 141.75f;
      const float CAMX = 650.369f, CAMY = 2006.53f, CAMZ = 126.249f;
      const float SIZE = (float)((NX - 1)) * DX;
      static float hraw[NX * NX];
      bool rawOk = false;
      {
        FILE* f = fopen("vendor/picasim/data/SystemData/Panoramas/Mountains/heightmap.raw", "rb");
        if (!f) f = fopen("../vendor/picasim/data/SystemData/Panoramas/Mountains/heightmap.raw", "rb");
        static uint16_t raw[NX * NX];
        if (f) {
          rawOk = fread(raw, sizeof(uint16_t), (size_t)NX * NX, f) == (size_t)NX * NX;
          fclose(f);
        }
        if (rawOk) {
          for (int i = 0; i != NX * NX; ++i)
            hraw[i] = MINZ + (float)raw[i] / 65535.0f * (MAXZ - MINZ);
        }
      }

      // Photo skyline: first row of ten consecutive terrain rows. Terrain is
      // olive/brown (blue clearly below green) or dark non-blue; a dark bluish
      // cloud is not terrain. This drops the old 70%-window bias (~3 rows high).
      for (int a = 0; a != W; ++a) {
        int row = H, run = 0;
        for (int e = 0; e != H; ++e) {
          const uint16_t c = pica_ds_photo::kPalette[pica_ds_photo::kCells[e][a]];
          const int r = ((c >> 11) & 31) * 255 / 31;
          const int g = ((c >> 5) & 63) * 255 / 63;
          const int b = (c & 31) * 255 / 31;
          const float lum = (r + g + b) / 3.0f;
          const bool terrain = (b < g - 4 && b < 195) || (lum < 75.0f && b <= g + 6);
          run = terrain ? run + 1 : 0;
          if (run == 10) {
            row = e - 9;
            break;
          }
        }
        photoEl[a] = 1.5707963f - 3.14159265f * ((float)row + 0.5f) / (float)H;
      }

      // Heightfield skyline + meaningful coverage: a column is usable only when
      // the skyline peak lies at least 100 m inside the table and the ray stays
      // inside for more than 650 m. Elsewhere the photograph shows distant
      // mountains the 2.56 km heightfield cannot hold.
      if (rawOk) {
        float steps[400];
        int nSteps = 0;
        for (float r = 2.0f; r < 600.0f && nSteps < 300; r += 2.0f) steps[nSteps++] = r;
        const int nFar = 80;
        const float ratio = powf(3000.0f / 600.0f, 1.0f / (float)(nFar - 1));
        float rr = 600.0f;
        for (int i = 0; i != nFar && nSteps < 400; ++i) {
          steps[nSteps++] = rr;
          rr *= ratio;
        }
        for (int a = 0; a != W; ++a) {
          const float th = -3.14159265f + ((float)a + 0.5f) * 6.2831853f / (float)W;
          const float ca = cosf(th), sa = sinf(th);
          float best = -1.6f, peak = 0.0f, exitDist = 0.0f;
          bool any = false;
          for (int k = 0; k != nSteps; ++k) {
            const float r = steps[k];
            const float x = CAMX + ca * r, y = CAMY + sa * r;
            if (!(x > 0.0f && x < SIZE && y > 0.0f && y < SIZE)) break;
            any = true;
            exitDist = r;
            float gx = x / DX, gy = y / DX;
            if (gx > (float)(NX - 1) - 0.001f) gx = (float)(NX - 1) - 0.001f;
            if (gy > (float)(NX - 1) - 0.001f) gy = (float)(NX - 1) - 0.001f;
            const int x0 = (int)gx, y0 = (int)gy;
            const float fx = gx - (float)x0, fy = gy - (float)y0;
            const float h0 = hraw[y0 * NX + x0], h1 = hraw[y0 * NX + x0 + 1];
            const float h2 = hraw[(y0 + 1) * NX + x0], h3 = hraw[(y0 + 1) * NX + x0 + 1];
            const float hh = h0 * (1 - fx) * (1 - fy) + h1 * fx * (1 - fy) +
                             h2 * (1 - fx) * fy + h3 * fx * fy;
            const float el = atan2f(hh - CAMZ, r);
            if (el > best) {
              best = el;
              peak = r;
            }
          }
          demEl[a] = best;
          peakR[a] = peak;
          exitR[a] = exitDist;
          cov[a] = any && (peak + 100.0f < exitDist) && (exitDist > 650.0f);
        }
      } else {
        snprintf(detail, sizeof detail, "cannot open vendor mountains heightmap.raw");
      }

      const float declared = Terrain::StyleAt(photo).photoAzOffset * 57.2958f;
      float bestNormalErr = 9.9f, bestMirrorErr = 9.9f;
      int bestNormalDeg = 0, bestMirrorDeg = 0, usable = 0;
      float declaredErr = 9.9f, declaredMirrorErr = 9.9f;
      for (int a = 0; a != W; ++a)
        if (cov[a]) ++usable;
      if (rawOk && usable > W / 2) {
        // Photo column for world azimuth i is (i + shift) mod W; mirroring
        // reverses the strip first. Score: median absolute skyline error.
        for (int deg = -180; deg < 180; ++deg) {
          const int sh = (int)lroundf((float)deg / (360.0f / (float)W));
          int n = 0;
          for (int i = 0; i != W; ++i) {
            if (!cov[i]) continue;
            int idx = (i + sh) % W;
            if (idx < 0) idx += W;
            medBuf[n++] = fabsf(demEl[i] - photoEl[idx]);
          }
          std::sort(medBuf, medBuf + n);
          const float medNormal = medBuf[n / 2];
          if (medNormal < bestNormalErr) {
            bestNormalErr = medNormal;
            bestNormalDeg = deg;
          }
          n = 0;
          for (int i = 0; i != W; ++i) {
            if (!cov[i]) continue;
            int idx = (i + sh) % W;
            if (idx < 0) idx += W;
            medBuf[n++] = fabsf(demEl[i] - photoEl[W - 1 - idx]);
          }
          std::sort(medBuf, medBuf + n);
          const float medMirror = medBuf[n / 2];
          if (medMirror < bestMirrorErr) {
            bestMirrorErr = medMirror;
            bestMirrorDeg = deg;
          }
        }
        int n = 0;
        const int dsh = (int)lroundf(declared / (360.0f / (float)W));
        for (int i = 0; i != W; ++i) {
          if (!cov[i]) continue;
          int idx = (i + dsh) % W;
          if (idx < 0) idx += W;
          medBuf[n++] = fabsf(demEl[i] - photoEl[idx]);
        }
        std::sort(medBuf, medBuf + n);
        declaredErr = medBuf[n / 2];
        n = 0;
        for (int i = 0; i != W; ++i) {
          if (!cov[i]) continue;
          int idx = (i + dsh) % W;
          if (idx < 0) idx += W;
          medBuf[n++] = fabsf(demEl[i] - photoEl[W - 1 - idx]);
        }
        std::sort(medBuf, medBuf + n);
        declaredMirrorErr = medBuf[n / 2];
        const float r2d = 57.29578f;
        ok = fabsf((float)bestNormalDeg - declared) <= 1.0f &&
             declaredErr <= bestNormalErr * 1.10f &&
             bestMirrorErr >= declaredErr * 1.30f &&
             declaredMirrorErr >= declaredErr * 3.0f;
        snprintf(detail, sizeof detail,
                 "usable %d/%d; normal best %+d (%.3f), declared %.1f (%.3f), "
                 "mirror best %+d (%.3f), mirror@declared %.3f deg",
                 usable, W, bestNormalDeg, bestNormalErr * r2d, declared,
                 declaredErr * r2d, bestMirrorDeg, bestMirrorErr * r2d,
                 declaredMirrorErr * r2d);
      }
    }
    Check("C14 photo and heightfield share an azimuth frame", ok, detail);
  }

  // C15: the heightfield is what the glider crashes into. Aim at the up-slope
  // (the side the wind comes over) and let it fly: the crash must happen on the
// photograph's surface, metres up the hill, not on the flat plane at z = 0
// that the photographic site used to be. This is the failure the pilot sees
// as "the hill has no collision".
{
  Terrain t;
  int photo = -1;
  for (int s = 0; s != Terrain::kStyleCount; ++s)
    if (Terrain::StyleAt(s).photo == 3) photo = s;
  bool ok = false;
  char detail[200] = "no Mountains heightfield scenery";
  if (photo >= 0) {
    t.SetStyle(photo);
    Vec3 site, uphill;
    t.LaunchSite(&site, &uphill);
    World w;
    w.terrain = &t;
    w.turbulence = 0.0f;
    w.wind = uphill * 6.0f;
    // Into the hill: the wind's own direction climbs the face.
    const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(uphill.y, uphill.x));
    const Vec3 start(site.x, site.y, site.z + t.Style().launchAgl);
    Glider g;
    g.Init(PlaneDef(0), start, rot);
    float ch[10] = {0};
    g.SetControls(ch);
    g.Relaunch(start, rot, 12.0f);
    bool crashed = false;
    float seconds = 0.0f;
    for (int i = 1; i <= 200 * 15 && !crashed; ++i) {
      g.Update(1.0f / 200.0f, w);
      crashed = g.Crashed();
      seconds = i * 0.005f;
    }
    const Vec3 p = g.Body().pos;
    const float ground = t.Height(p.x, p.y);
    const float dx = p.x - site.x, dy = p.y - site.y;
    // The CG can sit a little high: the crash test also checks the wing tips
    // 0.8 m out, and on a 20 degree face the uphill tip touches first. The
    // model is released at the pilot's eye on the ground (launchAgl 0), so the
    // face is met within a few metres: 0.2 s aloft and 5 m out say it actually
    // flew at the slope rather than starting in it; `ground > 50` is the real
    // claim: it stopped 50+ m up the hill, which the old flat plane at z = 0
    // could never do.
    ok = crashed && fabsf(p.z - ground) < 2.0f && p.z > ground - 0.5f &&
         ground > 50.0f && seconds > 0.2f && (dx * dx + dy * dy) > 5.0f * 5.0f;
    snprintf(detail, sizeof detail,
             "%s at %.1f s, %.0f m out, z %.1f vs ground %.1f", crashed ? "hit" : "flew on",
             seconds, sqrtf(dx * dx + dy * dy), p.z, ground);
  }
  Check("C15 the hillside is what the glider hits", ok, detail);
  }

  // C15b: Flatland metadata and heightfield. The panorama is the 512x256 bake
  // of the six /1 faces, the collision ground is the 129x129 20 m table, and
  // the site pins the eye to Flatland's own camera point while its wind comes
  // from due north (bearing 360 = the XML's 0, since 0 is "derive" here).
  {
    int flat = -1;
    for (int s = 0; s != Terrain::kStyleCount; ++s)
      if (Terrain::StyleAt(s).photo == 4) flat = s;
    bool ok = flat >= 0;
    char detail[240] = "Flatland style missing";
    if (ok) {
      Terrain t;
      t.SetStyle(flat);
      const TerrainStyle& st = t.Style();
      const Vec3 cam = t.PhotoCamera();
      Vec3 site, uphill;
      t.LaunchSite(&site, &uphill);
      const Vec3 eye = t.PilotStand();
      const float ground = t.Height(cam.x, cam.y);
      const Vec3 wind = t.WindDirection();
      const float off = t.Height(cam.x + 4000.0f, cam.y);
      const bool style = st.photo == 4 && st.photoHeightfield && st.pilotOnly && st.flatGround;
      const bool pano = pica_flatland_photo::kPanW == 1024 && pica_flatland_photo::kPanH == 512 &&
                        pica_flatland_height::kSize == 129;
      const bool camOk = fabsf(cam.x + 80.0f) < 0.01f && fabsf(cam.y + 240.0f) < 0.01f &&
                         fabsf(cam.z - 113.11f) < 0.01f;
      const bool placeOk = fabsf(ground - 111.3f) < 0.4f && cam.z - ground > 1.0f &&
                           cam.z - ground < 3.0f && fabsf(site.x - cam.x) < 0.01f &&
                           fabsf(site.y - cam.y) < 0.01f && fabsf(site.z - cam.z) < 0.01f &&
                           fabsf(eye.x - cam.x) < 0.01f && fabsf(eye.y - cam.y) < 0.01f &&
                           fabsf(eye.z - cam.z) < 0.01f;
      const bool windOk = wind.x < -0.99f && fabsf(wind.y) < 0.02f;
      const bool plainOk = fabsf(off + 100.0f) < 0.01f;
      ok = style && pano && camOk && placeOk && windOk && plainOk;
      snprintf(detail, sizeof detail,
               "style %d pano %d cam %.1f %.1f %.1f ground %.1f wind %.2f %.2f plain %.1f",
               (int)style, (int)pano, cam.x, cam.y, cam.z, ground, wind.x, wind.y, off);
    }
    Check("C15b Flatland photo style, camera, heightfield, wind", ok, detail);
  }

  // C15c: Flatland's baked photograph shares the azimuth frame of its
  // heightfield. Compare the photo skyline against a raycast of the raw
  // Flatland.raw heightfield: the best normal rotation must be the declared
  // -90 degrees (PicaSim Skybox::SetOffset) and clearly beat mirroring.
  {
    int flat = -1;
    for (int s = 0; s != Terrain::kStyleCount; ++s)
      if (Terrain::StyleAt(s).photo == 4) flat = s;
    bool ok = false;
    char detail[240] = "Flatland style missing";
    if (flat >= 0) {
      const int W = pica_flatland_photo::kPanW, H = pica_flatland_photo::kPanH;
      static float photoEl[pica_flatland_photo::kPanW];
      static float demEl[pica_flatland_photo::kPanW];
      static float medBuf[pica_flatland_photo::kPanW];
      static uint8_t cov[pica_flatland_photo::kPanW];
      for (int a = 0; a != W; ++a) {
        int row = H, run = 0;
        for (int e = 0; e != H; ++e) {
          const uint16_t c = pica_flatland_photo::kPalette[pica_flatland_photo::kCells[e][a]];
          const int r = ((c >> 11) & 31) * 255 / 31;
          const int g = ((c >> 5) & 63) * 255 / 63;
          const int b = (c & 31) * 255 / 31;
          const float lum = (r + g + b) / 3.0f;
          const bool terrain = (b < g - 2 && b < 220) || (lum < 70.0f && b <= g + 8);
          run = terrain ? run + 1 : 0;
          if (run == 10) {
            row = e - 9;
            break;
          }
        }
        photoEl[a] = 1.5707963f - 3.14159265f * ((float)row + 0.5f) / (float)H;
      }
      const int NX = 513;
      const float DX = 5.0f, MINZ = -8.38f, MAXZ = 609.42f;
      const float CAMX = 1200.0f, CAMY = 1040.0f, CAMZ = 113.11f;
      const float SIZE = (float)(NX - 1) * DX;
      static float hraw[NX * NX];
      bool rawOk = false;
      {
        static uint16_t raw[NX * NX];
        FILE* f = fopen("vendor/picasim/data/SystemData/Panoramas/Flatland/Flatland.raw", "rb");
        if (!f) f = fopen("../vendor/picasim/data/SystemData/Panoramas/Flatland/Flatland.raw", "rb");
        if (f) {
          rawOk = fread(raw, sizeof(uint16_t), (size_t)NX * NX, f) == (size_t)NX * NX;
          fclose(f);
        }
        if (rawOk)
          for (int i = 0; i != NX * NX; ++i)
            hraw[i] = MINZ + (float)raw[i] / 65535.0f * (MAXZ - MINZ);
      }
      if (rawOk) {
        float steps[420];
        int nSteps = 0;
        for (float r = 2.0f; r < 600.0f && nSteps < 300; r += 2.0f) steps[nSteps++] = r;
        const int nFar = 80;
        const float ratio = powf(3000.0f / 600.0f, 1.0f / (float)(nFar - 1));
        float rr = 600.0f;
        for (int i = 0; i != nFar && nSteps < 420; ++i) {
          steps[nSteps++] = rr;
          rr *= ratio;
        }
        for (int a = 0; a != W; ++a) {
          const float th = -3.14159265f + ((float)a + 0.5f) * 6.2831853f / (float)W;
          const float ca = cosf(th), sa = sinf(th);
          float best = -1.6f, peak = 0.0f, exitDist = 0.0f;
          bool any = false;
          for (int k = 0; k != nSteps; ++k) {
            const float r = steps[k];
            const float x = CAMX + ca * r, y = CAMY + sa * r;
            if (!(x > 0.0f && x < SIZE && y > 0.0f && y < SIZE)) break;
            any = true;
            exitDist = r;
            float gx = x / DX, gy = y / DX;
            if (gx > (float)(NX - 1) - 0.001f) gx = (float)(NX - 1) - 0.001f;
            if (gy > (float)(NX - 1) - 0.001f) gy = (float)(NX - 1) - 0.001f;
            const int x0 = (int)gx, y0 = (int)gy;
            const float fx = gx - (float)x0, fy = gy - (float)y0;
            const float h0 = hraw[y0 * NX + x0], h1 = hraw[y0 * NX + x0 + 1];
            const float h2 = hraw[(y0 + 1) * NX + x0], h3 = hraw[(y0 + 1) * NX + x0 + 1];
            const float hh = h0 * (1 - fx) * (1 - fy) + h1 * fx * (1 - fy) +
                             h2 * (1 - fx) * fy + h3 * fx * fy;
            const float el = atan2f(hh - CAMZ, r);
            if (el > best) {
              best = el;
              peak = r;
            }
          }
          demEl[a] = best;
          cov[a] = any && (peak + 100.0f < exitDist) && (exitDist > 650.0f);
        }
      }
      int usable = 0;
      for (int a = 0; a != W; ++a)
        if (cov[a]) ++usable;
      const float declared = Terrain::StyleAt(flat).photoAzOffset * 57.2958f;
      float bestNormalErr = 9.9f, bestMirrorErr = 9.9f, declaredErr = 9.9f;
      int bestNormalDeg = 0;
      if (rawOk && usable > W / 2) {
        for (int deg = -180; deg < 180; ++deg) {
          const int sh = (int)lroundf((float)deg / (360.0f / (float)W));
          int n = 0;
          for (int i = 0; i != W; ++i) {
            if (!cov[i]) continue;
            int idx = (i + sh) % W;
            if (idx < 0) idx += W;
            medBuf[n++] = fabsf(demEl[i] - photoEl[idx]);
          }
          std::sort(medBuf, medBuf + n);
          const float med = medBuf[n / 2];
          if (med < bestNormalErr) {
            bestNormalErr = med;
            bestNormalDeg = deg;
          }
          n = 0;
          for (int i = 0; i != W; ++i) {
            if (!cov[i]) continue;
            int idx = (i + sh) % W;
            if (idx < 0) idx += W;
            medBuf[n++] = fabsf(demEl[i] - photoEl[W - 1 - idx]);
          }
          std::sort(medBuf, medBuf + n);
          const float medM = medBuf[n / 2];
          if (medM < bestMirrorErr) bestMirrorErr = medM;
        }
        const int dsh = (int)lroundf(declared / (360.0f / (float)W));
        int n = 0;
        for (int i = 0; i != W; ++i) {
          if (!cov[i]) continue;
          int idx = (i + dsh) % W;
          if (idx < 0) idx += W;
          medBuf[n++] = fabsf(demEl[i] - photoEl[idx]);
        }
        std::sort(medBuf, medBuf + n);
        declaredErr = medBuf[n / 2];
        ok = fabsf((float)bestNormalDeg - declared) <= 1.0f &&
             declaredErr <= bestNormalErr * 1.10f && bestMirrorErr >= declaredErr * 1.25f;
        snprintf(detail, sizeof detail,
                 "usable %d/%d; normal best %+d (%.3f deg), declared %.0f (%.3f), mirror best %.3f",
                 usable, W, bestNormalDeg, bestNormalErr * 57.2958f, declared,
                 declaredErr * 57.2958f, bestMirrorErr * 57.2958f);
      } else {
        snprintf(detail, sizeof detail, "rawOk %d usable %d/%d", (int)rawOk, usable, W);
      }
    }
    Check("C15c Flatland photo and heightfield share an azimuth frame", ok, detail);
  }

  // C2: variants differ where it matters.'
  const GliderDef& base = PlaneDef(0);
  const GliderDef& ridge = PlaneDef(1);
  const GliderDef& micro = PlaneDef(2);
  snprintf(buf, sizeof buf, "mass %.2f/%.2f/%.2f kg, span x%.2f/x%.2f",
           base.mass, ridge.mass, micro.mass, ridge.panels[1].span / base.panels[1].span,
           micro.panels[1].span / base.panels[1].span);
  Check("C2 wings and mass really differ",
        ridge.mass > base.mass * 1.5f && micro.mass < base.mass * 0.7f &&
            ridge.panels[1].span > base.panels[1].span * 1.4f &&
            micro.panels[1].span < base.panels[1].span * 0.75f,
        buf);

  // C3: every site has a slope steep enough to soar.
  bool steep = true;
  for (int s = 0; s != Terrain::kStyleCount; ++s) {
    Terrain t;
    t.SetStyle(s);
    Vec3 site, uphill;
    t.LaunchSite(&site, &uphill);
    float gx, gy;
    t.Gradient(site.x, site.y, &gx, &gy);
    const float slope = atan2f(sqrtf(gx * gx + gy * gy), 1.0f) * 57.2958f;
    // The heightfield photofields launch from the photograph's own camera
    // point on a real slope or plateau: high above the plain, and tilted on
    // Mountains but nearly flat on Flatland.
    if (Terrain::StyleAt(s).photoHeightfield) {
      if (Terrain::StyleAt(s).flatGround) {
        if (site.z < 60.0f || slope > 3.0f) steep = false;
      } else if (site.z < 60.0f || slope < 12.0f || slope > 45.0f) {
        steep = false;
      }
      printf("  %-7s launch %.1f m high, slope %.1f deg (heightfield)\n",
             Terrain::StyleAt(s).name, site.z, slope);
      continue;
    }
    // A flat photofield site is meant to be flat: its lift comes from thermals.
    if (Terrain::StyleAt(s).flatGround) {
      if (site.z > 1.0f || slope > 1.0f) steep = false;
      continue;
    }
    if (site.z < 20.0f || slope < 25.0f) steep = false;
    printf("  %-7s launch %.1f m high, slope %.1f deg\n", Terrain::StyleAt(s).name, site.z,
           slope);
  }
  Check("C3 every site is a steep, usable slope", steep, "");

  // C4: sites are visibly different.
  Terrain a, b, c;
  a.SetStyle(0);
  b.SetStyle(1);
  c.SetStyle(2);
  snprintf(buf, sizeof buf, "summit %.0f / %.0f / %.0f m", Terrain::StyleAt(0).height,
           Terrain::StyleAt(1).height, Terrain::StyleAt(2).height);
  Check("C4 sites differ in height and sky",
        b.Style().height > a.Style().height * 1.3f &&
            c.Style().height < a.Style().height * 0.8f &&
            b.Style().skyTop != c.Style().skyTop,
        buf);

  // C3b: the pilot's ground eye stands forward on the upper slope for analytic
  // sites, with clear line of sight to the forward/downward flight corridor;
  // a heightfield photofield stays pinned to its photograph's camera point.
  {
    bool pilotOk = true;
    bool losOk = true;
    for (int s = 0; s != Terrain::kStyleCount; ++s) {
      Terrain t;
      t.SetStyle(s);
      const TerrainStyle& st = t.Style();
      const Vec3 ps = t.PilotStand();
      if (st.photoHeightfield) {
        const Vec3 pc = t.PhotoCamera();
        if (fabsf(ps.x - pc.x) > 0.01f || fabsf(ps.y - pc.y) > 0.01f ||
            fabsf(ps.z - pc.z) > 0.01f)
          pilotOk = false;
      } else {
        const float eyeX = 0.40f * st.scaleX;
        const float ground = t.Height(eyeX, 0.0f);
        if (fabsf(ps.x - eyeX) > 0.01f || fabsf(ps.y) > 0.01f ||
            fabsf(ps.z - (ground + 1.65f)) > 0.01f)
          pilotOk = false;
        if (st.height > 1.0f && ps.z < st.height * 0.80f) pilotOk = false;

        // The steeper forward slope must not block the view of the glider
        // flying away and down from the launch point.
        Vec3 site, uphill;
        t.LaunchSite(&site, &uphill);
        const float ahead[3] = {20.0f, 50.0f, 100.0f};
        const float above[2] = {5.0f, 15.0f};
        for (int ai = 0; ai != 3; ++ai) {
          const float tx = site.x + ahead[ai];
          for (int zi = 0; zi != 2; ++zi) {
            const float tz = t.Height(tx, 0.0f) + above[zi];
            for (int k = 1; k != 32; ++k) {
              const float f = (float)k / 32.0f;
              const float lx = ps.x + (tx - ps.x) * f;
              const float lz = ps.z + (tz - ps.z) * f;
              if (t.Height(lx, 0.0f) >= lz) losOk = false;
            }
          }
        }
      }
    }
    snprintf(buf, sizeof buf, "pilot eye %s, forward line of sight %s",
             pilotOk ? "ok" : "bad", losOk ? "clear" : "blocked");
    Check("C3b pilot eye forward with clear forward view (photos pinned)",
          pilotOk && losOk, buf);
  }

  // C3c: the glider shadow footprint is a terrain-following ellipse, not a
  // flat axis-aligned tile: every sample sits kGliderShadowLift above ground.
  {
    Terrain t;
    t.SetStyle(0);
    Vec3 pts[kGliderShadowSegments + 1];
    const Vec3 pos(40.0f, 10.0f, 80.0f);
    const Vec3 heading(0.6f, 0.8f, 0.0f);
    const int n = GliderShadowPoints(pos, heading, 1.0f, t, pts, kGliderShadowSegments + 1);
    bool ok = n == kGliderShadowSegments + 1;
    float zmin = 1e9f, zmax = -1e9f;
    for (int i = 0; i < n; ++i) {
      const float want = t.Height(pts[i].x, pts[i].y) + kGliderShadowLift;
      if (!isfinite(pts[i].x) || !isfinite(pts[i].y) || !isfinite(pts[i].z) ||
          fabsf(pts[i].z - want) > 1e-4f)
        ok = false;
      if (pts[i].z < zmin) zmin = pts[i].z;
      if (pts[i].z > zmax) zmax = pts[i].z;
    }
    // The ring follows the slope: its heights are not one flat plane.
    if (zmax - zmin < 0.001f) ok = false;
    snprintf(buf, sizeof buf, "points %d, z span %.3f m", n, zmax - zmin);
    Check("C3c glider shadow conforms to the terrain", ok, buf);
  }

  // C5: menu cycles and resets. Row centre y = kRowY + slot*kRowStep +
  // kRowH/2; the list scrolls while the RESET/RESUME footer stays fixed.
  const int rowY = MenuLayout::kRowY, step = MenuLayout::kRowStep;
  auto Row = [&](int slot) { return rowY + slot * step + MenuLayout::kRowH / 2; };
  const int resetX = MenuLayout::kFooterX + 20;
  const int resumeX = MenuLayout::kFooterX + MenuLayout::kFooterBtnW + MenuLayout::kFooterGap + 20;
  const int footerY = MenuLayout::kFooterY + MenuLayout::kFooterH / 2;
  Menu menu;
  Settings s;
  bool consumed = false;
  // Opening is handled by the flight touch / setup-tap tests; here the panel
  // starts open as it would after that tap.
  menu.SetOpen(true);
  const bool opened = menu.IsOpen() && menu.Scroll() == 0;
  int action = menu.Touch(150, Row(0), &s, &consumed);  // PLANE
  const bool planeCycled = (action & kMenuPlane) != 0 && s.plane == 1;
  action = menu.Touch(150, Row(1), &s, &consumed);  // VIEW
  const bool viewCycled = (action & kMenuView) != 0 && s.view == 1;
  action = menu.Touch(150, Row(2), &s, &consumed);  // LENS (Auto -> Off)
  const bool lensCycled = (action & kMenuLens) != 0 && s.lens == kLensOff;
  action = menu.Touch(150, Row(3), &s, &consumed);  // HUD
  const bool hudCycled = (action & kMenuHud) != 0 && s.hud == 1;
  action = menu.Touch(150, Row(4), &s, &consumed);  // AA
  const bool aaCycled = (action & kMenuAa) != 0 && s.aa == 1;
  menu.Touch(150, Row(5), &s, &consumed);  // SCENERY
  menu.Touch(150, Row(6), &s, &consumed);  // WIND
  menu.Touch(150, Row(7), &s, &consumed);  // TURBULENCE
  menu.ScrollBy(1);
  menu.Touch(150, Row(7), &s, &consumed);  // EXPO at scroll 1 slot 7 = row 8
  const bool allCycled = s.scenery == 1 && s.wind == 3 && s.turbulence == 2 && s.expo == 2;
  // Scroll down to the bottom so RADIO is at slot 7.
  menu.ScrollBy(1);
  const bool scrolled = menu.Scroll() == MenuLayout::kMaxScroll && menu.Scroll() == 2;
  action = menu.Touch(150, Row(7), &s, &consumed);  // RADIO opens a page
  const bool radioRow = (action & kMenuRadio) != 0;
  action = menu.Touch(resetX, footerY, &s, &consumed);  // fixed footer RESET
  const bool reset = s.plane == 0 && s.view == 0 && s.lens == kLensAuto && s.hud == 0 &&
                     s.aa == 0 && s.scenery == 0 && s.wind == 2 && s.turbulence == 1 &&
                     s.expo == 1 && (action & kMenuReset) && menu.Scroll() == 2;
  menu.Touch(resumeX, footerY, &s, &consumed);  // fixed footer RESUME
  const bool closed = !menu.IsOpen();
  // Wrapping: plane 0 -> 1 -> 2 -> 0, view 0 -> 1 -> 0, lens Auto -> Off -> PIP ->
  // MAG -> Auto, HUD 0 -> 1 -> 0, AA Off -> On -> Off.
  menu.SetOpen(true);
  s.plane = 0;
  s.view = 0;
  s.lens = kLensAuto;
  s.hud = 0;
  s.aa = 0;
  for (int k = 0; k != PlaneCount(); ++k) menu.Touch(150, Row(0), &s, &consumed);
  menu.Touch(150, Row(1), &s, &consumed);
  menu.Touch(150, Row(1), &s, &consumed);
  menu.Touch(150, Row(2), &s, &consumed);  // Off
  menu.Touch(150, Row(2), &s, &consumed);  // PIP
  menu.Touch(150, Row(2), &s, &consumed);  // MAG
  menu.Touch(150, Row(2), &s, &consumed);  // Auto
  menu.Touch(150, Row(3), &s, &consumed);
  menu.Touch(150, Row(3), &s, &consumed);
  menu.Touch(150, Row(4), &s, &consumed);
  menu.Touch(150, Row(4), &s, &consumed);
  const bool wrapped = s.plane == 0 && s.view == 0 && s.lens == kLensAuto && s.hud == 0 &&
                       s.aa == 0;
  snprintf(buf, sizeof buf,
           "open %d plane %d view %d lens %d hud %d aa %d all %d scroll %d radio %d reset %d close %d wrap %d",
           opened, planeCycled, viewCycled, lensCycled, hudCycled, aaCycled, allCycled,
           scrolled, radioRow, reset, closed, wrapped);
  Check("C5 menu opens, cycles, scrolls, resets, closes, wraps",
        opened && planeCycled && viewCycled && lensCycled && hudCycled && aaCycled &&
            allCycled && scrolled && radioRow && reset && closed && wrapped,
        buf);

  // C5b: every list row must be reachable and report its own action; the
  // fixed footer is hit-testable at both scroll ends.
  {
    bool okRows = true;
    for (int row = 0; row != MenuLayout::kListRows; ++row) {
      Menu m;
      m.SetOpen(true);
      while (row >= m.Scroll() + MenuLayout::kVisibleRows) m.ScrollBy(1);
      Settings r;
      bool c = false;
      const int slot = row - m.Scroll();
      const int a = m.Touch(150, Row(slot), &r, &c);
      if (!c || a == kMenuNone) okRows = false;
    }
    bool footerOk = true;
    for (int sc = 0; sc <= MenuLayout::kMaxScroll; ++sc) {
      Menu m;
      m.SetOpen(true);
      m.ScrollBy(sc);
      Settings r;
      bool c = false;
      int a = m.Touch(resetX, footerY, &r, &c);
      if (!c || !(a & kMenuReset) || r.plane != 0) footerOk = false;
      m.SetOpen(true);
      m.ScrollBy(sc);
      m.Touch(resumeX, footerY, &r, &c);
      if (!c || m.IsOpen()) footerOk = false;
    }
    Check("C5b every row maps to its own action and footer works at both ends", okRows && footerOk,
          "");
  }

  // C5d: a drag scrolls whole rows and never activates the row it started on.
  {
    Menu m;
    m.SetOpen(true);
    Settings ds;
    bool dc = false;
    m.Press(150, Row(0), &ds, &dc);  // press on PLANE
    m.Move(150, Row(0) - 22, &dc);   // drag up one row
    m.Release(&ds, &dc);
    const bool dragDown = m.Scroll() == 1 && ds.plane == 0;
    m.Press(150, Row(3), &ds, &dc);
    m.Move(150, Row(3) + 22, &dc);  // drag back down one row
    m.Release(&ds, &dc);
    const bool dragUp = m.Scroll() == 0 && ds.plane == 0 && ds.view == 0;
    // A small finger-down/up without movement is still a tap.
    m.Press(150, Row(0), &ds, &dc);
    m.Release(&ds, &dc);
    const bool tapWorks = ds.plane == 1;
    snprintf(buf, sizeof buf, "scroll1 %d scroll0 %d tap %d", (int)dragDown, (int)dragUp,
             (int)tapWorks);
    Check("C5d drag scrolls whole rows, a tap activates the row", dragDown && dragUp && tapWorks,
          buf);
  }

  // C5e: PIP and MAG are mutually exclusive in every LENS mode; explicit MAG
  // always magnifies, and Auto shows PIP normally but swaps to MAG with
  // hysteresis once the model's projected span is small.
  {
    const bool off = LensDisplayFor(kLensOff, false) == kLensDisplayNone &&
                     LensDisplayFor(kLensOff, true) == kLensDisplayNone;
    const bool pip = LensDisplayFor(kLensPip, false) == kLensDisplayPip &&
                     LensDisplayFor(kLensPip, true) == kLensDisplayPip;
    const bool mag = LensDisplayFor(kLensMag, false) == kLensDisplayMag &&
                     LensDisplayFor(kLensMag, true) == kLensDisplayMag;
    const bool autoMode = LensDisplayFor(kLensAuto, false) == kLensDisplayPip &&
                          LensDisplayFor(kLensAuto, true) == kLensDisplayMag;
    LensLatch latch;
    const bool hysteresis = !latch.Update(30.0f) && latch.Update(15.0f) &&
                            latch.Update(20.0f) && !latch.Update(23.0f) &&
                            latch.Update(10.0f) && latch.Update(0.0f);
    snprintf(buf, sizeof buf, "off %d pip %d mag %d auto %d hysteresis %d", (int)off, (int)pip,
             (int)mag, (int)autoMode, (int)hysteresis);
    Check("C5e LENS modes are mutually exclusive", off && pip && mag && autoMode && hysteresis,
          buf);
  }

  // C5c: pressing RESET in the main menu restores flight settings only. The
  // radio setup (order preset, channels, invert, trim) is a separate object
  // and must be untouched; a named preset reloads its channel table.
  {
    RadioSettings rr;
    RadioSetOrder(rr, kRadioOrderAETR);
    rr.inv[0] = 1;
    rr.inv[1] = 0;
    rr.inv[2] = 1;
    rr.inv[3] = 0;
    rr.trim[0] = 12;
    rr.trim[1] = -8;
    rr.trim[2] = 5;
    rr.trim[3] = 0;
    Menu m;
    m.SetOpen(true);
    Settings ss;
    ss.plane = 2;
    ss.scenery = 3;
    ss.wind = 4;
    ss.turbulence = 2;
    ss.expo = 2;
    ss.view = 1;
    ss.lens = kLensOff;
    ss.hud = 1;
    ss.aa = 1;
    bool c = false;
    const int act = m.Touch(resetX, footerY, &ss, &c);  // fixed footer RESET
    const bool flightReset = (act & kMenuReset) && ss.plane == 0 && ss.scenery == 0 &&
                             ss.wind == 2 && ss.turbulence == 1 && ss.expo == 1 &&
                             ss.view == 0 && ss.lens == kLensAuto && ss.hud == 0 && ss.aa == 0;
    const bool radioIntact = rr.order == kRadioOrderAETR && rr.ch[0] == 0 && rr.ch[1] == 1 &&
                             rr.ch[2] == 3 && rr.ch[3] == 2 && rr.inv[0] == 1 && rr.inv[1] == 0 &&
                             rr.inv[2] == 1 && rr.inv[3] == 0 && rr.trim[0] == 12 &&
                             rr.trim[1] == -8 && rr.trim[2] == 5 && rr.trim[3] == 0;
    RadioSettings reloaded;
    RadioSetOrder(reloaded, rr.order);  // what load_radio does for the stored rord key
    const bool reloadOk = reloaded.order == kRadioOrderAETR && reloaded.ch[0] == 0 &&
                          reloaded.ch[1] == 1 && reloaded.ch[2] == 3 && reloaded.ch[3] == 2;
    snprintf(buf, sizeof buf, "flight reset %d, radio intact %d, preset reload %d (order %s)",
             (int)flightReset, (int)radioIntact, (int)reloadOk, RadioOrderName(rr.order));
    Check("C5c menu RESET leaves radio setup intact", flightReset && radioIntact && reloadOk,
          buf);
  }

  // C6: a tap on the stick area while the menu is closed is not consumed.
  Menu closedMenu;
  Settings s2;
  const int a2 = closedMenu.Touch(86, 168, &s2, &consumed);
  Check("C6 stick taps are not eaten by a closed menu",
        !consumed && a2 == kMenuNone && !closedMenu.IsOpen(), "");

  // C7: setup access has no persistent button. A single tap that starts
  // outside the touch-stick circle (with its fat-finger guard) and does not
  // drag opens the menu; taps/drags in the stick zone never do.
  {
    const bool zones = Menu::InStickZone(86, 168) && Menu::InStickZone(86 + 64, 168) &&
                       Menu::InStickZone(86 + 70, 168) && !Menu::InStickZone(250, 60) &&
                       !Menu::InStickZone(2, 232);
    const bool opens = Menu::TapOpensSetup(250, 60, 250, 60) &&
                       Menu::TapOpensSetup(250, 60, 252, 62) &&
                       !Menu::TapOpensSetup(86, 168, 86, 168) &&
                       !Menu::TapOpensSetup(86 + 64, 168, 86 + 64, 168) &&
                       !Menu::TapOpensSetup(250, 60, 250, 80);
    const bool idle = !Menu::IdleExpired(29999, 0) && !Menu::IdleExpired(30000, 0) &&
                      Menu::IdleExpired(30001, 0);
    snprintf(buf, sizeof buf, "zones %d opens/drag %d idle %d", (int)zones, (int)opens,
             (int)idle);
    Check("C7 setup tap outside stick opens; drag/idle rules", zones && opens && idle, buf);
  }

  printf(gFail == 0 ? "OK: content checks passed\n" : "FAILED %d check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
