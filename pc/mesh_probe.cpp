#include <math.h>
#include <stdio.h>
#include "../src/cameras.h"
#include "../src/content.h"
#include "../src/data/weasel_model.h"
#include "../src/render/renderer.h"
#include "../src/sim/flight.h"
int main() {
  float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
  for (int i = 0; i != kModelVertCount; ++i) {
    for (int k = 0; k != 3; ++k) {
      const float v = kModelVerts[i][k] * 0.001f;
      if (v < mn[k]) mn[k] = v;
      if (v > mx[k]) mx[k] = v;
    }
  }
  printf("mesh metres: x %.3f..%.3f y %.3f..%.3f z %.3f..%.3f\n", mn[0], mx[0], mn[1], mx[1],
         mn[2], mx[2]);
  // Project the bbox corners with the PIP camera at 30 m, elevation 0.25.
  const Vec3 eye(0, 0, 1.65f);
  const Vec3 target(cosf(0.25f) * 30.0f, 0, 1.65f + sinf(0.25f) * 30.0f);
  Camera cam;
  cam.pos = eye;
  float yaw, pitch;
  AimAngles(eye, target, 0.0f, &yaw, &pitch);
  cam.forward = ForwardFromYawPitch(yaw, pitch);
  cam.up = Vec3(0, 0, 1);
  cam.fovY = ZoomViewFov(0.45f, 30.0f);
  cam.Update();
  const float focal = 24.0f / tanf(cam.fovY * 0.5f);
  printf("fov %.3f rad -> focal %.1f px\n", cam.fovY, focal);
  float sx0 = 1e9f, sx1 = -1e9f, sy0 = 1e9f, sy1 = -1e9f;
  for (int c = 0; c != 8; ++c) {
    const Vec3 p(c & 1 ? mx[0] : mn[0], c & 2 ? mx[1] : mn[1], c & 4 ? mx[2] : mn[2]);
    const Vec3 d = p + target - cam.pos - (target - cam.pos) + target - cam.pos;  // = p+target? keep simple
    (void)d;
    const Vec3 q = p + target;  // model centred at the target
    const Vec3 dd = q - cam.pos;
    const float iz = 1.0f / cam.view.r2.Dot(dd);
    const float sx = 40.0f + focal * cam.view.r0.Dot(dd) * iz;
    const float sy = 24.0f - focal * cam.view.r1.Dot(dd) * iz;
    if (sx < sx0) sx0 = sx;
    if (sx > sx1) sx1 = sx;
    if (sy < sy0) sy0 = sy;
    if (sy > sy1) sy1 = sy;
  }
  printf("projected bbox in the 80x48 window: x %.0f..%.0f y %.0f..%.0f\n", sx0, sx1, sy0, sy1);
  return 0;
}
