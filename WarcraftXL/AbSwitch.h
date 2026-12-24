#ifndef WARCRAFTXL_ABSWITCH_H
#define WARCRAFTXL_ABSWITCH_H

#include <atomic>

// The in-game A/B switch (WraithEngine): the console variable wxlAB. 0 (default) = the new code,
// 1 = the original code, for the change being tested. "/wb ab" in the WraithBench addon flips it
// every few seconds, so one session measures both without restarting. Read once a frame where
// used; each change checks it next to its own launcher switch.
namespace wxl::ab {
    inline std::atomic<int>& OriginalFlag() {
        static std::atomic<int> s_original{ 0 };
        return s_original;
    }

    inline bool Original() {
        return OriginalFlag().load(std::memory_order_relaxed) != 0;
    }
}

#endif
