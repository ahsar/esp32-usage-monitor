#pragma once
// Pure helpers for the seven-day usage history: local-day bucketing and the
// little /usage-day.txt format. Kept hardware-free so the aggregation and file
// format are covered by the native tests.
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

constexpr int USAGE_DAY_COUNT = 7;
// A polling gap above this marks the affected day as incomplete. The normal
// idle cadence is three minutes, so fifteen minutes is comfortably above it.
constexpr uint32_t USAGE_DAY_GAP_SEC = 15 * 60;
constexpr uint8_t USAGE_DAY_FLAG_GAP      = 1u;
constexpr uint8_t USAGE_DAY_FLAG_OBSERVED = 2u;
constexpr uint8_t USAGE_DAY_FLAG_MASK     = USAGE_DAY_FLAG_GAP | USAGE_DAY_FLAG_OBSERVED;

constexpr const char* USAGE_DAY_STORE_MAGIC = "esp32-usage-day 1";

// Local calendar day index for the firmware's fixed-offset timezone. Using
// int64_t keeps the arithmetic correct for negative offsets and dates before
// 1970, even though the device itself only runs with a modern clock.
inline uint32_t usageLocalDayIndex(uint32_t epoch, int tzOffsetMin) {
  int64_t sec = (int64_t)epoch + (int64_t)tzOffsetMin * 60;
  if (sec < 0) return 0;
  return (uint32_t)(sec / 86400);
}

// 1970-01-01 was Thursday (0 = Sunday, matching the RTC and UI).
inline int usageWeekdayFromDayIndex(uint32_t dayIndex) {
  return (int)(((uint64_t)dayIndex + 4u) % 7u);
}

struct UsageDayMeta {
  int      tzOffsetMin;
  uint32_t lastEpoch;
  uint64_t lastWeeklyUsed;
  uint32_t today;
};

struct UsageDayRecord {
  uint32_t dayIndex;
  uint64_t usedMicroCents;
  uint16_t samples;
  uint8_t  flags;
};

// "tz,lastEpoch,lastWeeklyUsed,today" into out. Returns length, or 0 on overflow.
inline int usageDayMetaLine(const UsageDayMeta& m, char* out, size_t cap) {
  int n = snprintf(out, cap, "%d,%lu,%llu,%lu", m.tzOffsetMin,
                   (unsigned long)m.lastEpoch,
                   (unsigned long long)m.lastWeeklyUsed,
                   (unsigned long)m.today);
  return (n > 0 && (size_t)n < cap) ? n : 0;
}

inline bool usageDayParseMeta(const char* line, UsageDayMeta& out) {
  if (!line || !line[0]) return false;
  int tz = 0;
  unsigned long epoch = 0, today = 0;
  unsigned long long used = 0;
  int usedChars = 0;
  if (sscanf(line, "%d,%lu,%llu,%lu%n", &tz, &epoch, &used, &today, &usedChars) != 4)
    return false;
  if (line[usedChars] != '\0') return false;
  if (tz < -960 || tz > 960 || epoch == 0 || today == 0) return false;
  out.tzOffsetMin   = tz;
  out.lastEpoch     = (uint32_t)epoch;
  out.lastWeeklyUsed = (uint64_t)used;
  out.today         = (uint32_t)today;
  return true;
}

// "dayIndex,used,samples,flags" into out. Returns length, or 0 on overflow.
inline int usageDayRecordLine(const UsageDayRecord& r, char* out, size_t cap) {
  int n = snprintf(out, cap, "%lu,%llu,%u,%u", (unsigned long)r.dayIndex,
                   (unsigned long long)r.usedMicroCents,
                   (unsigned)r.samples, (unsigned)r.flags);
  return (n > 0 && (size_t)n < cap) ? n : 0;
}

inline bool usageDayParseRecord(const char* line, UsageDayRecord& out) {
  if (!line || !line[0]) return false;
  unsigned long day = 0, samples = 0, flags = 0;
  unsigned long long used = 0;
  int usedChars = 0;
  if (sscanf(line, "%lu,%llu,%lu,%lu%n", &day, &used, &samples, &flags, &usedChars) != 4)
    return false;
  if (line[usedChars] != '\0') return false;
  if (day == 0 || samples > 65535u || flags > USAGE_DAY_FLAG_MASK) return false;
  out.dayIndex      = (uint32_t)day;
  out.usedMicroCents = (uint64_t)used;
  out.samples       = (uint16_t)samples;
  out.flags         = (uint8_t)flags;
  return true;
}
