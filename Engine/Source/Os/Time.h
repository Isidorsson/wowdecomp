#ifndef ENGINE_SOURCE_OS_TIME_H
#define ENGINE_SOURCE_OS_TIME_H

#include <cstdint>
#include "Engine/Source/Os/TimeManager.h"

float OsGetAsyncTimeSec();
void OsGetTimeStamp(char* buffer, uint32_t size);
int32_t OsGetTimeZone();
// Sleeps until OsGetAsyncTimeClocks() reaches a value, to a few microseconds. For the main thread only.
void OsSleepUntil(uint64_t clocks);
void OsTimeStartup(OsTimeManager::TimingMethod method);
void OsTimeShutdown();

#endif
