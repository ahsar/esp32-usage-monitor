#include "ui_compose.h"
#include "usage_display.h"
#include "pager.h"
#include "hw/display.h"
#include <math.h>

static const int PAGE_W = HW_W;
static const int PAGE_H = HW_H;

static void drawPage(int page, int card, int trendRange, int ox, int oy, const UiData& d) {
  switch (page) {
    case UI_PAGE_USAGE:  uiDrawUsage(*d.usage, ox, oy); break;
    case UI_PAGE_TREND:  uiDrawTrend(*d.usage, trendRange, ox, oy); break;
    case UI_PAGE_CLOCK:  uiDrawClock(ox, oy); break;
    case UI_PAGE_AQUARIUM:
      if (d.aquarium) uiDrawAquarium(*d.aquarium, ox, oy);
      break;
    case UI_PAGE_SETTINGS: uiDrawSettings(*d.settings, ox, oy); break;
    case UI_PAGE_NOTICE: uiDrawNotice(*d.notice, ox, oy); break;
    case UI_PAGE_HEALTH:  uiDrawHealth(*d.health, ox, oy); break;
    default:
      uiDrawWeatherCard(card, *d.weather, *d.moon, *d.air, *d.forecast, d.hasAir, ox, oy);
      break;
  }
}

void uiRender(const UiData& d) {
  uiBeginFrame();

  bool vaxis = pagerVerticalAxis();
  int off = (int)lroundf(pagerOffset());
  int page = pagerPage();
  int card = pagerCard();
  int trendRange = pagerTrendRange();

  if (vaxis && uiPageHasVertical(page)) {
    if (page == UI_PAGE_WEATHER) {
      uiDrawWeatherCard(card, *d.weather, *d.moon, *d.air, *d.forecast, d.hasAir, 0, off);
      // Endless carousel: the neighbour in the gap wraps at the ends.
      if (off < 0)
        uiDrawWeatherCard(uiCardNext(card), *d.weather, *d.moon, *d.air, *d.forecast,
                          d.hasAir, 0, off + PAGE_H);
      else if (off > 0)
        uiDrawWeatherCard(uiCardPrev(card), *d.weather, *d.moon, *d.air, *d.forecast,
                          d.hasAir, 0, off - PAGE_H);
    } else {
      uiDrawTrend(*d.usage, trendRange, 0, off);
      if (off < 0) uiDrawTrend(*d.usage, uiVerticalNext(page, trendRange, +1), 0, off + PAGE_H);
      else if (off > 0) uiDrawTrend(*d.usage, uiVerticalNext(page, trendRange, -1), 0, off - PAGE_H);
    }
  } else {
    drawPage(page, card, trendRange, off, 0, d);
    if (off < 0)      drawPage(uiPageNext(page), card, trendRange, off + PAGE_W, 0, d);
    else if (off > 0) drawPage(uiPagePrev(page), card, trendRange, off - PAGE_W, 0, d);
  }

  uiDrawPageDots(page);
  if (page == UI_PAGE_WEATHER)      uiDrawCardDots(card, UI_WC_COUNT);
  else if (page == UI_PAGE_TREND)   uiDrawCardDots(trendRange, 2);
}
