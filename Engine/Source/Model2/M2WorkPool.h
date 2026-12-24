#ifndef ENGINE_SOURCE_MODEL2_M2WORKPOOL_H
#define ENGINE_SOURCE_MODEL2_M2WORKPOOL_H

// Not in the original (x64 only): a few long-lived helper threads for work that the original does
// on the main thread (model work, particles, ground tests, culling tests). The main thread works
// alongside them and waits for the rest. Only one batch runs at a time: a batch asked for while
// another is out (a nested one, or one from a helper) runs on the asking thread alone.
//
//   Run(total, func, ctx)    func(0..total-1, ctx) on all threads; returns when all are done
//   Kick(total, func, ctx)   starts a batch on the helpers and returns at once (false: one is out,
//                            nothing started); Join() later helps with what is left and waits
//
// Helpers spin a short while after a batch (the next one often follows within microseconds), then
// sleep until woken. A batch is done when its jobs are counted done, not when every helper has
// checked in, so a helper that wakes late never holds the main thread up.

#if defined(WOWDECOMP_ARCH_64)

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <thread>
#include <immintrin.h>

// The Windows wait-on-address calls (the client is C++17: no std::atomic::wait).
extern "C" int __stdcall WaitOnAddress(volatile void* address, void* compare, size_t size, unsigned long ms);
extern "C" void __stdcall WakeByAddressAll(void* address);
#pragma comment(lib, "Synchronization.lib")

namespace M2WorkPool {
    // Threads used in all, the main thread included: WXL_WORKERS (or the older WXL_PARTICLE_THREADS),
    // 1 to 16 (1: no helpers, everything on the main thread as the original); else the cores less one, 2 to 8.
    inline int Threads() {
        static int s_threads = -1;
        if (s_threads < 0) {
            char value[16];
            size_t got = 0;
            if ((getenv_s(&got, value, sizeof(value), "WXL_WORKERS") == 0 && got > 0) ||
                (getenv_s(&got, value, sizeof(value), "WXL_PARTICLE_THREADS") == 0 && got > 0)) {
                const int wanted = std::atoi(value);
                s_threads = wanted < 1 ? 1 : (wanted > 16 ? 16 : wanted);
            } else {
                // Physical cores, not hardware threads: a helper on the main thread's sibling slows it down.
                const int cores = static_cast<int>(std::thread::hardware_concurrency()) / 2;
                const int wanted = cores - 1;
                s_threads = wanted < 2 ? 2 : (wanted > 8 ? 8 : wanted);
            }
        }
        return s_threads;
    }

    typedef void (*JobFunc)(uint32_t index, void* context);

    // What the pool did since the last TakeStats (nanoseconds, counts), for the frame log.
    struct Stats {
        uint64_t helperBusyNs = 0; // the helpers' time running jobs, all helpers together
        uint64_t mainWorkNs   = 0; // the main thread's time running jobs of a batch it shared
        uint64_t mainWaitNs   = 0; // the main thread's time waiting for helpers to finish a batch
        uint64_t batches      = 0; // batches shared with the helpers
        uint64_t alone        = 0; // batches the asking thread ran alone (one job, or one already out)
        uint64_t jobs         = 0;
        uint64_t helperJobs   = 0;
    };

    inline uint64_t NowNs() {
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }

    class Pool {
    public:
        explicit Pool(int workers) : m_workers(workers) {
            for (int i = 0; i < workers; i++) {
                std::thread([this] { this->Loop(); }).detach();
            }
        }

        // Starts func(0..total-1, context) on the helpers. False (nothing started) when a batch is
        // already out; the caller then does the work itself.
        bool Kick(uint32_t total, JobFunc func, void* context) {
            bool idle = false;
            if (!m_out.compare_exchange_strong(idle, true, std::memory_order_acquire)) {
                return false;
            }
            const uint32_t gen = m_gen.load(std::memory_order_relaxed) + 1;
            // A helper may still be looking for work in the batch before: the cursor leaves that batch first (with no job
            // to take), or the helper could take its next number, now within the new total, as a job of this one.
            m_cursor.store((static_cast<uint64_t>(gen) << 32) | 0xFFFFFFFFu, std::memory_order_seq_cst);
            m_total.store(total, std::memory_order_release);
            m_func    = func;
            m_context = context;
            m_done.store(0, std::memory_order_relaxed);
            m_cursor.store(static_cast<uint64_t>(gen) << 32, std::memory_order_release);
            m_gen.store(gen, std::memory_order_seq_cst);
            if (m_sleepers.load(std::memory_order_seq_cst) > 0) {
                WakeByAddressAll(static_cast<void*>(&m_gen));
            }
            return true;
        }

        // Helps with what is left of the batch Kick started, then waits for the helpers' jobs.
        void Join() {
            const uint32_t gen = m_gen.load(std::memory_order_relaxed);
            const uint64_t t0 = NowNs();
            m_callerJobs = this->Work(gen);
            const uint64_t t1 = NowNs();
            const uint32_t total = m_total.load(std::memory_order_relaxed);
            while (m_done.load(std::memory_order_acquire) < total) {
                _mm_pause();
            }
            const uint64_t t2 = NowNs();
            m_stMainWork.fetch_add(t1 - t0, std::memory_order_relaxed);
            m_stMainWait.fetch_add(t2 - t1, std::memory_order_relaxed);
            m_stBatches.fetch_add(1, std::memory_order_relaxed);
            m_stJobs.fetch_add(total, std::memory_order_relaxed);
            m_out.store(false, std::memory_order_release);
        }

        // The pool's numbers since the last call; resets them.
        Stats TakeStats() {
            Stats out;
            out.helperBusyNs = m_stHelperBusy.exchange(0, std::memory_order_relaxed);
            out.mainWorkNs   = m_stMainWork.exchange(0, std::memory_order_relaxed);
            out.mainWaitNs   = m_stMainWait.exchange(0, std::memory_order_relaxed);
            out.batches      = m_stBatches.exchange(0, std::memory_order_relaxed);
            out.alone        = m_stAlone.exchange(0, std::memory_order_relaxed);
            out.jobs         = m_stJobs.exchange(0, std::memory_order_relaxed);
            out.helperJobs   = m_stHelperJobs.exchange(0, std::memory_order_relaxed);
            return out;
        }

        int Workers() const { return m_workers; }

        // Runs func(0..total-1, context) spread over the helpers and the calling thread; returns when all are done.
        void Run(uint32_t total, JobFunc func, void* context) {
            if (!total) {
                return;
            }
            if (total == 1 || !this->Kick(total, func, context)) {
                for (uint32_t k = 0; k < total; k++) {
                    func(k, context);
                }
                m_callerJobs = total;
                m_stAlone.fetch_add(1, std::memory_order_relaxed);
                return;
            }
            this->Join();
        }

        // The jobs of the last batch the calling thread did itself (Run, Join).
        uint32_t CallerJobs() const { return m_callerJobs; }

        // While held, the helpers spin between batches instead of sleeping, so a batch finds them
        // awake (a sleeping thread takes a while to wake). Held over the world's part of a frame.
        void Hold(bool on) {
            if (on) {
                if (m_hold.exchange(1, std::memory_order_seq_cst) == 0 && m_sleepers.load(std::memory_order_seq_cst) > 0) {
                    WakeByAddressAll(static_cast<void*>(&m_gen));
                }
            } else {
                m_hold.store(0, std::memory_order_seq_cst);
            }
        }

        // WXL_POOL_HOLD=0: helpers always sleep between batches.
        static bool HoldWanted() {
            static int s_wanted = -1;
            if (s_wanted < 0) {
                char   value[8];
                size_t got = 0;
                s_wanted = !(getenv_s(&got, value, sizeof(value), "WXL_POOL_HOLD") == 0 && got > 0 && value[0] == '0');
            }
            return s_wanted != 0;
        }

    private:
        // Takes jobs of batch @p gen until none is left (or another batch has begun).
        uint32_t Work(uint32_t gen) {
            uint64_t cursor = m_cursor.load(std::memory_order_acquire);
            uint32_t did = 0;
            for (;;) {
                if (static_cast<uint32_t>(cursor >> 32) != gen) {
                    return did;
                }
                const uint32_t k = static_cast<uint32_t>(cursor);
                if (k >= m_total.load(std::memory_order_acquire)) {
                    return did;
                }
                if (!m_cursor.compare_exchange_weak(cursor, cursor + 1, std::memory_order_acq_rel)) {
                    continue; // cursor reloaded
                }
                m_func(k, m_context);
                did++;
                m_done.fetch_add(1, std::memory_order_release);
                cursor = m_cursor.load(std::memory_order_acquire);
            }
        }

        void Loop() {
            uint32_t seen = 0;
            for (;;) {
                uint32_t gen = m_gen.load(std::memory_order_acquire);
                if (gen != seen) {
                    seen = gen;
                    const uint64_t t0  = NowNs();
                    const uint32_t did = this->Work(gen);
                    if (did) {
                        m_stHelperBusy.fetch_add(NowNs() - t0, std::memory_order_relaxed);
                        m_stHelperJobs.fetch_add(did, std::memory_order_relaxed);
                    }
                    continue;
                }
                // A short spin: the next batch often comes within microseconds.
                const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(40);
                bool       came  = false;
                for (uint32_t i = 0; !came; i++) {
                    _mm_pause();
                    if (m_gen.load(std::memory_order_acquire) != seen) {
                        came = true;
                    } else if ((i & 63) == 63 && !m_hold.load(std::memory_order_relaxed) && std::chrono::steady_clock::now() >= until) {
                        break;
                    }
                }
                if (came) {
                    continue;
                }
                m_sleepers.fetch_add(1, std::memory_order_seq_cst);
                while (m_gen.load(std::memory_order_seq_cst) == seen && !m_hold.load(std::memory_order_seq_cst)) {
                    uint32_t compare = seen;
                    WaitOnAddress(static_cast<volatile void*>(&m_gen), &compare, sizeof compare, 1000);
                }
                m_sleepers.fetch_sub(1, std::memory_order_seq_cst);
            }
        }

        const int             m_workers;
        alignas(64) std::atomic<uint64_t> m_cursor{0}; // (generation << 32) | next job
        alignas(64) std::atomic<uint32_t> m_done{0};
        alignas(64) std::atomic<uint32_t> m_gen{0};
        std::atomic<int>      m_sleepers{0};
        std::atomic<bool>     m_out{false};
        std::atomic<int>      m_hold{0};
        std::atomic<uint32_t> m_callerJobs{0}; // a batch run alone may be on a helper
        alignas(64) std::atomic<uint64_t> m_stHelperBusy{0};
        std::atomic<uint64_t> m_stHelperJobs{0};
        alignas(64) std::atomic<uint64_t> m_stMainWork{0};
        std::atomic<uint64_t> m_stMainWait{0};
        std::atomic<uint64_t> m_stBatches{0};
        std::atomic<uint64_t> m_stAlone{0};
        std::atomic<uint64_t> m_stJobs{0};
        std::atomic<uint32_t> m_total{0};
        JobFunc               m_func = nullptr;
        void*                 m_context = nullptr;
    };

    // The shared pool, or nullptr when only one thread is wanted.
    inline Pool* Get() {
        static Pool* s_pool = Threads() > 1 ? new Pool(Threads() - 1) : nullptr; // kept for the whole run
        return s_pool;
    }
}

#endif

#endif
