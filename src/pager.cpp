#include "pager.h"
#include "ui_model.h"
#include "hw/input.h"
#include "hw/display.h"
#include <Arduino.h>
#include <stdlib.h>

static const int PAGE_W = HW_W;
static const int PAGE_H = HW_H;

static int  s_page = UI_PAGE_WEATHER;
static int  s_card = UI_WC_NOW;
static int  s_trendRange = 0;

static bool s_touchActive = false;
static int  s_tx0 = 0, s_ty0 = 0;
static int  s_dragAxis = 0;          // 0 none, 1 horizontal, 2 vertical
static float s_off = 0.0f;           // current drag/animation offset in px
static uint32_t s_touchDownMs = 0;

static bool s_animating = false;
static bool s_animAxisV = false;
static int  s_animDir = 0;           // +1 next, -1 prev, 0 snap back
static float s_animFrom = 0.0f, s_animTo = 0.0f;
static uint32_t s_animStart = 0;
static const uint32_t ANIM_MS = 170;

static bool s_swallowTouch = false;

// The agent screens' axis (see pagerSetAgentMode): while it is on, the
// horizontal gesture steps session cards and never touches s_page/s_card.
static bool s_agentMode = false;
static int  s_agentSteps = 0;

void pagerInit() {
  s_page = UI_PAGE_WEATHER;
  s_card = UI_WC_NOW;
  s_trendRange = 0;
  s_off = 0.0f;
  s_animating = false;
  s_touchActive = false;
  s_swallowTouch = false;
  s_dragAxis = 0;
  s_agentMode = false;
  s_agentSteps = 0;
}

int   pagerPage()      { return s_page; }
int   pagerCard()      { return s_card; }
int   pagerTrendRange(){ return s_trendRange; }
float pagerOffset()    { return s_off; }
bool  pagerAnimating() { return s_animating; }

bool pagerVerticalAxis() {
  return s_animating ? s_animAxisV : (s_dragAxis == 2);
}

void pagerSwallowNextTap() { s_swallowTouch = true; }

void pagerSetPage(int page) { s_page = page; }
void pagerSetCard(int card) { s_card = card; }
void pagerSetTrendRange(int range) { s_trendRange = range ? 1 : 0; }
void pagerCancelAnim() { s_animating = false; s_off = 0.0f; }

static void startAnim(bool vertical, float from, float to, int dir) {
  s_animating = true;
  s_animAxisV = vertical;
  s_animDir = dir;
  s_animFrom = from;
  s_animTo = to;
  s_animStart = millis();
}

static void commitAnim() {
  // Endless carousel: the ends wrap rather than clamp, matching pagerStep() and
  // the neighbour ui_compose() draws during the slide.
  if (s_animDir > 0) {
    if (s_animAxisV) {
      if (s_page == UI_PAGE_WEATHER) s_card = uiCardNext(s_card);
      else                          s_trendRange = uiVerticalNext(s_page, s_trendRange, +1);
    } else s_page = uiPageNext(s_page);
  } else if (s_animDir < 0) {
    if (s_animAxisV) {
      if (s_page == UI_PAGE_WEATHER) s_card = uiCardPrev(s_card);
      else                          s_trendRange = uiVerticalNext(s_page, s_trendRange, -1);
    } else s_page = uiPagePrev(s_page);
  }
  s_off = 0;
  s_animating = false;
  s_animDir = 0;
}

// Drag offset for one axis, capped at exactly one page: past the end of the
// strip the far-end neighbour parks at the edge instead of scrolling away, so
// the offset can never point at a tile ui_compose() has nothing to draw for.
static float clampToPage(int delta, int page) {
  if (delta >  page) return (float)page;
  if (delta < -page) return (float)-page;
  return (float)delta;
}

void pagerAdvance() {
  pagerStep(1);
}

void pagerStep(int dir) {
  if (dir == 0) return;
  if (s_page == UI_PAGE_WEATHER) {
    s_card = (dir > 0) ? uiCardNext(s_card) : uiCardPrev(s_card);
  } else if (s_page == UI_PAGE_TREND) {
    s_trendRange = uiVerticalNext(s_page, s_trendRange, dir > 0 ? +1 : -1);
  } else {
    s_page = (dir > 0) ? uiPageNext(s_page) : uiPagePrev(s_page);
  }
}

void pagerPageStep(int dir) {
  if (dir == 0) return;
  // A press landing on an in-flight commit (swipe or an earlier press) must
  // finish it first, otherwise the pending change is dropped — same rule as a
  // new touch in pagerUpdate().
  if (s_animating) commitAnim();
  // No bounds check: the page axis is an endless carousel, so the last page
  // steps into the first (and vice versa) exactly like the swipe does.
  startAnim(false, 0.0f, dir > 0 ? -(float)PAGE_W : (float)PAGE_W, dir);
}

void pagerSetAgentMode(bool on) {
  if (on == s_agentMode) return;
  s_agentMode = on;
  // Leaving the mode drops any half-finished gesture: the next one belongs to the
  // page axis, and a touch origin captured under the old rules would read as a
  // huge swipe on the release.
  s_touchActive = false;
  s_dragAxis    = 0;
  s_swallowTouch = false;
  s_off         = 0.0f;
  s_animating   = false;
  s_agentSteps  = 0;
}

int pagerTakeAgentStep() {
  int d = s_agentSteps;
  s_agentSteps = 0;
  return d;
}

// How far a finger travels before the card changes. There is no slide animation
// to watch here (the agent screens are full-panel, drawn over the pager), so the
// step is ratcheted *during* the drag — one card per this many logical px — and
// the gesture answers immediately instead of waiting for the release. That is
// also why the release only has to deal with taps.
static const int AGENT_STEP_PX = 34;

static bool agentUpdate(const HwTouch& tp) {
  int steps0 = s_agentSteps;

  // Same rule as the page axis: a tap that only woke the screen must not also
  // step a card. A drag clears the swallow (it is a real gesture).
  if (s_swallowTouch && !tp.down && !tp.justReleased) s_swallowTouch = false;

  if (tp.justPressed) {
    s_touchActive = true;
    s_tx0 = tp.x;
    s_ty0 = tp.y;
  }

  if (s_touchActive && tp.down) {
    int dx = tp.x - s_tx0;
    if (abs(dx) >= AGENT_STEP_PX) {
      // Content follows the finger, like every other axis: dragging left brings
      // the next card in.
      s_agentSteps += (dx < 0) ? 1 : -1;
      s_tx0 += (dx < 0) ? -AGENT_STEP_PX : AGENT_STEP_PX;
      s_swallowTouch = false;
    }
  }

  if (s_touchActive && tp.justReleased) {
    s_touchActive = false;
    bool swallowTap = s_swallowTouch;
    s_swallowTouch = false;
    bool tap = abs(tp.x - s_tx0) < 8 && abs(tp.y - s_ty0) < 8;
    // A tap steps to the next card, exactly like pagerAdvance() on the Weather
    // page: the agent screens are a card stack, and this is the axis they own.
    if (!swallowTap && tap && s_agentSteps == steps0) s_agentSteps += 1;
  }

  return s_agentSteps != steps0;
}

bool pagerUpdate() {
  int  pg0   = s_page;
  int  wc0   = s_card;
  int  tr0   = s_trendRange;
  float off0 = s_off;
  bool anim0 = s_animating;

  const HwTouch& tp = hwTouch();
  uint32_t now = millis();

  // The agent screens own the horizontal axis while they are up; the page/card
  // state underneath is untouched, so dismissing them lands exactly where the
  // user left the pager.
  if (s_agentMode) return agentUpdate(tp);

  // A tap that woke the screen must not also page — but a *drag* that woke it
  // should still scroll, so the swallow only survives while the gesture is
  // still an undecided tap (cleared as soon as an axis locks below).
  //
  // `justReleased` is exempt: the release frame is the one that *consumes* the
  // swallow (see swallowTap below), so clearing it here first would make every
  // swallowed tap page after all. The clause only exists to drop a swallow left
  // behind when the touch ended without a release reaching us.
  if (s_swallowTouch && !tp.down && !tp.justReleased) s_swallowTouch = false;

  if (tp.justPressed) {
    // A new touch landing on an in-flight commit used to silently cancel it
    // (the pending card/page change was dropped). Finish it first instead.
    if (s_animating) commitAnim();
    s_touchActive = true;
    s_tx0 = tp.x; s_ty0 = tp.y;
    s_dragAxis = 0;
    s_touchDownMs = now;
    s_off = 0;
  }

  if (s_touchActive && tp.down) {
    int dx = tp.x - s_tx0;
    int dy = tp.y - s_ty0;
    if (s_dragAxis == 0 && (abs(dx) > 8 || abs(dy) > 8))
      s_dragAxis = (abs(dy) > abs(dx)) ? 2 : 1;
    if (s_dragAxis != 0) s_swallowTouch = false;   // real drag → not a wake tap

    // Neither axis resists at its ends any more: the strip is endless, so a
    // drag past the last page keeps following the finger and ui_compose()
    // paints the wrapped neighbour into the gap (see clampToPage for the cap).
    if (s_dragAxis == 1) {
      s_off = clampToPage(dx, PAGE_W);
    } else if (s_dragAxis == 2 && uiPageHasVertical(s_page)) {
      s_off = clampToPage(dy, PAGE_H);
    } else {
      s_off = 0;
    }
  }

  if (s_touchActive && tp.justReleased) {
    s_touchActive = false;
    bool swallowTap = s_swallowTouch;   // still set → it was a wake tap
    s_swallowTouch = false;
    bool vertical = (s_dragAxis == 2) && uiPageHasVertical(s_page);
    int swipeThresh = 38;
    int dir = 0;

    if (s_dragAxis == 0 || (abs((int)s_off) < 8 && now - s_touchDownMs < 350)) {
      if (!swallowTap) pagerAdvance();   // wake tap: don't also page
      s_off = 0;
    } else if (s_dragAxis == 2 && !vertical) {
      s_off = 0;                     // vertical on non-weather pages: nothing
    } else if (s_off <= -swipeThresh) {
      dir = 1;
    } else if (s_off >= swipeThresh) {
      dir = -1;
    }

    // No "no neighbour" cancellation: both axes wrap, so a swipe past either
    // end commits to the far-end page/card like any other swipe.
    float size = vertical ? PAGE_H : PAGE_W;
    float target = (dir > 0) ? -size : (dir < 0 ? size : 0.0f);
    startAnim(vertical, s_off, target, dir);
    s_dragAxis = 0;
  }

  if (s_animating) {
    float t = (float)(now - s_animStart) / (float)ANIM_MS;
    if (t >= 1.0f) {
      commitAnim();
    } else {
      if (t < 0) t = 0;
      t = t * t * (3.0f - 2.0f * t);     // smoothstep
      s_off = s_animFrom + (s_animTo - s_animFrom) * t;
    }
  }

  return (s_page != pg0) || (s_card != wc0) || (s_trendRange != tr0) ||
         (s_off != off0) || (s_animating != anim0);
}
