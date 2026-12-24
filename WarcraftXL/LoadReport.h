#pragma once

// Loading report (x64 only; written only with WXL_LOAD_REPORT=1): what loading costs, by kind of file and by step, written in plain
// text to Logs/LoadStutter.log (the slow-file log; it now keeps every session, newest at the end).
//
//   LOADING SCREEN  one block per loading screen, from shown to gone: how long, how often the screen
//                   was redrawn and the window checked for input, and where the main thread's time went
//   AFTER LOADING   the first 30 s after a loading screen: frame times, spikes and the loading work
//                   still finishing in play
//   STARTUP         when the program drew its first frame and when its startup loading went quiet
//
// Steps measured (each separately):
//   reading         a background reader thread reads a file out of the game archives (disk + unpacking)
//   unpacking       the part of reading spent decompressing (any thread)
//   finishing       the main thread turns a read file into a usable model, building, terrain or texture
//   textures        of finishing: decoding the image, and handing it to the graphics card (create + upload)
//   waiting         the main thread stopped until one file was read
//   reading itself  the main thread read a file directly, not through the background readers

#if defined(WOWDECOMP_ARCH_64)

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <thread>

namespace wxl::load {
    enum Kind : uint32_t {
        kTerrain, kBuilding, kBuildingPart, kModel, kModelSkin, kModelAnim, kTexture, kOther, kKinds
    };

    inline const char* KindName(uint32_t k) {
        static const char* names[kKinds] = {
            "terrain (adt/wdt/wdl)", "building (wmo)", "building part (wmo group)", "model (m2)",
            "model skin (.skin)", "model animation (.anim)", "texture (blp)", "other"
        };
        return k < kKinds ? names[k] : "?";
    }

    inline char Lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

    inline bool EndsWith(const char* s, size_t len, const char* suffix) {
        const size_t n = std::strlen(suffix);
        if (len < n) return false;
        for (size_t i = 0; i < n; i++) {
            if (Lower(s[len - n + i]) != suffix[i]) return false;
        }
        return true;
    }

    inline uint32_t KindOf(const char* name) {
        if (!name || !*name) return kOther;
        const size_t len = std::strlen(name);
        if (EndsWith(name, len, ".adt") || EndsWith(name, len, ".wdt") || EndsWith(name, len, ".wdl")) return kTerrain;
        if (EndsWith(name, len, ".wmo")) {
            // A building part is "<root>_NNN.wmo".
            if (len >= 8 && name[len - 8] == '_' &&
                name[len - 7] >= '0' && name[len - 7] <= '9' &&
                name[len - 6] >= '0' && name[len - 6] <= '9' &&
                name[len - 5] >= '0' && name[len - 5] <= '9') {
                return kBuildingPart;
            }
            return kBuilding;
        }
        if (EndsWith(name, len, ".m2") || EndsWith(name, len, ".mdx") || EndsWith(name, len, ".mdl")) return kModel;
        if (EndsWith(name, len, ".skin")) return kModelSkin;
        if (EndsWith(name, len, ".anim")) return kModelAnim;
        if (EndsWith(name, len, ".blp")) return kTexture;
        return kOther;
    }

    // The report is off unless WXL_LOAD_REPORT=1: then nothing is written and no clock is read (every time below is 0).
    // The per-frame limit on finishing files (PlayBudgetMs, InPlay) works either way.
    inline bool On() {
        static const bool s_on = [] {
            char value[8];
            size_t got = 0;
            return getenv_s(&got, value, sizeof(value), "WXL_LOAD_REPORT") == 0 && got > 0 && value[0] == '1';
        }();
        return s_on;
    }

    inline uint64_t NowNs() {
        if (!On()) return 0;
        using namespace std::chrono;
        return static_cast<uint64_t>(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
    }

    inline double NowMs() { return static_cast<double>(NowNs()) / 1.0e6; }

    // The moment the program's static data was set up: close enough to its launch.
    inline double LaunchMs() {
        static const double s_launch = NowMs();
        return s_launch;
    }

    // Every counter, as plain numbers (a snapshot; a window's figures are now minus its start).
    struct Counters {
        uint64_t readFiles[kKinds] = {};
        uint64_t readBytes[kKinds] = {};
        uint64_t readNs[kKinds] = {};
        uint64_t unpackNs = 0;
        uint64_t finishFiles[kKinds] = {};
        uint64_t finishNs[kKinds] = {};
        uint64_t waits = 0;
        uint64_t waitNs = 0;
        uint64_t mainReads = 0;
        uint64_t mainReadBytes = 0;
        uint64_t mainReadNs = 0;
        uint64_t textures = 0;
        uint64_t texDecodeNs = 0;
        uint64_t texGpuNs = 0;
        uint64_t readerWaitNs = 0;  // a loading screen idle, waiting for the background readers
        uint64_t budgetStops = 0;   // frames whose file finishing stopped at the per-frame limit
    };

    struct Live {
        // Any thread.
        std::atomic<uint64_t> readFiles[kKinds] = {};
        std::atomic<uint64_t> readBytes[kKinds] = {};
        std::atomic<uint64_t> readNs[kKinds] = {};
        std::atomic<uint64_t> unpackNs{0};
        // Main thread only.
        Counters main;
        std::thread::id mainThread;
        bool mainKnown = false;
    };

    inline Live& L() {
        static Live l;
        return l;
    }

    inline Counters Take() {
        Live& l = L();
        Counters c = l.main;
        for (uint32_t k = 0; k < kKinds; k++) {
            c.readFiles[k] = l.readFiles[k].load(std::memory_order_relaxed);
            c.readBytes[k] = l.readBytes[k].load(std::memory_order_relaxed);
            c.readNs[k] = l.readNs[k].load(std::memory_order_relaxed);
        }
        c.unpackNs = l.unpackNs.load(std::memory_order_relaxed);
        return c;
    }

    inline void KnowMain() {
        Live& l = L();
        if (!l.mainKnown) {
            l.mainThread = std::this_thread::get_id();
            l.mainKnown = true;
            LaunchMs();
        }
    }

    inline bool OnMain() {
        Live& l = L();
        return l.mainKnown && std::this_thread::get_id() == l.mainThread;
    }

    // A window of time the report covers (a loading screen, or the 30 s after one).
    struct Window {
        bool     active = false;
        double   startMs = 0.0;
        Counters at;
        double   maxFinishMs = 0.0;
        char     maxFinishName[160] = {};
        double   maxWaitMs = 0.0;
        char     maxWaitName[160] = {};
        // Frames (after loading).
        uint32_t frames = 0;
        double   lastFrameMs = 0.0;
        double   maxFrameMs = 0.0;
        double   frameSumMs = 0.0;
        uint32_t over25 = 0, over50 = 0, over100 = 0;
        double   frameLoadMs = 0.0;   // finishing + waiting this frame
        double   maxFrameLoadMs = 0.0;
        double   firstFrameMs = -1.0; // first frame after the loading screen went away
        // Loading screen.
        uint32_t shown = 0;
        double   lastShownMs = 0.0;
        double   maxShownGapMs = 0.0;
        double   paintMs = 0.0;
        uint32_t inputs = 0;
        double   lastInputMs = 0.0;
        double   maxInputGapMs = 0.0;
    };

    struct Report {
        Window   loading;
        Window   after;
        uint32_t loadingNumber = 0;
        int      inWait = 0;         // inside AsyncFileReadWait / WaitAll: poll calls are not frames
        double   lastPollMs = 0.0;
        double   startupFirstFrameMs = -1.0;
        double   startupLastFinishMs = 0.0;
        bool     startupDone = false;
        FILE*    file = nullptr;
        bool     fileTried = false;
    };

    inline Report& R() {
        static Report r;
        return r;
    }

    inline FILE* File() {
        Report& r = R();
        if (!r.fileTried) {
            r.fileTried = true;
            if (!On()) return nullptr;
            r.file = std::fopen("Logs\\LoadStutter.log", "a");
            if (r.file) {
                std::time_t secs = std::time(nullptr);
                std::tm local{};
                localtime_s(&local, &secs);
                std::fprintf(r.file, "\n######## session started %04d-%02d-%02d %02d:%02d:%02d ########\n",
                             local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
                std::fprintf(r.file, "# time         kind     ms  what (FILE = one file finished, WAIT = game stopped for a file, FRAME = all loading in one frame)\n");
                std::fflush(r.file);
            }
        }
        return r.file;
    }

    inline void Stamp(FILE* f) {
        auto now = std::chrono::system_clock::now();
        std::time_t secs = std::chrono::system_clock::to_time_t(now);
        int msPart = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
        std::tm local{};
        localtime_s(&local, &secs);
        std::fprintf(f, "%02d:%02d:%02d.%03d", local.tm_hour, local.tm_min, local.tm_sec, msPart);
    }

    inline void Copy(char* dst, size_t size, const char* src) {
        if (!src) src = "";
        size_t n = std::strlen(src);
        if (n >= size) n = size - 1;
        std::memcpy(dst, src, n);
        dst[n] = '\0';
    }

    inline double Ms(uint64_t ns) { return static_cast<double>(ns) / 1.0e6; }
    inline double Mb(uint64_t bytes) { return static_cast<double>(bytes) / (1024.0 * 1024.0); }

    inline void Begin(Window& w) {
        w = Window{};
        w.active = true;
        w.startMs = NowMs();
        w.at = Take();
        w.lastShownMs = w.startMs;
        w.lastInputMs = w.startMs;
    }

    // The steps' totals over a window, by kind.
    inline void WriteSteps(FILE* f, const Window& w, double spanMs) {
        const Counters now = Take();
        const Counters& a = w.at;
        uint64_t readFiles = 0, readBytes = 0, readNs = 0, finishFiles = 0, finishNs = 0;
        for (uint32_t k = 0; k < kKinds; k++) {
            readFiles += now.readFiles[k] - a.readFiles[k];
            readBytes += now.readBytes[k] - a.readBytes[k];
            readNs += now.readNs[k] - a.readNs[k];
            finishFiles += now.finishFiles[k] - a.finishFiles[k];
            finishNs += now.finishNs[k] - a.finishNs[k];
        }
        const double finishMs = Ms(finishNs);
        const double waitMs = Ms(now.waitNs - a.waitNs);
        const double mainReadMs = Ms(now.mainReadNs - a.mainReadNs);
        std::fprintf(f, "  main thread: finishing files %.0f ms (%llu files), waiting for single files %.0f ms (%llu times), reading files itself %.0f ms (%llu reads, %.1f MB)",
                     finishMs, static_cast<unsigned long long>(finishFiles), waitMs, static_cast<unsigned long long>(now.waits - a.waits),
                     mainReadMs, static_cast<unsigned long long>(now.mainReads - a.mainReads), Mb(now.mainReadBytes - a.mainReadBytes));
        const double readerWaitMs = Ms(now.readerWaitNs - a.readerWaitNs);
        if (spanMs > 0.0) {
            double rest = spanMs - finishMs - waitMs - mainReadMs - w.paintMs - readerWaitMs;
            if (rest < 0.0) rest = 0.0;
            std::fprintf(f, "; idle waiting for the background readers %.0f ms; redrawing the screen %.0f ms; everything else (preparing the map, server, game setup) %.0f ms (%.0f%% of the time)",
                         readerWaitMs, w.paintMs, rest, 100.0 * rest / spanMs);
        }
        std::fprintf(f, "\n");
        if (now.budgetStops - a.budgetStops) {
            std::fprintf(f, "  frames where finishing files stopped at the per-frame limit (rest left for the next frame): %llu\n",
                         static_cast<unsigned long long>(now.budgetStops - a.budgetStops));
        }
        std::fprintf(f, "  background readers: %llu files, %.1f MB, %.0f ms reading in total (of which unpacking %.0f ms)\n",
                     static_cast<unsigned long long>(readFiles), Mb(readBytes), Ms(readNs), Ms(now.unpackNs - a.unpackNs));
        const uint64_t tex = now.textures - a.textures;
        if (tex) {
            std::fprintf(f, "  textures: %llu finished; decoding %.0f ms, handing to the graphics card (create + upload) %.0f ms\n",
                         static_cast<unsigned long long>(tex), Ms(now.texDecodeNs - a.texDecodeNs), Ms(now.texGpuNs - a.texGpuNs));
        }
        std::fprintf(f, "  by kind of file:  finished  main ms  avg ms | read  MB  reader ms\n");
        for (uint32_t k = 0; k < kKinds; k++) {
            const uint64_t ff = now.finishFiles[k] - a.finishFiles[k];
            const uint64_t rf = now.readFiles[k] - a.readFiles[k];
            if (!ff && !rf) continue;
            const double fm = Ms(now.finishNs[k] - a.finishNs[k]);
            std::fprintf(f, "    %-27s %6llu  %7.0f  %6.2f | %5llu %6.1f  %7.0f\n", KindName(k),
                         static_cast<unsigned long long>(ff), fm, ff ? fm / static_cast<double>(ff) : 0.0,
                         static_cast<unsigned long long>(rf), Mb(now.readBytes[k] - a.readBytes[k]), Ms(now.readNs[k] - a.readNs[k]));
        }
        if (w.maxFinishMs > 0.0) std::fprintf(f, "  slowest single file to finish: %.1f ms  %s\n", w.maxFinishMs, w.maxFinishName);
        if (w.maxWaitMs > 0.0) std::fprintf(f, "  longest wait for one file: %.1f ms  %s\n", w.maxWaitMs, w.maxWaitName);
    }

    // Per-frame limit on finishing files during play (not on a loading screen, not while the game
    // waits for a file): the rest is left for the next frame. WXL_LOAD_BUDGET_MS sets the limit in ms
    // (default 3); 0 turns it off (the original: up to the asyncHandlerTimeout, 100 ms, a frame).
    inline double PlayBudgetMs() {
        static double s_budget = -1.0;
        if (s_budget < 0.0) {
            s_budget = 3.0;
            char value[16];
            size_t got = 0;
            if (getenv_s(&got, value, sizeof(value), "WXL_LOAD_BUDGET_MS") == 0 && got > 0) {
                const double wanted = std::atof(value);
                s_budget = wanted > 0.0 ? wanted : 0.0;
            }
        }
        return s_budget;
    }

    // Finishing files now runs under the per-frame limit (in play, outside any wait).
    inline bool InPlay() {
        Report& r = R();
        return !r.inWait && !r.loading.active;
    }

    inline void BudgetStopped() { L().main.budgetStops++; }

    inline void ReaderWait(uint64_t ns) { L().main.readerWaitNs += ns; }

    inline void EndAfter(const char* why) {
        Report& r = R();
        Window& w = r.after;
        if (!w.active) return;
        w.active = false;
        FILE* f = File();
        if (!f) return;
        const double span = NowMs() - w.startMs;
        Stamp(f);
        std::fprintf(f, "  === AFTER LOADING SCREEN %u: first %.1f s of play (%s) ===\n", r.loadingNumber, span / 1000.0, why);
        if (PlayBudgetMs() > 0.0) {
            std::fprintf(f, "  limit on finishing files per frame: %.1f ms (WXL_LOAD_BUDGET_MS)\n", PlayBudgetMs());
        } else {
            std::fprintf(f, "  limit on finishing files per frame: off (original behaviour, WXL_LOAD_BUDGET_MS=0)\n");
        }
        if (w.firstFrameMs >= 0.0) std::fprintf(f, "  first frame of play %.0f ms after the loading screen went away\n", w.firstFrameMs);
        if (w.frames) {
            std::fprintf(f, "  frames: %u, average %.1f fps (%.2f ms), longest %.1f ms; frames of 25 ms or more: %u, 50 ms or more: %u, 100 ms or more: %u\n",
                         w.frames, 1000.0 * w.frames / w.frameSumMs, w.frameSumMs / w.frames, w.maxFrameMs, w.over25, w.over50, w.over100);
            std::fprintf(f, "  most loading work in one frame (finishing + waiting): %.1f ms\n", w.maxFrameLoadMs);
        }
        WriteSteps(f, w, 0.0);
        std::fflush(f);
    }

    inline void LoadingBegin() {
        KnowMain();
        Report& r = R();
        if (r.loading.active) return;
        EndAfter("cut short by another loading screen");
        r.loadingNumber++;
        Begin(r.loading);
    }

    inline void LoadingEnd() {
        Report& r = R();
        Window& w = r.loading;
        if (!w.active) return;
        w.active = false;
        const double now = NowMs();
        const double span = now - w.startMs;
        if (now - w.lastShownMs > w.maxShownGapMs) w.maxShownGapMs = now - w.lastShownMs;
        if (now - w.lastInputMs > w.maxInputGapMs) w.maxInputGapMs = now - w.lastInputMs;
        if (FILE* f = File()) {
            Stamp(f);
            std::fprintf(f, "  === LOADING SCREEN %u: %.2f s from shown to gone ===\n", r.loadingNumber, span / 1000.0);
            std::fprintf(f, "  screen redrawn %u times (longest gap %.0f ms, %.2f ms per redraw); window checked for input %u times (longest gap %.0f ms)\n",
                         w.shown, w.maxShownGapMs, w.shown ? w.paintMs / w.shown : 0.0, w.inputs, w.maxInputGapMs);
            WriteSteps(f, w, span);
            std::fflush(f);
        }
        Begin(r.after);
        r.lastPollMs = 0.0;
    }

    // The loading screen checked the window for input (it is not frozen).
    inline void LoadingInput() {
        Window& w = R().loading;
        if (!w.active) return;
        const double now = NowMs();
        if (now - w.lastInputMs > w.maxInputGapMs) w.maxInputGapMs = now - w.lastInputMs;
        w.lastInputMs = now;
        w.inputs++;
    }

    // The loading screen was drawn and shown; @p paintMs is what drawing and showing took.
    inline void LoadingShown(double paintMs) {
        Window& w = R().loading;
        if (!w.active) return;
        const double now = NowMs();
        if (now - w.lastShownMs > w.maxShownGapMs) w.maxShownGapMs = now - w.lastShownMs;
        w.lastShownMs = now;
        w.shown++;
        w.paintMs += paintMs;
    }

    // Reader thread: one file read out of the archives.
    inline void Read(const char* name, uint32_t bytes, uint64_t ns) {
        if (!On()) return;
        Live& l = L();
        const uint32_t k = KindOf(name);
        l.readFiles[k].fetch_add(1, std::memory_order_relaxed);
        l.readBytes[k].fetch_add(bytes, std::memory_order_relaxed);
        l.readNs[k].fetch_add(ns, std::memory_order_relaxed);
    }

    // Any thread: one block decompressed.
    inline void Unpacked(uint64_t ns) {
        L().unpackNs.fetch_add(ns, std::memory_order_relaxed);
    }

    inline void NoteMax(Window& w, double ms, const char* name, bool wait) {
        if (!w.active) return;
        if (wait) {
            if (ms > w.maxWaitMs) { w.maxWaitMs = ms; Copy(w.maxWaitName, sizeof(w.maxWaitName), name); }
        } else {
            if (ms > w.maxFinishMs) { w.maxFinishMs = ms; Copy(w.maxFinishName, sizeof(w.maxFinishName), name); }
        }
        w.frameLoadMs += ms;
    }

    // Main thread: one read file finished (turned into a model, building, terrain or texture).
    inline void Finished(const char* name, uint64_t ns) {
        if (!On()) return;
        Report& r = R();
        Live& l = L();
        const uint32_t k = KindOf(name);
        l.main.finishFiles[k]++;
        l.main.finishNs[k] += ns;
        r.startupLastFinishMs = NowMs();
        NoteMax(r.loading, Ms(ns), name, false);
        NoteMax(r.after, Ms(ns), name, false);
    }

    // Main thread: stopped until one file was read.
    inline void Waited(const char* name, uint64_t ns) {
        if (!On()) return;
        Report& r = R();
        Live& l = L();
        l.main.waits++;
        l.main.waitNs += ns;
        NoteMax(r.loading, Ms(ns), name, true);
        NoteMax(r.after, Ms(ns), name, true);
    }

    // Main thread: a texture's decode and its hand-over to the graphics card.
    inline void TextureSteps(uint64_t decodeNs, uint64_t gpuNs) {
        Live& l = L();
        l.main.textures++;
        l.main.texDecodeNs += decodeNs;
        l.main.texGpuNs += gpuNs;
    }

    // Times a direct file read; counted when it ran on the main thread.
    struct MainReadScope {
        uint64_t start;
        uint32_t bytes;
        explicit MainReadScope(uint32_t count) : start(NowNs()), bytes(count) {}
        ~MainReadScope() {
            if (!OnMain()) return;
            Live& l = L();
            l.main.mainReads++;
            l.main.mainReadBytes += bytes;
            l.main.mainReadNs += NowNs() - start;
        }
    };

    struct WaitScope {
        WaitScope() { R().inWait++; }
        ~WaitScope() { R().inWait--; }
    };

    // Main thread, once a frame (the file poll), outside the loading screen's own loops.
    inline void Frame() {
        KnowMain();
        Report& r = R();
        if (r.inWait || r.loading.active) return;
        const double now = NowMs();
        if (r.startupFirstFrameMs < 0.0) {
            r.startupFirstFrameMs = now;
            r.startupLastFinishMs = now;
        }
        if (!r.startupDone && r.loadingNumber == 0 && now - r.startupLastFinishMs >= 1000.0) {
            r.startupDone = true;
            if (FILE* f = File()) {
                Stamp(f);
                std::fprintf(f, "  === STARTUP: first frame %.2f s after launch; startup loading went quiet %.2f s after launch ===\n",
                             (r.startupFirstFrameMs - LaunchMs()) / 1000.0, (r.startupLastFinishMs - LaunchMs()) / 1000.0);
                std::fflush(f);
            }
        }
        Window& w = r.after;
        if (!w.active) return;
        if (w.firstFrameMs < 0.0) {
            w.firstFrameMs = now - w.startMs;
        } else if (r.lastPollMs > 0.0) {
            const double ms = now - r.lastPollMs;
            w.frames++;
            w.frameSumMs += ms;
            if (ms > w.maxFrameMs) w.maxFrameMs = ms;
            if (ms >= 25.0) w.over25++;
            if (ms >= 50.0) w.over50++;
            if (ms >= 100.0) w.over100++;
        }
        if (w.frameLoadMs > w.maxFrameLoadMs) w.maxFrameLoadMs = w.frameLoadMs;
        w.frameLoadMs = 0.0;
        r.lastPollMs = now;
        if (now - w.startMs >= 30000.0) EndAfter("30 s");
    }
}

#define WXL_LOAD_ENABLED 1

#else

#define WXL_LOAD_ENABLED 0

#endif
