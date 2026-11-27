#include "usage_day.h"
#include "util/usage_day_util.h"
#include <string.h>

static UsageDaySnapshot s_state;

static void clearWeek(UsageWeek& week, uint32_t today) {
  memset(&week, 0, sizeof(week));
  week.valid = true;
  week.today = today;
  for (int i = 0; i < USAGE_DAY_COUNT; i++) {
    uint32_t offset = (uint32_t)(USAGE_DAY_COUNT - 1 - i);
    week.days[i].dayIndex = today >= offset ? today - offset : 0;
  }
}

static UsageDay& todaySlot(UsageWeek& week) {
  return week.days[USAGE_DAY_COUNT - 1];
}

void usageDayReset() {
  memset(&s_state, 0, sizeof(s_state));
}

void usageDayRestore(const UsageDaySnapshot& snapshot, uint32_t today) {
  usageDayReset();
  if (!snapshot.week.valid || snapshot.tzOffsetMin < -960 || snapshot.tzOffsetMin > 960)
    return;

  // Write directly into the static state instead of keeping a second full week
  // on the stack: this runs early in setup(), where the Arduino task is already
  // carrying display/audio/BLE initialisation frames.
  clearWeek(s_state.week, today);
  const uint32_t oldest = today >= (USAGE_DAY_COUNT - 1) ? today - (USAGE_DAY_COUNT - 1) : 0;
  for (int i = 0; i < USAGE_DAY_COUNT; i++) {
    const UsageDay& src = snapshot.week.days[i];
    if (!src.dayIndex || src.dayIndex < oldest || src.dayIndex > today) continue;
    s_state.week.days[src.dayIndex - oldest] = src;
  }

  s_state.tzOffsetMin = snapshot.tzOffsetMin;
  s_state.hasLast = snapshot.hasLast && snapshot.lastEpoch != 0;
  s_state.lastEpoch = snapshot.lastEpoch;
  s_state.lastWeeklyUsed = snapshot.lastWeeklyUsed;
}

bool usageDayPush(uint32_t epoch, int tzOffsetMin, uint64_t weeklyUsedMicroCents) {
  if (!epoch || tzOffsetMin < -960 || tzOffsetMin > 960) return false;
  const uint32_t day = usageLocalDayIndex(epoch, tzOffsetMin);
  if (!day) return false;

  if (!s_state.week.valid) {
    s_state.tzOffsetMin = tzOffsetMin;
    clearWeek(s_state.week, day);
  } else if (s_state.tzOffsetMin != tzOffsetMin) {
    // Local-day boundaries changed. Keeping the old buckets would silently
    // redefine history, so start clean rather than mixing two timezones.
    usageDayReset();
    s_state.tzOffsetMin = tzOffsetMin;
    clearWeek(s_state.week, day);
  }

  if (!s_state.hasLast) {
    s_state.hasLast = true;
    s_state.lastEpoch = epoch;
    s_state.lastWeeklyUsed = weeklyUsedMicroCents;
    UsageDay& slot = todaySlot(s_state.week);
    slot.dayIndex = day;
    slot.observed = false;  // pre-baseline spend is unknowable
    slot.gap = true;
    if (slot.samples < 65535u) slot.samples++;
    return true;
  }

  // A small backwards NTP correction inside one day is harmless; an older
  // sample must not subtract spend or move the window backwards.
  if (epoch < s_state.lastEpoch) return false;

  const uint32_t lastDay = usageLocalDayIndex(s_state.lastEpoch, tzOffsetMin);
  if (day < lastDay) return false;

  const bool weeklyReset = weeklyUsedMicroCents < s_state.lastWeeklyUsed;
  const uint64_t delta = weeklyReset ? weeklyUsedMicroCents
                             : weeklyUsedMicroCents - s_state.lastWeeklyUsed;
  const uint32_t gapSec = epoch - s_state.lastEpoch;
  const bool longGap = gapSec > USAGE_DAY_GAP_SEC;
  bool currentGap = false;

  if (day > s_state.week.today) {
    const uint32_t shift = day - s_state.week.today;
    // The delta spans local midnight, so its exact split between yesterday and
    // today is unknowable. Mark both days partial even for a normal two-minute
    // polling interval rather than silently crediting all of it to today.
    currentGap = true;
    if (shift >= (uint32_t)USAGE_DAY_COUNT) {
      clearWeek(s_state.week, day);
    } else {
      todaySlot(s_state.week).gap = true;
      memmove(&s_state.week.days[0], &s_state.week.days[shift],
              (USAGE_DAY_COUNT - (int)shift) * sizeof(UsageDay));
      for (int i = USAGE_DAY_COUNT - (int)shift; i < USAGE_DAY_COUNT; i++) {
        memset(&s_state.week.days[i], 0, sizeof(UsageDay));
        uint32_t offset = (uint32_t)(USAGE_DAY_COUNT - 1 - i);
        s_state.week.days[i].dayIndex = day >= offset ? day - offset : 0;
      }
      s_state.week.today = day;
    }
  } else {
    currentGap = longGap || weeklyReset;
  }

  UsageDay& slot = todaySlot(s_state.week);
  slot.dayIndex = day;
  slot.observed = true;
  if (currentGap) slot.gap = true;
  slot.usedMicroCents += delta;
  if (slot.samples < 65535u) slot.samples++;

  s_state.lastEpoch = epoch;
  s_state.lastWeeklyUsed = weeklyUsedMicroCents;
  return true;
}

bool usageDayAdvance(uint32_t epoch, int tzOffsetMin) {
  if (!epoch || !s_state.week.valid || s_state.tzOffsetMin != tzOffsetMin) return false;
  const uint32_t day = usageLocalDayIndex(epoch, tzOffsetMin);
  if (day <= s_state.week.today) return false;

  const uint32_t shift = day - s_state.week.today;
  if (shift >= (uint32_t)USAGE_DAY_COUNT) {
    clearWeek(s_state.week, day);
  } else {
    todaySlot(s_state.week).gap = true; // yesterday ended without a closing sample
    memmove(&s_state.week.days[0], &s_state.week.days[shift],
            (USAGE_DAY_COUNT - (int)shift) * sizeof(UsageDay));
    for (int i = USAGE_DAY_COUNT - (int)shift; i < USAGE_DAY_COUNT; i++) {
      memset(&s_state.week.days[i], 0, sizeof(UsageDay));
      uint32_t offset = (uint32_t)(USAGE_DAY_COUNT - 1 - i);
      s_state.week.days[i].dayIndex = day >= offset ? day - offset : 0;
    }
    s_state.week.today = day;
  }
  todaySlot(s_state.week).gap = true; // no observation yet on the new day
  return true;
}

const UsageDaySnapshot& usageDaySnapshot() { return s_state; }
const UsageWeek& usageDayWeek() { return s_state.week; }
