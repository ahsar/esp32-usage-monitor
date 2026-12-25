// On-device Settings page: the four runtime-safe controls that previously
// required tools/status-settings.sh. Drawing and touch routing share the row
// geometry in util/settings_page.h.
#include "ui/ui_internal.h"
#include "usage_display.h"
#include "ui/theme.h"
#include "util/settings_page.h"
#include <cstdio>

using namespace ui_theme;

namespace {

void numericRow(int row, const char* label, const char* value, uint16_t valueColor) {
  const int y = SETTINGS_ROW_Y0 + row * SETTINGS_ROW_H;
  spr.fillRoundRect(X(SAFE_L), Y(y), SAFE_W, 26, 6, COL_BTN);
  textAt(F_BODY, COL_MUTED, SAFE_L + 10, y + 18, "-");
  textAt(F_BODY, COL_TEXT, SAFE_L + 34, y + 18, label);
  textRight(F_BODY, valueColor, SAFE_R - 28, y + 18, value);
  textAt(F_BODY, COL_MUTED, SAFE_R - 14, y + 18, "+");
}

void boolRow(int row, const char* label, bool value, bool enabled) {
  const int y = SETTINGS_ROW_Y0 + row * SETTINGS_ROW_H;
  spr.fillRoundRect(X(SAFE_L), Y(y), SAFE_W, 26, 6, COL_BTN);
  textAt(F_BODY, enabled ? COL_TEXT : COL_MUTED, SAFE_L + 12, y + 18, label);
  textRight(F_BODY, enabled ? (value ? COL_GREEN : COL_DIM) : COL_MUTED,
            SAFE_R - 12, y + 18, value ? "on" : "off");
}

}  // namespace

void uiDrawSettings(const SettingsView& s, int ox, int oy) {
  g_ox = ox; g_oy = oy;
  cardBg();
  statusBar("Settings");

  char value[16];
  snprintf(value, sizeof(value), "%d/4", s.brightness);
  numericRow(SETTINGS_ROW_BRIGHTNESS, "Brightness", value, COL_TEXT);

  boolRow(SETTINGS_ROW_CHIME, "Chime", s.chime, true);

  snprintf(value, sizeof(value), "%d/5", s.volume);
  numericRow(SETTINGS_ROW_VOLUME, "Volume", value, s.chime ? COL_TEXT : COL_MUTED);

  // Edge cues are meaningful only while the main chime is on, but the choice is
  // still retained so turning chimes back on restores it.
  boolRow(SETTINGS_ROW_EDGES, "Edge chime", s.chimeEdges, s.chime);

  boolRow(SETTINGS_ROW_PRISM, "Prism", s.prismMirror, true);

  if (s.saveError) {
    textCenter(F_SMALL, COL_RED, HW_W / 2, 200, "SAVE FAILED");
  } else {
    textCenter(F_SMALL, COL_MUTED, HW_W / 2, 200, "tap sides: - / +");
  }
}
