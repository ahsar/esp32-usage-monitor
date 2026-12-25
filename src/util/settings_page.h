#pragma once
// Geometry and pure input math for the on-device Settings page. Shared by the
// renderer and main.cpp's touch routing so a row cannot move without its hit
// box moving with it; header-only for native tests.
#include <stdint.h>

enum SettingsRow {
  SETTINGS_ROW_NONE = -1,
  SETTINGS_ROW_BRIGHTNESS = 0,
  SETTINGS_ROW_CHIME,
  SETTINGS_ROW_VOLUME,
  SETTINGS_ROW_EDGES,
  SETTINGS_ROW_PRISM,
  SETTINGS_ROW_COUNT
};

constexpr int SETTINGS_ROW_Y0 = 40;
constexpr int SETTINGS_ROW_H = 30;

inline int settingsRowAt(int y) {
  if (y < SETTINGS_ROW_Y0 || y >= SETTINGS_ROW_Y0 + SETTINGS_ROW_H * SETTINGS_ROW_COUNT)
    return SETTINGS_ROW_NONE;
  return (y - SETTINGS_ROW_Y0) / SETTINGS_ROW_H;
}

inline int settingsStep(int value, int dir, int minValue, int maxValue) {
  if (dir < 0) value--;
  else if (dir > 0) value++;
  if (value < minValue) value = minValue;
  if (value > maxValue) value = maxValue;
  return value;
}

inline bool settingsToggle(bool value) { return !value; }
