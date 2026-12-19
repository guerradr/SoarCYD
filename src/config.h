// Board and build configuration for the CYD port.
#ifndef PICASIM_CONFIG_H
#define PICASIM_CONFIG_H

#define PICASIM_PRODUCT "SoarCYD"
#define PICASIM_VERSION "0.48"

// Display (ST7789 320x240 landscape, HSPI) - the pins proven in the StickTime CYD port.
#define SCR_W 320
#define SCR_H 240

// Touch (XPT2046, own SPI bus).
#define TOUCH_SPI_SCLK 25
#define TOUCH_SPI_MISO 39
#define TOUCH_SPI_MOSI 32
#define TOUCH_SPI_CS 33
#define TOUCH_IRQ 36

// Radio input.
#define SBUS_RX_PIN 22   // S.Bus receiver, inverted UART
#define PPM_RX_PIN 27    // PPM trainer / DSM2 data (shared)

// Buttons and outputs.
#define BOOT_BUTTON_PIN 0
#define SPEAKER_PIN 26

// Renderer: horizontal bands pushed over SPI. Two bands are double buffered.
// Overridable so the PC raster tests can run the same scene as one big band.
#ifndef BAND_HEIGHT
#define BAND_HEIGHT 16
#endif
#define NUM_BANDS (SCR_H / BAND_HEIGHT)

#endif
