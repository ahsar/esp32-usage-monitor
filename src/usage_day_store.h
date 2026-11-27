#pragma once
#include <stdint.h>

// Persistence for the seven-day usage buckets. Loop-task only (LittleFS), like
// trend_store/settings_store. The file is tiny and written atomically through a
// temp file so a power loss cannot leave half a day log behind.
bool usageDayStoreRestore(uint32_t nowEpoch, int tzOffsetMin);
bool usageDayStoreSave(uint32_t nowEpoch, int tzOffsetMin);
void usageDayStoreClear();
