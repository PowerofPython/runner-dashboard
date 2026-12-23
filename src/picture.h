#pragma once
#include <Arduino.h>

#include "config.h"

// The picture shown beside the miles: PICTURE_W x PICTURE_H, 1 bit per pixel, rows padded
// to whole bytes, most significant bit on the left, 1 = black (Adafruit GFX bitmap order).
// The settings page converts photos to this in the browser. Kept in the otherwise unused
// "spiffs" partition, so it survives restarts and over-the-air updates.
namespace picture {
static const size_t BYTES = (PICTURE_W + 7) / 8 * PICTURE_H;

void load();                       // call once at boot
const uint8_t* bitmap();           // nullptr when there is no picture
bool saveHex(const String& hex);   // 2 hex digits per byte; false if malformed or not stored
bool remove();
}  // namespace picture
