// HUD and start screen checks for v0.41:
//   H1 flight HUD uses the menu palette (no opaque black rectangles), all text
//      fits the 31-character overlay limit
//   H2 HUD On/Off visibility list matches exactly (layer vs PIP/ring/crash)
//   H3 HUD bounding boxes avoid the attitude window and touch-stick circle
//   H4 overlay budget headroom reported for a full flight frame
//   H5 start screen palette, title/version/summary/buttons and text limits
//   H6 start screen buttons hit-test, drag cancels, consumed while open
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/config.h"
#include "../src/content.h"
#include "../src/render/renderer.h"
#include "../src/terrain.h"
#include "../src/ui/hud.h"
#include "../src/ui/magnifier.h"
#include "../src/ui/menu.h"
#include "../src/ui/start_screen.h"

static int gFail = 0;

static void Check(const char* name, bool ok, const char* detail) {
  printf("%-52s %s  %s\n", name, ok ? "PASS" : "FAIL", detail);
  if (!ok) ++gFail;
}

static bool HasText(Renderer& r, const char* text, uint16_t colour = 0, bool matchColour = false) {
  for (int i = 0; i != r.OverlaysUsed(); ++i) {
    Renderer::OverlayInfo o;
    if (!r.OverlayAt(i, &o)) continue;
    if (o.kind != 0 && o.kind != 7) continue;
    if (strcmp(o.text, text) != 0) continue;
    if (matchColour && o.colour != colour) continue;
    return true;
  }
  return false;
}

static bool HasRectColour(Renderer& r, uint16_t colour, int yMin = 0, int yMax = SCR_H) {
  for (int i = 0; i != r.OverlaysUsed(); ++i) {
    Renderer::OverlayInfo o;
    if (!r.OverlayAt(i, &o)) continue;
    if (o.kind != 1 && o.kind != 6) continue;
    if (o.colour == colour && o.y >= yMin && o.y < yMax) return true;
  }
  return false;
}

static bool HasOutlinedText(Renderer& r) {
  for (int i = 0; i != r.OverlaysUsed(); ++i) {
    Renderer::OverlayInfo o;
    if (!r.OverlayAt(i, &o)) continue;
    if (o.kind == 7) return true;
  }
  return false;
}

static bool NoBlackRects(Renderer& r, int* checked) {
  bool ok = true;
  for (int i = 0; i != r.OverlaysUsed(); ++i) {
    Renderer::OverlayInfo o;
    if (!r.OverlayAt(i, &o)) continue;
    if (o.kind != 1 && o.kind != 6) continue;
    ++*checked;
    const int lum = ((o.colour >> 11) & 0x1F) * 8 + ((o.colour >> 5) & 0x3F) * 4 +
                    (o.colour & 0x1F) * 8;
    if (o.colour == RGB565(0, 0, 0) || lum < 20) ok = false;
  }
  return ok;
}

static bool TextWithin31(Renderer& r, int* count) {
  bool ok = true;
  for (int i = 0; i != r.OverlaysUsed(); ++i) {
    Renderer::OverlayInfo o;
    if (!r.OverlayAt(i, &o)) continue;
    if (o.kind != 0 && o.kind != 7) continue;
    ++*count;
    if (strlen(o.text) == 0 || strlen(o.text) > 31) ok = false;
  }
  return ok;
}

static void Box(const Renderer::OverlayInfo& o, int* x, int* y, int* w, int* h) {
  if (o.kind == 0 || o.kind == 7) {
    const int len = (int)strlen(o.text);
    *x = o.x;
    *y = o.y;
    *w = len * 6 * o.scale;
    *h = 7 * o.scale;
  } else if (o.kind == 1 || o.kind == 6) {
    *x = o.x; *y = o.y; *w = o.w; *h = o.h;
  } else if (o.kind == 2) {
    const int x0 = o.x < o.w ? o.x : o.w, x1 = o.x < o.w ? o.w : o.x;
    const int y0 = o.y < o.h ? o.y : o.h, y1 = o.y < o.h ? o.h : o.y;
    *x = x0; *y = y0; *w = x1 - x0 + o.scale; *h = y1 - y0 + o.scale;
  } else if (o.kind == 3 || o.kind == 4) {
    *x = o.x - o.w; *y = o.y - o.w; *w = 2 * o.w + 1; *h = 2 * o.w + 1;
  } else {
    *x = o.x; *y = o.y; *w = o.w; *h = o.h;
  }
}

static bool Overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh) {
  return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

static bool BoxHitsCircle(int x, int y, int w, int h, int cx, int cy, int r) {
  const int nx = x < cx ? cx : (x > cx ? x : cx);
  const int ny = y < cy ? cy : (y > cy ? y : cy);
  const int px = x + w - 1, py = y + h - 1;
  int qx = cx, qy = cy;
  if (qx < x) qx = x;
  if (qx > px) qx = px;
  if (qy < y) qy = y;
  if (qy > py) qy = py;
  const int dx = qx - cx, dy = qy - cy;
  (void)nx; (void)ny;
  return dx * dx + dy * dy <= r * r;
}

int main() {
  char buf[256];

  HudData d;
  d.speed = 12.3f;
  d.agl = 45.0f;
  d.vario = 1.5f;
  d.fps = 23.0f;
  d.lift = 2.1f;
  d.timeSec = 7.0f;
  d.bestSec = 5.0f;
  d.beatsBest = true;
  d.inputName = "touch";
  d.rcValid = false;
  d.wind = Vec3(6.0f, 0.0f, 0.0f);
  d.camForward = Vec3(0.0f, 1.0f, 0.0f);

  const uint32_t onFlags = HudVisibleFlags(true, true, true, false, true, d.lift);
  HudData noLift = d;
  noLift.lift = 0.0f;
  const uint32_t noCoreFlags = HudVisibleFlags(true, true, true, false, true, noLift.lift);
  const uint32_t releaseFlags = HudVisibleFlags(true, false, true, false, true, d.lift);
  const uint32_t offFlags = HudVisibleFlags(false, true, true, true, true, d.lift);

  // H1: palette and text limit. Draw the whole flight HUD layer with all flags.
  {
    Renderer r;
    DrawHud(r, d, onFlags);
    int rects = 0, texts = 0;
    const bool noBlack = NoBlackRects(r, &rects);
    const bool fit = TextWithin31(r, &texts);
    // Left card: speed, AGL, climb + bar; mid card: timer/best/vane; input; fps.
    const bool items =
        HasText(r, "SPD") && HasText(r, "12.3 m/s") && HasText(r, "AGL") && HasText(r, "45 m") &&
        HasText(r, "CLB") && HasText(r, "+1.5") && HasText(r, "TIME") && HasText(r, "0:07") &&
        HasText(r, "BEST") && HasText(r, "0:05") && HasText(r, "CORE", HudPalette::kLiftCol, true) &&
        HasText(r, "touch") && HasText(r, "23 fps") && HasText(r, "6 m/s") &&
        HasRectColour(r, HudPalette::kLiftCol, 30, 48) &&
        HasRectColour(r, HudPalette::kBarTrack, 30, 48) && HasOutlinedText(r);
    snprintf(buf, sizeof buf, "rects %d texts %d black-free %d fit %d transparent-items %d",
             rects, texts, (int)noBlack, (int)fit, (int)items);
    Check("H1 transparent HUD palette, no black rects, text <=31, items", noBlack && fit && items,
          buf);
  }

  // H1c: alpha rect blend math: 50% red over black gives half-scale red in
  // RGB565, and an opaque alpha rect is promoted to a plain solid rect.
  {
    Camera cam;
    cam.pos = Vec3(0, 0, 10);
    cam.forward = Vec3(1, 0, 0);
    cam.up = Vec3(0, 0, 1);
    cam.fovY = 0.9f;
    cam.Update();
    static uint16_t pix[32 * 16];
    Renderer r2;
    r2.BeginOffscreen(cam, 32, 16);
    r2.SetSky(RGB565(0, 0, 0), RGB565(0, 0, 0));
    r2.ClearGroundBackdrop();
    r2.FillRectAlpha(0, 0, 32, 16, RGB565(255, 0, 0), 128);
    r2.FlushTo(pix);
    const uint16_t want = RGB565(127, 0, 0);
    const bool half = pix[0] == want && pix[32 * 16 - 1] == want;
    Renderer r3;
    static uint16_t buf3[32 * 16];
    r3.BeginOffscreen(cam, 32, 16);
    r3.SetSky(RGB565(0, 0, 0), RGB565(0, 0, 0));
    r3.ClearGroundBackdrop();
    r3.FillRectAlpha(0, 0, 32, 16, RGB565(0, 255, 0), 255);
    r3.FlushTo(buf3);
    const bool opaque = buf3[0] == RGB565(0, 255, 0);
    snprintf(buf, sizeof buf, "half 0x%04x want 0x%04x opaque %d", (unsigned)pix[0],
             (unsigned)want, (int)opaque);
    Check("H1c alpha rect blending is correct", half && opaque, buf);
  }

  // H1b: sinking vario/lift renders orange CLB-bar and SINK; calm vane says calm.
  {
    HudData sd = d;
    sd.vario = -1.8f;
    sd.lift = -1.4f;
    sd.wind = Vec3(0, 0, 0);
    Renderer r;
    DrawHud(r, sd, HudVisibleFlags(true, false, false, false, false, sd.lift));
    const int texts = 0;
    int tc = texts;
    const bool blackFree = NoBlackRects(r, &tc);
    const bool items = HasText(r, "SINK", HudPalette::kSinkCol, true) &&
                       HasText(r, "-1.8", HudPalette::kSinkCol, true) && HasText(r, "calm") &&
                       HasRectColour(r, HudPalette::kSinkCol, 30, 48) && !HasText(r, "23 fps");
    snprintf(buf, sizeof buf, "sink/sink-bar/calm/black-free %d %d", (int)items, (int)blackFree);
    Check("H1b sink, orange bar, calm vane, no fps in release", items && blackFree, buf);
  }

  // H2: On/Off visibility list matches exactly.
  {
    const uint32_t layer = kHudSpeed | kHudAgl | kHudVario | kHudBar | kHudTimer | kHudBest |
                           kHudVane | kHudInput | kHudCoreSink | kHudFps;
    const bool onAll = (onFlags & layer) == layer;
    const bool coreOff = (noCoreFlags & kHudCoreSink) == 0 && (noCoreFlags & layer) ==
                                                                    (layer & ~kHudCoreSink);
    const bool noFps = (releaseFlags & kHudFps) == 0 && (releaseFlags & kHudInput) != 0;
    const bool offLayer = (offFlags & layer) == 0;
    const bool offKeeps = (offFlags & (kHudPip | kHudStickRing | kHudCrash)) ==
                          (kHudPip | kHudStickRing | kHudCrash);
    Renderer rOff;
    DrawHud(rOff, d, offFlags);
    const bool drawsNothing = rOff.OverlaysUsed() == 0;
    Renderer rOn;
    DrawHud(rOn, noLift, noCoreFlags);
    const bool noCoreDraw = !HasText(rOn, "CORE") && !HasText(rOn, "SINK");
    snprintf(buf, sizeof buf, "on %d core %d noFps %d offLayer %d keep %d zero %d noCore %d",
             (int)onAll, (int)coreOff, (int)noFps, (int)offLayer, (int)offKeeps,
             (int)drawsNothing, (int)noCoreDraw);
    Check("H2 HUD On/Off visibility flags and draws match exactly",
          onAll && coreOff && noFps && offLayer && offKeeps && drawsNothing && noCoreDraw, buf);
  }

  // H3: HUD, hint and crash boxes avoid the PIP frame and the touch-stick ring.
  {
    Renderer r;
    DrawHud(r, d, onFlags);
    const int pipX0 = HudLayout::kPipX - 1, pipY0 = HudLayout::kPipY - 1;
    const int pipW1 = HudLayout::kPipW + 2, pipH1 = HudLayout::kPipH + 2;
    bool pipOk = true, stickOk = true, screenOk = true;
    for (int i = 0; i != r.OverlaysUsed(); ++i) {
      Renderer::OverlayInfo o;
      if (!r.OverlayAt(i, &o)) continue;
      int x, y, w, h;
      Box(o, &x, &y, &w, &h);
      if (Overlap(x, y, w, h, pipX0, pipY0, pipW1, pipH1)) pipOk = false;
      if (BoxHitsCircle(x, y, w, h, HudLayout::kStickCx, HudLayout::kStickCy,
                        HudLayout::kTouchRingR)) stickOk = false;
      if (x < 0 || y < 0 || x + w > SCR_W || y + h > SCR_H) screenOk = false;
    }
    Renderer rh;
    DrawBootHint(rh);
    DrawCrashBanner(rh, "CRASHED 1:23  BEST 1:23", false);
    for (int i = 0; i != rh.OverlaysUsed(); ++i) {
      Renderer::OverlayInfo o;
      if (!rh.OverlayAt(i, &o)) continue;
      int x, y, w, h;
      Box(o, &x, &y, &w, &h);
      if (Overlap(x, y, w, h, pipX0, pipY0, pipW1, pipH1)) pipOk = false;
      if (BoxHitsCircle(x, y, w, h, HudLayout::kStickCx, HudLayout::kStickCy,
                        HudLayout::kTouchRingR)) stickOk = false;
      if (x < 0 || y < 0 || x + w > SCR_W || y + h > SCR_H) screenOk = false;
    }
    int rects = 0, texts = 0;
    const bool noBlack = NoBlackRects(rh, &rects);
    const bool fit = TextWithin31(rh, &texts);
    snprintf(buf, sizeof buf, "pip %d stick %d screen %d hintBlack %d fit %d", (int)pipOk,
             (int)stickOk, (int)screenOk, (int)noBlack, (int)fit);
    Check("H3 HUD/hint/crash avoid PIP and stick ring, no black",
          pipOk && stickOk && screenOk && noBlack && fit, buf);
  }

  // H4: overlay budget headroom for a complete flight frame (HUD + PIP frame
  // and image + stick ring + boot hint + crash banner).
  {
    static uint16_t fakePip[1] = {0};
    Renderer r;
    DrawHud(r, d, onFlags);
    const int hudCount = r.OverlaysUsed();
    r.FillRect(HudLayout::kPipX - 1, HudLayout::kPipY - 1, HudLayout::kPipW + 2, 1, RGB565(205, 215, 225));
    r.FillRect(HudLayout::kPipX - 1, HudLayout::kPipY + HudLayout::kPipH, HudLayout::kPipW + 2, 1, RGB565(205, 215, 225));
    r.FillRect(HudLayout::kPipX - 1, HudLayout::kPipY - 1, 1, HudLayout::kPipH + 2, RGB565(205, 215, 225));
    r.FillRect(HudLayout::kPipX + HudLayout::kPipW, HudLayout::kPipY - 1, 1, HudLayout::kPipH + 2, RGB565(205, 215, 225));
    r.Image(HudLayout::kPipX, HudLayout::kPipY, HudLayout::kPipW, HudLayout::kPipH, fakePip, 0, false);
    r.Ring(86, 168, 40, RGB565(128, 128, 128));
    r.Ring(86, 168, 6, RGB565(128, 128, 128));
    r.Dot(86, 168, 6, RGB565(255, 255, 255));
    DrawBootHint(r);
    DrawCrashBanner(r, "CRASHED 1:23  BEST 1:23", true);
    DrawMagnifier(r, fakePip, 0);
    const int total = r.OverlaysUsed();
    const int headroom = Renderer::MAX_OVERLAYS - total;
    snprintf(buf, sizeof buf, "hud %d full frame %d / %d, headroom %d", hudCount, total,
             Renderer::MAX_OVERLAYS, headroom);
    Check("H4 overlay budget headroom", total < Renderer::MAX_OVERLAYS && headroom >= 40, buf);
  }

  // H5: start screen palette/title/version/summary/buttons, text limit and
  // geometry inside the panel. Use the longest plane/site names too.
  {
    Settings s;
    s.plane = 3;    // ASW15
    s.scenery = 4;  // Mountains
    StartScreen ss;
    ss.Open();
    Renderer r;
    ss.Draw(r, s, 48.0f);
    int rects = 0, texts = 0;
    const bool noBlack = NoBlackRects(r, &rects);
    const bool fit = TextWithin31(r, &texts);
    char ver[24];
    snprintf(ver, sizeof ver, "v%s", PICASIM_VERSION);
    const bool items = HasText(r, "SOARCYD") && HasText(r, ver) && HasText(r, "<ASW15>") &&
                       HasText(r, "<Mountains>") && HasText(r, "FLY") && HasText(r, "SETUP") &&
                       HasText(r, "RADIO") && HasText(r, "BEST 0:48");
    // Every non-panel overlay must stay inside the start panel.
    bool inside = true;
    const int px0 = StartScreenLayout::kPanelX, py0 = StartScreenLayout::kPanelY;
    const int px1 = px0 + StartScreenLayout::kPanelW, py1 = py0 + StartScreenLayout::kPanelH;
    for (int i = 0; i != r.OverlaysUsed(); ++i) {
      Renderer::OverlayInfo o;
      if (!r.OverlayAt(i, &o)) continue;
      int x, y, w, h;
      Box(o, &x, &y, &w, &h);
      if (x < px0 || y < py0 || x + w > px1 || y + h > py1) inside = false;
    }
    snprintf(buf, sizeof buf, "rects %d texts %d black-free %d fit %d items %d inside %d", rects,
             texts, (int)noBlack, (int)fit, (int)items, (int)inside);
    Check("H5 start screen title/version/summary/buttons palette",
          noBlack && fit && items && inside, buf);
  }

  // H6: start screen button hit zones, drag cancel, consumed while open.
  {
    bool rectsOk = true, noOverlap = true;
    for (int i = 0; i != StartScreenLayout::kBtnCount; ++i) {
      int x, y, w, h;
      if (!StartScreen::ButtonRect(i, &x, &y, &w, &h)) rectsOk = false;
      if (y < StartScreenLayout::kPanelY || y + h > StartScreenLayout::kPanelY + StartScreenLayout::kPanelH)
        rectsOk = false;
      for (int j = i + 1; j != StartScreenLayout::kBtnCount; ++j) {
        int x2, y2, w2, h2;
        StartScreen::ButtonRect(j, &x2, &y2, &w2, &h2);
        if (Overlap(x, y, w, h, x2, y2, w2, h2)) noOverlap = false;
      }
    }
    bool hits = true;
    const int expect[3] = {kStartFly, kStartSetup, kStartRadio};
    StartScreen ss;
    bool consumed = false;
    const int closedAct = ss.Touch(100, 100, &consumed);
    const bool closedOk = closedAct == kStartNone && !consumed;
    ss.Open();
    for (int i = 0; i != 3; ++i) {
      int x, y, w, h;
      StartScreen::ButtonRect(i, &x, &y, &w, &h);
      if (ss.Touch(x + w / 2, y + h / 2, &consumed) != expect[i] || !consumed) hits = false;
      if (ss.Touch(x, y + 1, &consumed) != expect[i] || !consumed) hits = false;
    }
    // Tap outside a button is consumed but does nothing.
    const bool outside = ss.Touch(100, 100, &consumed) == kStartNone && consumed;
    // A drag from a button cancels its action.
    int fx, fy, fw, fh;
    StartScreen::ButtonRect(0, &fx, &fy, &fw, &fh);
    ss.Press(fx + 10, fy + 10, &consumed);
    ss.Move(fx + 10, fy + 10 + StartScreenLayout::kTapSlop, &consumed);
    const int dragAct = ss.Release(fx + 10, fy + 10 + StartScreenLayout::kTapSlop, &consumed);
    const bool dragCancel = dragAct == kStartNone && consumed;
    snprintf(buf, sizeof buf, "rects %d overlap-free %d closed %d hits %d outside %d drag %d",
             (int)rectsOk, (int)noOverlap, (int)closedOk, (int)hits, (int)outside,
             (int)dragCancel);
    Check("H6 start buttons hit-test, drag cancels, consumed",
          rectsOk && noOverlap && closedOk && hits && outside && dragCancel, buf);
  }

  // H7: magnifier trigger and centre-lens layout: only in Pilot view, only
  // when enabled and the projected model radius is below the small-model
  // threshold; the lens stays clear of the top-right PIP, touch-stick ring,
  // lower-left input label and bottom-right fps readout.
  {
    const bool trigger = !MagnifierActive(false, true, 1.0f) &&
                         !MagnifierActive(true, false, 1.0f) &&
                         MagnifierActive(true, true, 4.9f) &&
                         !MagnifierActive(true, true, 5.1f) && !MagnifierActive(true, true, 0.0f);
    const bool radius =
        fabsf(ModelScreenRadiusPx(200.0f, 1.0f, 100.0f) - 2.0f) < 1e-4f &&
        ModelScreenRadiusPx(200.0f, 1.0f, 0.0f) > 1e6f;
    const int mx = MagnifierLayout::kX, my = MagnifierLayout::kY;
    const int ms = MagnifierLayout::kSize;
    const int pipX = HudLayout::kPipX - 1, pipY = HudLayout::kPipY - 1;
    const int pipW = HudLayout::kPipW + 2, pipH = HudLayout::kPipH + 2;
    const bool clearPip = !Overlap(mx, my, ms, ms, pipX, pipY, pipW, pipH);
    const bool clearStick = !BoxHitsCircle(mx, my, ms, ms, HudLayout::kStickCx,
                                           HudLayout::kStickCy, HudLayout::kTouchRingR);
    const bool centered = mx + ms / 2 == SCR_W / 2 && my + ms / 2 == SCR_H / 2;
    const bool inside = mx >= 0 && my >= 0 && mx + ms <= SCR_W && my + ms <= SCR_H;
    static const uint16_t fake[1] = {0};
    Renderer mr;
    DrawMagnifier(mr, fake, 0);
    bool hasRing = false, hasImage = false;
    for (int i = 0; i != mr.OverlaysUsed(); ++i) {
      Renderer::OverlayInfo o;
      if (!mr.OverlayAt(i, &o)) continue;
      if (o.kind == 3 && o.x == SCR_W / 2 && o.y == SCR_H / 2 &&
          o.w == MagnifierLayout::kRadius)
        hasRing = true;
      if (o.kind == 5 && o.x == mx && o.y == my && o.w == ms && o.h == ms) hasImage = true;
    }
    const bool drawn = hasRing && hasImage;
    snprintf(buf, sizeof buf, "trigger %d radius %d center %d inside %d pipclear %d stickclear %d drawn %d",
             (int)trigger, (int)radius, (int)centered, (int)inside, (int)clearPip,
             (int)clearStick, (int)drawn);
    Check("H7 magnifier trigger/layout clears PIP and stick ring",
          trigger && radius && centered && inside && clearPip && clearStick && drawn, buf);
  }

  // H8: input label moved to the lower-left and the attitude window moved to
  // the true upper-right corner (no overlap between them).
  {
    Renderer r;
    DrawHud(r, d, onFlags);
    int inputX = -1, inputY = -1, inputW = 0, inputH = 0;
    for (int i = 0; i != r.OverlaysUsed(); ++i) {
      Renderer::OverlayInfo o;
      if (!r.OverlayAt(i, &o)) continue;
      if ((o.kind == 0 || o.kind == 7) && strcmp(o.text, "touch") == 0) {
        Box(o, &inputX, &inputY, &inputW, &inputH);
      }
    }
    const bool lowerLeft = inputX >= 0 && inputX < SCR_W / 2 && inputY > SCR_H / 2;
    const bool pipUpper = HudLayout::kPipY == 2 &&
                          !Overlap(HudLayout::kPipX - 1, HudLayout::kPipY - 1, HudLayout::kPipW + 2,
                                   HudLayout::kPipH + 2, inputX, inputY, inputW, inputH) &&
                          !Overlap(HudLayout::kPipX - 1, HudLayout::kPipY - 1, HudLayout::kPipW + 2,
                                   HudLayout::kPipH + 2, MagnifierLayout::kX, MagnifierLayout::kY,
                                   MagnifierLayout::kSize, MagnifierLayout::kSize);
    snprintf(buf, sizeof buf, "input (%d,%d) %dx%d lowerLeft %d pipUpper %d", inputX, inputY,
             inputW, inputH, (int)lowerLeft, (int)pipUpper);
    Check("H8 DSM2/input label lower-left, PIP at top-right", lowerLeft && pipUpper, buf);
  }

  printf(gFail == 0 ? "OK: HUD/start-screen checks passed\n" : "FAILED %d check(s)\n", gFail);
  return gFail == 0 ? 0 : 1;
}
