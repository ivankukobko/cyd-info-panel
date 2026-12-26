#include "touch.h"
#include <Arduino.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>

// Touch has its own pins; HSPI because TFT_eSPI already uses VSPI
static const int TOUCH_CLK = 25, TOUCH_MISO = 39, TOUCH_MOSI = 32, TOUCH_CS = 33, TOUCH_IRQ = 36;
static const uint32_t HOLD_MS = 2000, TAP_MAX_MS = 700, BOUNCE_MS = 80;

static SPIClass touchSPI(HSPI);
static XPT2046_Touchscreen touch(TOUCH_CS);

static bool     down = false, held = false;
static uint32_t downSince;

void startTouch() {
  pinMode(TOUCH_IRQ, INPUT);
  touchSPI.begin(TOUCH_CLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
  touch.begin(touchSPI);
  touch.setRotation(1);
}

Gesture readGesture() {
  static uint32_t last, lastFirm, longestSoft;
  static int x;
  uint32_t ms = millis();
  bool firm = touch.touched();                          // needs real pressure
  // A finger that relaxes during a hold drops below that pressure, but the
  // controller's pen signal stays low until it really leaves the glass
  bool present = firm || (down && digitalRead(TOUCH_IRQ) == LOW);

  if (present) {
    if (!down) {
      down = true;
      held = false;
      downSince = lastFirm = ms;
      longestSoft = 0;
      x = touch.getPoint().x;                           // raw 0..4095
    }
    last = ms;
    if (firm) lastFirm = ms;
    longestSoft = max(longestSoft, ms - lastFirm);
    if (!held && ms - downSince >= HOLD_MS) { held = true; return GESTURE_HOLD; }
  } else if (down && ms - last > BOUNCE_MS) {           // released, not just bouncing
    down = false;
    uint32_t length = last - downSince;
    Serial.printf("Touch: %u ms, light for up to %u ms\n", length, longestSoft);
    if (length <= TAP_MAX_MS) return x < 2048 ? GESTURE_PREV : GESTURE_NEXT;
  }
  return GESTURE_NONE;
}

int holdPercent() {
  if (!down || held) return 0;
  uint32_t length = millis() - downSince;
  return length < 300 ? 0 : min<int>(100, length * 100 / HOLD_MS);
}
