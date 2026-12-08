// CocoRover Premium's face: a small driver for a 0.96" 128x64 SSD1306 OLED
// (I2C, address 0x3C). No extra library is needed.
#pragma once
#include <Arduino.h>
#include <Wire.h>

enum { FACE_HAPPY, FACE_LOVE, FACE_WOW, FACE_SLEEP };

// Everything that can change on the screen. All one byte each, so two states
// can be compared with memcmp.
struct FaceState {
  uint8_t mood;    // FACE_...
  int8_t lookX;    // -1 left side of the screen, 0, 1 right side
  int8_t lookY;    // -1 up, 0, 1 down
  uint8_t blink;   // 1 = eyes shut for a moment
  uint8_t mouth;   // 0 = not talking, 1..4 = how far the mouth is open
};

const uint8_t FACE_ADDRESS = 0x3C;
static uint8_t faceBuffer[128 * 64 / 8];

static void facePixel(int x, int y, bool on = true) {
  if (x < 0 || x > 127 || y < 0 || y > 63) return;
  if (on) faceBuffer[x + (y / 8) * 128] |= 1 << (y % 8);
  else faceBuffer[x + (y / 8) * 128] &= ~(1 << (y % 8));
}

// Rectangle with round corners, centred on (cx, cy).
static void faceBox(int cx, int cy, int w, int h, int r, bool on = true) {
  int left = cx - w / 2, top = cy - h / 2;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      int dx = x < r ? r - x : (x >= w - r ? x - (w - r - 1) : 0);
      int dy = y < r ? r - y : (y >= h - r ? y - (h - r - 1) : 0);
      if (dx * dx + dy * dy <= r * r + r / 2) facePixel(left + x, top + y, on);
    }
  }
}

static void faceOval(int cx, int cy, int rx, int ry, bool on = true) {
  for (int y = -ry; y <= ry; y++) {
    for (int x = -rx; x <= rx; x++) {
      if (x * x * ry * ry + y * y * rx * rx <= rx * rx * ry * ry) facePixel(cx + x, cy + y, on);
    }
  }
}

static void faceHeart(int cx, int cy, int size) {
  for (int y = -size - 5; y <= size + 5; y++) {
    for (int x = -size - 5; x <= size + 5; x++) {
      float u = (float)x / size, v = -(float)y / size;
      float a = u * u + v * v - 1;
      if (a * a * a - u * u * v * v * v <= 0) facePixel(cx + x, cy + y);
    }
  }
}

// A thick curved line. depth > 0 curves like a smile, depth < 0 like a hill.
static void faceCurve(int cx, int cy, int half, int depth) {
  for (int x = -half; x <= half; x++) {
    int y = cy + depth - depth * x * x / (half * half);
    faceBox(cx + x, y, 3, 3, 1);
  }
}

static void faceZ(int x, int y, int size) {
  for (int i = 0; i < size; i++) {
    facePixel(x + i, y);
    facePixel(x + i, y + size - 1);
    facePixel(x + size - 1 - i, y + i);
  }
}

static void faceDraw(const FaceState &face) {
  memset(faceBuffer, 0, sizeof(faceBuffer));
  const int dx = face.lookX * 9, y = 24 + face.lookY * 5;
  const int eyes[] = {36 + dx, 92 + dx};

  for (int x : eyes) {
    if (face.mood == FACE_LOVE) {
      faceHeart(x, y, 14);
    } else if (face.mood == FACE_WOW) {
      faceOval(x, y, 17, 19);
      faceOval(x, y, 7, 8, false);
    } else if (face.mood == FACE_SLEEP) {
      faceCurve(x, y + 2, 14, 6);
    } else if (face.blink) {
      faceBox(x, y, 28, 5, 2);
    } else {
      faceBox(x, y, 28, 32, 10);
      faceOval(x + 6, y - 8, 4, 4, false);   // shine
    }
  }

  const int mx = 64 + dx / 2;
  if (face.mouth) {
    faceOval(mx, 52, 11, 2 + face.mouth * 2);
  } else if (face.mood == FACE_WOW) {
    faceOval(mx, 53, 6, 8);
    faceOval(mx, 53, 3, 5, false);
  } else if (face.mood == FACE_SLEEP) {
    faceBox(mx, 53, 14, 3, 1);
    faceZ(105, 10, 7);
    faceZ(115, 0, 9);
  } else {
    faceCurve(mx, 48, 15, 7);
  }
}

static bool faceCommand(const uint8_t *bytes, size_t count) {
  Wire.beginTransmission(FACE_ADDRESS);
  Wire.write((uint8_t)0x00);
  Wire.write(bytes, count);
  return Wire.endTransmission() == 0;
}

// Returns false when no screen answers.
static bool faceBegin(int sda, int scl) {
  Wire.begin(sda, scl, (uint32_t)400000);   // 400 kHz
  const uint8_t setup[] = {0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0x20, 0x00, 0xA1,
                           0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF};
  return faceCommand(setup, sizeof(setup));
}

static void faceSend() {
  const uint8_t window[] = {0x21, 0, 127, 0x22, 0, 7};   // the whole screen
  if (!faceCommand(window, sizeof(window))) return;
  for (size_t i = 0; i < sizeof(faceBuffer); i += 31) {
    size_t left = sizeof(faceBuffer) - i;
    Wire.beginTransmission(FACE_ADDRESS);
    Wire.write((uint8_t)0x40);
    Wire.write(faceBuffer + i, left < 31 ? left : 31);
    Wire.endTransmission();
  }
}
