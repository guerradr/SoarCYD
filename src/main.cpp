// PicaSim CYD port - entry point.
// v0.1: display bring-up. The flight simulation is added in the next milestones.
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>

#include "config.h"

static TFT_eSPI tft;
static SPIClass touchSpi(VSPI);
static XPT2046_Touchscreen touch(TOUCH_SPI_CS, TOUCH_IRQ);

static bool touch_ok = false;

static void draw_test_pattern() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("PicaSim CYD", 8, 8, 4);

  // colour bars
  static const uint16_t colours[] = {TFT_RED,   TFT_GREEN,  TFT_BLUE,   TFT_CYAN,
                                     TFT_MAGENTA, TFT_YELLOW, TFT_WHITE, TFT_DARKGREY};
  const int barW = SCR_W / 8;
  for (int i = 0; i != 8; ++i) tft.fillRect(i * barW, 40, barW, 60, colours[i]);

  // grey ramp: proves RGB565 output
  for (int i = 0; i != SCR_W; ++i) {
    const uint8_t v = (uint8_t)(i * 255 / (SCR_W - 1));
    tft.drawFastVLine(i, 110, 24, tft.color565(v, v, v));
  }

  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString("display OK", 8, 150, 2);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.drawString("touch: tap the screen", 8, 180, 2);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawString("0.1", SCR_W - 30, SCR_H - 20, 2);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=== PicaSim CYD 0.1 ===");
  Serial.printf("chip=%s cores=%d cpu=%u MHz flash=%u MB heap=%u\n", ESP.getChipModel(),
                ESP.getChipCores(), getCpuFrequencyMhz(), ESP.getFlashChipSize() / (1024 * 1024),
                ESP.getFreeHeap());

  tft.init();
  tft.setRotation(1);
  tft.invertDisplay(false);
  tft.setSwapBytes(true);

  touchSpi.begin(TOUCH_SPI_SCLK, TOUCH_SPI_MISO, TOUCH_SPI_MOSI, TOUCH_SPI_CS);
  touch.begin(touchSpi);
  touch.setRotation(1);
  touch_ok = true;

  draw_test_pattern();
}

void loop() {
  static uint32_t last_touch_ms = 0;
  const uint32_t now = millis();
  if (touch_ok && now - last_touch_ms > 150 && touch.touched()) {
    last_touch_ms = now;
    const TS_Point p = touch.getPoint();
    Serial.printf("[touch] raw %d %d\n", p.x, p.y);
    tft.fillCircle(SCR_W / 2, 210, 12, TFT_WHITE);
    tft.fillCircle(SCR_W / 2, 210, 10, TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("tap!", 8, 205, 2);
  }
  delay(10);
}
