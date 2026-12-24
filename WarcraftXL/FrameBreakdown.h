#pragma once

// Stutter breakdown (x64 only, off unless WXL_FRAME_BREAKDOWN=1): times the named sections of each frame on the main thread and,
// whenever a frame takes kSlowFrameMs or more, writes to Logs/FrameStutter.log which sections took
// the time, plus notes about slow single items (a server message, a file). Plain text, no tools.
//
//   wxl::frame::Scope scope("Net.Message");  // times a section until the end of the C++ scope
//   wxl::frame::Note("server message 0x0A9 12.3 ms");
//   wxl::frame::Present();                    // once per frame, after the frame is shown
//
// Sections are counted on the main thread only (the thread that presents frames). A section
// already open further up (recursion) is not counted twice.

#if defined(WOWDECOMP_ARCH_64)

#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <thread>

namespace wxl::frame {
    constexpr double   kSlowFrameMs   = 25.0; // a frame this long or longer is written out (WXL_FRAME_SLOW_MS overrides)
    constexpr double   kShowSectionMs = 1.0;  // sections shorter than this are left out of a report
    constexpr uint32_t kMaxSections   = 256;
    constexpr uint32_t kHotEvery      = 8;    // hot sections (WXL_FRAME_HOT) are timed one frame in this many
    constexpr uint32_t kMaxOpen       = 64;
    constexpr uint32_t kMaxNotes      = 12;
    constexpr uint32_t kMaxReports    = 10000; // per launch, so a broken session cannot fill the disk
    constexpr double   kAverageMs     = 5000.0; // an AVERAGE report of all frames this often
    constexpr double   kShowAverageMs = 0.1;    // sections below this (per frame) are left out of it
    constexpr double   kSlowFactor    = 1.35;   // a frame this many times the last average is "slow" (SLOW FRAMES lines)

    inline double NowMs() {
        using namespace std::chrono;
        return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
    }

    struct Section {
        const char* name;
        double      ms;
        uint32_t    count;
        uint32_t    depth; // shallowest nesting it was seen at this frame
    };

    class Scope;

    struct State {
        bool            known = false;
        bool            off   = false; // without WXL_FRAME_BREAKDOWN=1: never started, every timer point a no-op
        std::thread::id mainThread;
        double          frameStart = 0.0;
        double          slowMs     = kSlowFrameMs;
        Section         sections[kMaxSections];
        uint32_t        sectionCount = 0;
        Scope*          open[kMaxOpen];
        uint32_t        openCount = 0;
        char            notes[kMaxNotes][160];
        uint32_t        noteCount = 0;
        uint32_t        droppedNotes = 0;
        uint32_t        reports = 0;
        FILE*           file = nullptr;
        bool            fileTried = false;
        // The average of every frame over kAverageMs, written whatever the frame times were, so a
        // steady low frame rate (no single slow frame) still shows where the time goes.
        Section         avgSections[kMaxSections];
        uint32_t        avgSectionCount = 0;
        uint32_t        avgFrames = 0;
        double          avgFrameMs = 0.0;
        double          avgStart = 0.0;
        // Things counted per frame (Count()), averaged in the AVERAGE block.
        const char*     countNames[96];
        double          countValues[96];
        uint32_t        countCount = 0;
        uint32_t        droppedSections = 0; // sections left out because kMaxSections was reached
        uint32_t        frameNumber = 0;
        bool            hot = false;         // this frame times the hot sections
        // The slow frames only (kSlowFactor times the previous AVERAGE or more), averaged the same
        // way, so the AVERAGE block can show which sections grow in the frames that make the lows.
        Section         slowSections[kMaxSections];
        uint32_t        slowSectionCount = 0;
        uint32_t        slowFrames = 0;
        double          slowFrameMs = 0.0;
        double          slowThreshold = 0.0; // 0 until the first AVERAGE
    };

    inline State& S() {
        static State s;
        return s;
    }

    inline bool OnMain() {
        State& s = S();
        return s.known && std::this_thread::get_id() == s.mainThread;
    }

    inline bool SameName(const char* a, const char* b) {
        return a == b || std::strcmp(a, b) == 0;
    }

    // Adds @p ms of section @p name, seen at nesting @p depth, to this frame.
    inline void Account(State& s, const char* name, uint32_t depth, double ms, uint32_t times = 1) {
        // Names are string literals, so the same name nearly always has the same address: look by
        // address first (cheap, this runs thousands of times a frame), by text only if not found.
        for (uint32_t i = 0; i < s.sectionCount; i++) {
            Section& sec = s.sections[i];
            if (sec.name == name) {
                sec.ms += ms;
                sec.count += times;
                if (depth < sec.depth) {
                    sec.depth = depth;
                }
                return;
            }
        }
        for (uint32_t i = 0; i < s.sectionCount; i++) {
            Section& sec = s.sections[i];
            if (SameName(sec.name, name)) {
                sec.ms += ms;
                sec.count += times;
                if (depth < sec.depth) {
                    sec.depth = depth;
                }
                return;
            }
        }
        if (s.sectionCount < kMaxSections) {
            s.sections[s.sectionCount++] = Section{name, ms, times, depth};
        } else {
            s.droppedSections++;
        }
    }

    class Scope {
    public:
        struct Idle {};
        explicit Scope(Idle) {}
        explicit Scope(const char* name) {
            State& s = S();
            if (!OnMain() || s.openCount >= kMaxOpen) {
                return;
            }
            for (uint32_t i = 0; i < s.openCount; i++) {
                if (s.open[i]->name_ == name) { // recursion reaches the same literal
                    return; // already being timed further up
                }
            }
            name_  = name;
            depth_ = s.openCount;
            start_ = NowMs();
            s.open[s.openCount++] = this;
        }

        ~Scope() {
            End();
        }

        // Ends the section early (it must be the innermost one open).
        void End() {
            if (!name_) {
                return;
            }
            State& s = S();
            if (s.openCount > 0) {
                s.openCount--;
            }
            Account(s, name_, depth_, NowMs() - start_);
            name_ = nullptr;
        }

        Scope(const Scope&)            = delete;
        Scope& operator=(const Scope&) = delete;

        // Present() splits a section still open at the frame's end: the part so far counts in
        // this frame, the rest in the next.
        const char* name_  = nullptr;
        uint32_t    depth_ = 0;
        double      start_ = 0.0;
    };

    // A section run hundreds of times a frame: timed one frame in kHotEvery only, and counted
    // kHotEvery times over, so its average stays right while the other frames pay nothing.
    class HotScope {
    public:
        explicit HotScope(const char* name) {
            State& s = S();
            if (!s.hot || !OnMain() || s.openCount >= kMaxOpen) {
                return;
            }
            for (uint32_t i = 0; i < s.openCount; i++) {
                if (s.open[i]->name_ == name) {
                    return;
                }
            }
            scope_.name_  = name;
            scope_.depth_ = s.openCount;
            scope_.start_ = NowMs();
            s.open[s.openCount++] = &scope_;
        }
        ~HotScope() {
            End();
        }
        void End() {
            if (!scope_.name_) {
                return;
            }
            State& s = S();
            if (s.openCount > 0) {
                s.openCount--;
            }
            const char* name = scope_.name_;
            scope_.name_     = nullptr;
            Account(s, name, scope_.depth_, (NowMs() - scope_.start_) * kHotEvery, kHotEvery);
        }
        HotScope(const HotScope&)            = delete;
        HotScope& operator=(const HotScope&) = delete;

    private:
        Scope scope_{Scope::Idle{}};
    };

    // Adds @p value to a per-frame count shown, averaged, in the AVERAGE block (main thread only).
    inline void Count(const char* name, double value) {
        State& s = S();
        if (!OnMain()) {
            return;
        }
        for (uint32_t i = 0; i < s.countCount; i++) {
            if (s.countNames[i] == name) {
                s.countValues[i] += value;
                return;
            }
        }
        if (s.countCount < 96) {
            s.countNames[s.countCount] = name;
            s.countValues[s.countCount++] = value;
        }
    }

    // A short note about one slow item in this frame (main thread only).
    inline void Note(const char* format, ...) {
        State& s = S();
        if (!OnMain()) {
            return;
        }
        if (s.noteCount >= kMaxNotes) {
            s.droppedNotes++;
            return;
        }
        va_list args;
        va_start(args, format);
        std::vsnprintf(s.notes[s.noteCount], sizeof(s.notes[0]), format, args);
        va_end(args);
        s.noteCount++;
    }

    inline bool OpenFile(State& s) {
        if (!s.fileTried) {
            s.fileTried = true;
            s.file = std::fopen("Logs\\FrameStutter.log", "w");
            if (s.file) {
                std::fprintf(s.file,
                    "# Frames that took %.0f ms or more, and what the main thread spent them on.\n"
                    "# Indented lines are parts of the line above. 'not labelled' = time in no named section.\n"
                    "# AVERAGE blocks: every frame of the last %.0f seconds averaged, in ms per frame.\n",
                    s.slowMs, kAverageMs / 1000.0);
            }
        }
        if (!s.file || s.reports >= kMaxReports) {
            return false;
        }
        s.reports++;
        return true;
    }

    inline void WriteTime(State& s) {
        auto now = std::chrono::system_clock::now();
        std::time_t secs = std::chrono::system_clock::to_time_t(now);
        int msPart = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
        std::tm local{};
        localtime_s(&local, &secs);
        std::fprintf(s.file, "\n%02d:%02d:%02d.%03d  ", local.tm_hour, local.tm_min, local.tm_sec, msPart);
    }

    // Adds this frame's sections to a running sum (all frames, or the slow ones).
    inline void AddSections(State& s, Section* sums, uint32_t& sumCount) {
        for (uint32_t i = 0; i < s.sectionCount; i++) {
            const Section& sec = s.sections[i];
            bool found = false;
            for (uint32_t j = 0; j < sumCount; j++) {
                Section& avg = sums[j];
                if (SameName(avg.name, sec.name)) {
                    avg.ms += sec.ms;
                    avg.count += sec.count;
                    if (sec.depth < avg.depth) {
                        avg.depth = sec.depth;
                    }
                    found = true;
                    break;
                }
            }
            if (!found && sumCount < kMaxSections) {
                sums[sumCount++] = sec;
            }
        }
    }

    // Adds this frame's sections to the running average (and to the slow frames' one when slow).
    inline void AddToAverage(State& s, double frameMs) {
        AddSections(s, s.avgSections, s.avgSectionCount);
        s.avgFrames++;
        s.avgFrameMs += frameMs;
        if (s.slowThreshold > 0.0 && frameMs >= s.slowThreshold) {
            AddSections(s, s.slowSections, s.slowSectionCount);
            s.slowFrames++;
            s.slowFrameMs += frameMs;
        }
    }

    // The slow frames against all frames: each section's ms a frame in both, largest growth first.
    inline void WriteSlowFrames(State& s) {
        const double frames = static_cast<double>(s.avgFrames);
        if (!s.slowFrames || s.avgFrames == 0) {
            return;
        }
        const double slow = static_cast<double>(s.slowFrames);
        std::fprintf(s.file, "  SLOW FRAMES: %u of %u (%.1f%%) took %.2f ms or more, %.2f ms on average; sections that grew (all frames -> slow frames, ms):\n",
            s.slowFrames, s.avgFrames, 100.0 * slow / frames, s.slowThreshold, s.slowFrameMs / slow);
        uint32_t order[kMaxSections];
        double growth[kMaxSections];
        uint32_t n = 0;
        for (uint32_t i = 0; i < s.slowSectionCount; i++) {
            const Section& sl = s.slowSections[i];
            double all = 0.0;
            for (uint32_t j = 0; j < s.avgSectionCount; j++) {
                if (SameName(s.avgSections[j].name, sl.name)) {
                    all = s.avgSections[j].ms / frames;
                    break;
                }
            }
            const double g = sl.ms / slow - all;
            if (g >= kShowAverageMs) {
                growth[n] = g;
                order[n++] = i;
            }
        }
        for (uint32_t a = 1; a < n; a++) { // largest growth first (few entries)
            for (uint32_t b = a; b > 0 && growth[b] > growth[b - 1]; b--) {
                const double tg = growth[b]; growth[b] = growth[b - 1]; growth[b - 1] = tg;
                const uint32_t to = order[b]; order[b] = order[b - 1]; order[b - 1] = to;
            }
        }
        for (uint32_t k = 0; k < n; k++) {
            const Section& sl = s.slowSections[order[k]];
            std::fprintf(s.file, "    %-34s %7.2f -> %7.2f  (+%.2f)\n", sl.name, sl.ms / slow - growth[k], sl.ms / slow, growth[k]);
        }
    }

    inline void WriteAverage(State& s, double spanMs) {
        if (s.avgFrames && OpenFile(s)) {
            const double frames = static_cast<double>(s.avgFrames);
            const double perFrame = s.avgFrameMs / frames;
            WriteTime(s);
            std::fprintf(s.file, "AVERAGE of %u frames over %.1f s: %.2f ms a frame (%.0f fps)\n",
                s.avgFrames, spanMs / 1000.0, perFrame, perFrame > 0.0 ? 1000.0 / perFrame : 0.0);
            double topLevel = 0.0;
            for (uint32_t i = 0; i < s.avgSectionCount; i++) {
                const Section& sec = s.avgSections[i];
                if (sec.depth == 0) {
                    topLevel += sec.ms / frames;
                }
                if (sec.ms / frames < kShowAverageMs) {
                    continue;
                }
                const uint32_t indent = sec.depth > 8 ? 8 : sec.depth;
                std::fprintf(s.file, "  %*s%-34s %7.2f ms", static_cast<int>(indent * 2), "", sec.name, sec.ms / frames);
                if (sec.count > s.avgFrames) {
                    std::fprintf(s.file, "  (%.0f times a frame)", sec.count / frames);
                }
                std::fprintf(s.file, "\n");
            }
            if (perFrame - topLevel >= kShowAverageMs) {
                std::fprintf(s.file, "  %-34s %7.2f ms\n", "not labelled", perFrame - topLevel);
            }
            for (uint32_t i = 0; i < s.countCount; i++) {
                std::fprintf(s.file, "  count: %-27s %7.1f a frame\n", s.countNames[i], s.countValues[i] / frames);
            }
            if (s.droppedSections) {
                std::fprintf(s.file, "  note: %u section timings were left out (too many sections)\n", s.droppedSections);
            }
            WriteSlowFrames(s);
            std::fflush(s.file);
        }
        if (s.avgFrames) {
            s.slowThreshold = (s.avgFrameMs / static_cast<double>(s.avgFrames)) * kSlowFactor;
        }
        s.slowSectionCount = 0;
        s.slowFrames = 0;
        s.slowFrameMs = 0.0;
        s.droppedSections = 0;
        s.countCount = 0;
        s.avgSectionCount = 0;
        s.avgFrames = 0;
        s.avgFrameMs = 0.0;
    }

    inline void WriteReport(State& s, double frameMs) {
        if (!OpenFile(s)) {
            return;
        }
        WriteTime(s);

        double topLevel = 0.0;
        for (uint32_t i = 0; i < s.sectionCount; i++) {
            if (s.sections[i].depth == 0) {
                topLevel += s.sections[i].ms;
            }
        }

        std::fprintf(s.file, "frame %.1f ms\n", frameMs);
        // Sections in the order they first ran this frame, indented by how deep they sat.
        for (uint32_t i = 0; i < s.sectionCount; i++) {
            const Section& sec = s.sections[i];
            if (sec.ms < kShowSectionMs) {
                continue;
            }
            const uint32_t indent = sec.depth > 8 ? 8 : sec.depth;
            std::fprintf(s.file, "  %*s%-34s %7.1f ms", static_cast<int>(indent * 2), "", sec.name, sec.ms);
            if (sec.count > 1) {
                std::fprintf(s.file, "  (%u times)", sec.count);
            }
            std::fprintf(s.file, "\n");
        }
        const double rest = frameMs - topLevel;
        if (rest >= kShowSectionMs) {
            std::fprintf(s.file, "  %-34s %7.1f ms\n", "not labelled", rest);
        }
        for (uint32_t i = 0; i < s.noteCount; i++) {
            std::fprintf(s.file, "  note: %s\n", s.notes[i]);
        }
        if (s.droppedNotes) {
            std::fprintf(s.file, "  note: ... and %u more slow items\n", s.droppedNotes);
        }
        std::fflush(s.file);
    }

    // The frame boundary: call once per frame, on the thread that shows frames, after showing it.
    // Stage 1.5: called once a frame with the frame's sections and counts (FrameRecord.cpp).
    using RowHook = void (*)(const State& s, double frameMs);
    inline RowHook& FrameRowHook() {
        static RowHook hook = nullptr;
        return hook;
    }

    inline void Present() {
        State& s = S();
        if (s.off) {
            return;
        }
        const double now = NowMs();
        if (!s.known) {
            // Stage 9: WXL_FRAME_BREAKDOWN=0 leaves the breakdown unstarted (no FrameStutter.log);
            // OnMain() then stays false, so every section, count and note returns at once.
            // Off unless asked for: WXL_FRAME_BREAKDOWN=1, or WXL_FRAME_RECORD=1 which needs it.
            const auto wanted = [](const char* name) {
                char on[8];
                size_t onGot = 0;
                return getenv_s(&onGot, on, sizeof(on), name) == 0 && onGot > 0 && on[0] == '1';
            };
            if (!wanted("WXL_FRAME_BREAKDOWN") && !wanted("WXL_FRAME_RECORD")) {
                s.off = true;
                return;
            }
            s.known      = true;
            s.mainThread = std::this_thread::get_id();
            s.frameStart = now;
            s.avgStart   = now;
            char value[32];
            size_t got = 0;
            if (getenv_s(&got, value, sizeof(value), "WXL_FRAME_SLOW_MS") == 0 && got > 0) {
                const double ms = std::atof(value);
                if (ms > 0.0) {
                    s.slowMs = ms;
                }
            }
            return;
        }
        if (std::this_thread::get_id() != s.mainThread) {
            return;
        }
        const double frameMs = now - s.frameStart;
        for (uint32_t i = 0; i < s.openCount; i++) {
            Scope* open = s.open[i];
            Account(s, open->name_, open->depth_, now - open->start_);
            open->start_ = now;
        }
        if (RowHook hook = FrameRowHook()) {
            hook(s, frameMs);
        }
        if (frameMs >= s.slowMs) {
            WriteReport(s, frameMs);
        }
        // Frames of a second or more (loading, the window in the background) would swamp the average.
        if (frameMs < 1000.0) {
            AddToAverage(s, frameMs);
        }
        if (now - s.avgStart >= kAverageMs) {
            WriteAverage(s, now - s.avgStart);
            s.avgStart = now;
        }
        s.frameStart   = now;
        s.hot          = (++s.frameNumber % kHotEvery) == 0;
        s.sectionCount = 0;
        s.noteCount    = 0;
        s.droppedNotes = 0;
    }
}

#define WXL_FRAME_CONCAT_(a, b) a##b
#define WXL_FRAME_CONCAT(a, b)  WXL_FRAME_CONCAT_(a, b)
#define WXL_FRAME_SCOPE(name)   const ::wxl::frame::Scope WXL_FRAME_CONCAT(wxl_frame_scope_, __LINE__)(name)
#define WXL_FRAME_HOT(name)     const ::wxl::frame::HotScope WXL_FRAME_CONCAT(wxl_frame_hot_, __LINE__)(name)
#define WXL_FRAME_HOT_VAR(var, name) ::wxl::frame::HotScope var(name)
#define WXL_FRAME_SCOPE_VAR(var, name) ::wxl::frame::Scope var(name)
#define WXL_FRAME_ENABLED 1

#else

#define WXL_FRAME_SCOPE(name) static_cast<void>(0)
#define WXL_FRAME_HOT(name) static_cast<void>(0)
#define WXL_FRAME_HOT_VAR(var, name) static_cast<void>(0)
#define WXL_FRAME_SCOPE_VAR(var, name) static_cast<void>(0)
#define WXL_FRAME_ENABLED 0

#endif
