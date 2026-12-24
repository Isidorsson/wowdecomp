#include <cstdint>
#include <windows.h>
#include "Engine/Source/Os/Time.h"
#include "Engine/Source/Os/TimeManager.h"

// VERIFY: de97a1c7 auto
// OFFSET: 0x0086D400
float OsGetAsyncTimeSec() {
    return static_cast<float>(OsGetAsyncTimeMs()) * 0.001f;
}

// VERIFY: b4efc621 auto
// OFFSET: 0x0086D430
void OsTimeStartup(OsTimeManager::TimingMethod method) {
    OsTimeManagerCreate(method);
}

// VERIFY: f2a82140 auto
// OFFSET: 0x0086D440
void OsTimeShutdown() {
    OsTimeManagerDestroy();
}

// Not in the original: Sleep() is late by a millisecond and often more.
void OsSleepUntil(uint64_t clocks) {
    // Null before Windows 10 1803.
    static const HANDLE s_timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE);

    int64_t clocksPerSecond = OsGetAsyncClocksPerSecond();
    // The last millisecond is spun, as the timer can be late too.
    int64_t sleep = static_cast<int64_t>(clocks - OsGetAsyncTimeClocks()) - clocksPerSecond / 1000;

    if (sleep > 0) {
        LARGE_INTEGER due;
        due.QuadPart = -(sleep * 10000000 / clocksPerSecond);

        if (s_timer && SetWaitableTimer(s_timer, &due, 0, nullptr, nullptr, FALSE)) {
            WaitForSingleObject(s_timer, INFINITE);
        } else {
            OsSleep(static_cast<uint32_t>(sleep * 1000 / clocksPerSecond));
        }
    }

    while (static_cast<int64_t>(clocks - OsGetAsyncTimeClocks()) > 0) {
        YieldProcessor();
    }
}
