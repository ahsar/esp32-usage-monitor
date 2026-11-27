#include "usage_day_store.h"
#include "usage_day.h"
#include "storage.h"
#include "util/usage_day_util.h"
#include "util/time_util.h"
#include <LittleFS.h>
#include <Arduino.h>
#include <string.h>
#include <stdarg.h>

static const char* USAGE_DAY_PATH = "/usage-day.txt";
static const char* USAGE_DAY_TMP  = "/usage-day.txt.tmp";

static bool readLine(File& f, char* out, size_t cap) {
  if (!cap) return false;
  size_t n = f.readBytesUntil('\n', out, cap - 1);
  out[n] = '\0';
  while (n > 0 && (out[n - 1] == '\r' || out[n - 1] == ' ')) out[--n] = '\0';
  return n > 0;
}

static bool appendf(char* buf, size_t cap, size_t& used, const char* fmt, ...) {
  if (used >= cap) return false;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf + used, cap - used, fmt, ap);
  va_end(ap);
  if (n <= 0 || (size_t)n >= cap - used) return false;
  used += (size_t)n;
  return true;
}

bool usageDayStoreRestore(uint32_t nowEpoch, int tzOffsetMin) {
  usageDayReset();
  if (nowEpoch < CLOCK_VALID_MIN) return false;

  File f = LittleFS.open(USAGE_DAY_PATH, "r");
  if (!f) return false;

  // Restore runs inside setup(); keep its scratch off the setup task's stack.
  static char line[128];
  if (!readLine(f, line, sizeof(line)) || strcmp(line, USAGE_DAY_STORE_MAGIC)) {
    f.close();
    return false;
  }

  UsageDayMeta meta;
  if (!readLine(f, line, sizeof(line)) || !usageDayParseMeta(line, meta) ||
      meta.tzOffsetMin != tzOffsetMin) {
    f.close();
    return false;
  }

  const uint32_t today = usageLocalDayIndex(nowEpoch, tzOffsetMin);
  if (!today || meta.today > today || today - meta.today >= (uint32_t)USAGE_DAY_COUNT) {
    f.close();
    return false;
  }

  static UsageDaySnapshot snapshot;
  memset(&snapshot, 0, sizeof(snapshot));
  snapshot.week.valid = true;
  snapshot.week.today = meta.today;
  snapshot.hasLast = meta.lastEpoch >= CLOCK_VALID_MIN;
  snapshot.lastEpoch = meta.lastEpoch > nowEpoch ? nowEpoch : meta.lastEpoch;
  snapshot.lastWeeklyUsed = meta.lastWeeklyUsed;
  snapshot.tzOffsetMin = meta.tzOffsetMin;

  const uint32_t oldest = meta.today >= (USAGE_DAY_COUNT - 1)
                              ? meta.today - (USAGE_DAY_COUNT - 1) : 0;
  int restored = 0;
  while (restored < USAGE_DAY_COUNT && f.available()) {
    if (!readLine(f, line, sizeof(line))) break;
    UsageDayRecord record;
    if (!usageDayParseRecord(line, record)) break; // keep a valid prefix
    if (record.dayIndex > meta.today || record.dayIndex < oldest) continue;
    UsageDay& day = snapshot.week.days[record.dayIndex - oldest];
    day.dayIndex = record.dayIndex;
    day.usedMicroCents = record.usedMicroCents;
    day.samples = record.samples;
    // v1 files did not carry OBSERVED. A single-sample record is the old
    // baseline-only case; multi-sample days were genuinely observed.
    day.observed = (record.flags & USAGE_DAY_FLAG_OBSERVED) != 0 || record.samples > 1;
    day.gap = (record.flags & USAGE_DAY_FLAG_GAP) != 0;
    restored++;
  }
  f.close();

  usageDayRestore(snapshot, today);
  if (restored) Serial.printf("usage-day: restored %d days from %s\n", restored, USAGE_DAY_PATH);
  return restored > 0;
}

bool usageDayStoreSave(uint32_t nowEpoch, int tzOffsetMin) {
  const UsageDaySnapshot& state = usageDaySnapshot();
  if (!state.week.valid || !state.hasLast || nowEpoch < CLOCK_VALID_MIN ||
      state.tzOffsetMin != tzOffsetMin)
    return false;
  if (!storageMount()) return false;

  // Build and verify the whole tiny file in RAM before touching flash. A short
  // write must leave the previous week intact, just like settings/token stores.
  static char buf[1024];
  size_t used = 0;
  bool ok = appendf(buf, sizeof(buf), used, "%s\n", USAGE_DAY_STORE_MAGIC);
  UsageDayMeta meta;
  meta.tzOffsetMin = tzOffsetMin;
  meta.lastEpoch = state.lastEpoch;
  meta.lastWeeklyUsed = state.lastWeeklyUsed;
  meta.today = state.week.today;
  static char line[128];
  int n = usageDayMetaLine(meta, line, sizeof(line));
  ok = ok && n > 0 && appendf(buf, sizeof(buf), used, "%s\n", line);

  for (int i = 0; ok && i < USAGE_DAY_COUNT; i++) {
    const UsageDay& day = state.week.days[i];
    if (!day.dayIndex || !day.samples) continue;
    UsageDayRecord record;
    record.dayIndex = day.dayIndex;
    record.usedMicroCents = day.usedMicroCents;
    record.samples = day.samples;
    record.flags = (day.gap ? USAGE_DAY_FLAG_GAP : 0) |
                   (day.observed ? USAGE_DAY_FLAG_OBSERVED : 0);
    n = usageDayRecordLine(record, line, sizeof(line));
    ok = n > 0 && appendf(buf, sizeof(buf), used, "%s\n", line);
  }
  if (!ok) return false;

  File f = LittleFS.open(USAGE_DAY_TMP, "w");
  if (!f) return false;
  size_t written = f.write((const uint8_t*)buf, used);
  if (written == used) f.flush();
  ok = written == used && f.size() == used;
  f.close();
  if (!ok) {
    LittleFS.remove(USAGE_DAY_TMP);
    return false;
  }

  if (!LittleFS.rename(USAGE_DAY_TMP, USAGE_DAY_PATH)) {
    LittleFS.remove(USAGE_DAY_PATH);
    if (!LittleFS.rename(USAGE_DAY_TMP, USAGE_DAY_PATH)) {
      LittleFS.remove(USAGE_DAY_TMP);
      return false;
    }
  }
  return true;
}

void usageDayStoreClear() {
  LittleFS.remove(USAGE_DAY_PATH);
  LittleFS.remove(USAGE_DAY_TMP);
}
