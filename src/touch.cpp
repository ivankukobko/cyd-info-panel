#include "touch.h"
#include <Arduino.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>

// Touch has its own pins; HSPI because TFT_eSPI already uses VSPI
static const int TOUCH_CLK = 25, TOUCH_MISO = 39, TOUCH_MOSI = 32, TOUCH_CS = 33, TOUCH_IRQ = 36;
static const uint32_t BOUNCE_MS = 50;
// Raw readings at the edges of the screen
static const int RAW_LEFT = 200, RAW_RIGHT = 3700, RAW_TOP = 240, RAW_BOTTOM = 3800;

static SPIClass touchSPI(HSPI);
static XPT2046_Touchscreen touch(TOUCH_CS);

void startTouch() {
  pinMode(TOUCH_IRQ, INPUT);
  touchSPI.begin(TOUCH_CLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
  touch.begin(touchSPI);
  touch.setRotation(1);
}

bool readTap(int& x, int& y) {
  static bool down = false;
  static uint32_t last;
  static TS_Point best;            // the firmest reading is the most accurate one
  uint32_t ms = millis();
  bool firm = touch.touched();
  // A relaxed finger drops below the pressure limit, but the controller's pen
  // signal stays low until it really leaves the glass
  if (firm || (down && digitalRead(TOUCH_IRQ) == LOW)) {
    if (firm) {
      TS_Point p = touch.getPoint();
      if (!down || p.z > best.z) best = p;
    }
    down = true;
    last = ms;
  } else if (down && ms - last > BOUNCE_MS) {
    down = false;
    x = constrain(map(best.x, RAW_LEFT, RAW_RIGHT, 0, 319), 0, 319);
    y = constrain(map(best.y, RAW_TOP, RAW_BOTTOM, 0, 239), 0, 239);
    Serial.printf("Tap %d,%d (raw %d,%d)\n", x, y, best.x, best.y);
    return true;
  }
  return false;
}
