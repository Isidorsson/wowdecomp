#ifndef WOW_SOURCE_DEVSTREAMSPINNER_H
#define WOW_SOURCE_DEVSTREAMSPINNER_H

#include <cstdint>

// A spinning circle above the screen center while changed files wait to be streamed in, then how many were.

// How many changed files wait; called every frame, only a change reaches the interface.
void DevStreamSpinnerWaiting(uint32_t count);

// A batch of count files was handled: says so for a moment, then fades.
void DevStreamSpinnerDone(uint32_t count);

#endif
