#pragma once
#include "data_types.h"

// Seven local-day spend buckets derived from the console's cumulative weekly
// meter. The RAM state is hardware-free; usage_day_store.cpp owns LittleFS.
//
// The weekly meter only resets once a week, so its positive deltas are a much
// better daily source than the five-hour rolling meter. A drop is treated as a
// weekly reset and the new value becomes that interval's spend. Long offline
// gaps stay visible as incomplete/missing days instead of pretending to be $0.
struct UsageDaySnapshot {
  UsageWeek week;
  bool      hasLast;
  uint32_t  lastEpoch;
  uint64_t  lastWeeklyUsed;
  int       tzOffsetMin;
};

void usageDayReset();

// Restore a validated snapshot. `today` is the current local day; older records
// are placed into the current seven-day window and missing days stay empty.
void usageDayRestore(const UsageDaySnapshot& snapshot, uint32_t today);

// Ingest one successful usage poll. Returns false for an invalid/out-of-order
// sample. A timezone change starts a fresh history and accepts the new baseline.
bool usageDayPush(uint32_t epoch, int tzOffsetMin, uint64_t weeklyUsedMicroCents);

// Roll the seven-day window when the wall clock crosses midnight even if no
// usage poll arrived. Returns true when the visible week changed.
bool usageDayAdvance(uint32_t epoch, int tzOffsetMin);

const UsageDaySnapshot& usageDaySnapshot();
const UsageWeek& usageDayWeek();
