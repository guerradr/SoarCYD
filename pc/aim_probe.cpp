// Throwaway: fly the photofield hands-off exactly as the game launches it, and
// report where the fixed pilot eye has to look each second (aim pitch, lens,
// distance), plus render a frame at a few times. Answers "why is the pilot view
// full of sky, and why does the photograph swing about".
#include <math.h>
#include <stdio.h>

#include "../src/cameras.h"
#include "../src/chase_cam.h"
#include "../src/content.h"
#include "../src/data/ds_panorama.h"
#include "../src/render/renderer.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
#include "../src/ui/menu.h"

static void Render(const Camera& cam, const char* out) {
  static uint8_t cells[pica_ds_photo::kPanW * pica_ds_photo::kPanH];
  for (int e = 0; e != pica_ds_photo::kPanH; ++e)
    for (int a = 0; a != pica_ds_photo::kPanW; ++a)
      cells[e * pica_ds_photo::kPanW + a] = pica_ds_photo::kCells[e][a];
  Renderer::PhotoFieldData d;
  d.cell = cells;
  d.palette = pica_ds_photo::kPalette;
  d.az = pica_ds_photo::kPanW;
  d.el = pica_ds_photo::kPanH;
  d.elTop = pica_ds_photo::kElTop;
  d.elBottom = pica_ds_photo::kElBottom;
  d.azOffset = Terrain::StyleAt(5).photoAzOffset;
  Renderer r;
  r.Begin(cam, nullptr);
  r.SetSky(0x1234, 0x5678);
  r.SetGroundBackdrop(0x9abc);
  r.SetSkyline(nullptr, 0);
  r.SetPhotofield(&d);
  static uint16_t buf[320 * 240];
  r.FlushTo(buf);
  FILE* f = fopen(out, "wb");
  fprintf(f, "P6\n320 240\n255\n");
  for (int i = 0; i != 320 * 240; ++i) {
    const int c = buf[i];
    const unsigned char p[3] = {(unsigned char)(((c >> 11) & 31) * 255 / 31),
                                (unsigned char)(((c >> 5) & 63) * 255 / 63),
                                (unsigned char)((c & 31) * 255 / 31)};
    fwrite(p, 1, 3, f);
  }
  fclose(f);
}

int main() {
  Terrain terrain;
  terrain.SetStyle(5);
  World world;
  world.terrain = &terrain;
  world.turbulence = 0.3f;
  world.wind = terrain.WindDirection() * 6.0f;
  Vec3 site, uphill;
  terrain.LaunchSite(&site, &uphill);
  const float launchAgl = terrain.Style().launchAgl;
  const Vec3 p(site.x, site.y, site.z + launchAgl);
  const Vec3 windDir = terrain.WindDirection();
  const Vec3 heading(-windDir.x, -windDir.y, 0);
  const Mat3 rot = Mat3::AxisAngle(Vec3(0, 0, 1), atan2f(heading.y, heading.x));

  Glider g;
  g.Init(PlaneDef(0), p, rot);
  g.SetYawDamper(1.0f);
  float ch[10] = {0};
  g.SetControls(ch);
  g.Relaunch(p, rot, 10.0f);

  const Vec3 eye = terrain.PhotoCamera();
  printf("eye %.1f %.1f %.1f (z %.1f), launch az %.1f, site ground %.1f\n", eye.x, eye.y,
         eye.z, eye.z, atan2f(heading.y, heading.x) * 57.2958f, site.z);

  GroundView gv;
  float pilotYaw = atan2f(rot.RowX().y, rot.RowX().x), pilotPitch = 0.0f;
  const float dt = 1.0f / 100.0f;
  for (int i = 0; i <= 2000; ++i) {
    if (i > 0) g.Update(dt, world);
    const Vec3 target = g.Body().pos;
    PilotAim aim = AimPilotCamera(eye, target, 0.15f, gv,
                                  pilotYaw + 3.14159265f);
    aim.fovY = 0.9f;
    const float k = LagBlend(gv.lag);
    pilotYaw += ChaseCam::AngleDelta(atan2f(aim.forward.y, aim.forward.x), pilotYaw) *
                (1.0f - expf(-dt / k));
    pilotPitch += (aim.pitch - pilotPitch) * (1.0f - expf(-dt / k));
    if (i % 100 == 0) {
      const Vec3 rel = target - eye;
      printf("t %5.1f s  plane %6.1f m out  z %+6.1f (AGL %5.1f)  yaw %+6.1f  aim pitch %+5.1f"
             "  fov %4.1f  crash %d\n",
             i * dt, sqrtf(rel.x * rel.x + rel.y * rel.y), target.z, target.z - terrain.Height(target.x, target.y),
             atan2f(g.Body().rot.RowX().y, g.Body().rot.RowX().x) * 57.2958f,
             pilotPitch * 57.2958f, aim.fovY * 57.2958f, (int)g.Crashed());
      Camera cam;
      cam.pos = eye;
      cam.forward = ForwardFromYawPitch(pilotYaw, pilotPitch);
      cam.up = Vec3(0, 0, 1);
      cam.fovY = aim.fovY;
      cam.Update();
      char name[64];
      snprintf(name, sizeof name, "pc/aim_t%02d.ppm", i / 100);
      Render(cam, name);
    }
    if (g.Crashed()) break;
  }
  return 0;
}
