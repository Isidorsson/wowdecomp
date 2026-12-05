#include "Engine/Source/Retail/PrefetchSchedule.h"
#include "Tools/Tests/Check.h"

using Retail::PrefetchSchedule;
using Kind = Retail::PrefetchSchedule::Due::Kind;

TEST(PrefetchesWaitUntilTheSelectionHasRested) {
    PrefetchSchedule schedule(200);
    CHECK(schedule.Next(0).kind == Kind::Idle);

    uint64_t generation = schedule.Request(145747, 1000);
    PrefetchSchedule::Due due = schedule.Next(1050);
    CHECK(due.kind == Kind::Wait && due.waitMs == 150);

    due = schedule.Next(1200);
    CHECK(due.kind == Kind::Run && due.key == 145747 && due.generation == generation);
    CHECK(schedule.IsCurrent(generation));
    CHECK(schedule.Next(5000).kind == Kind::Idle);   // Taken: it runs once.
}

TEST(RapidSelectionsPrefetchOnlyTheLastRow) {
    PrefetchSchedule schedule(200);
    uint64_t first = schedule.Request(1, 0);
    uint64_t second = schedule.Request(2, 100);
    uint64_t third = schedule.Request(3, 250);
    CHECK(first != second && second != third);

    PrefetchSchedule::Due due = schedule.Next(300);
    CHECK(due.kind == Kind::Wait && due.waitMs == 150);   // Rests from the last selection.
    due = schedule.Next(450);
    CHECK(due.kind == Kind::Run && due.key == 3 && due.generation == third);
    CHECK(!schedule.IsCurrent(first) && !schedule.IsCurrent(second));
}

TEST(ANewSelectionMakesTheRunningPrefetchStale) {
    PrefetchSchedule schedule(200);
    schedule.Request(1, 0);
    PrefetchSchedule::Due running = schedule.Next(200);
    CHECK(running.kind == Kind::Run && schedule.IsCurrent(running.generation));

    uint64_t next = schedule.Request(2, 300);
    CHECK(!schedule.IsCurrent(running.generation));
    CHECK(schedule.IsCurrent(next));
    CHECK(schedule.Next(500).key == 2);
}

TEST(ReselectingTheWaitingRowKeepsItsRest) {
    PrefetchSchedule schedule(200);
    uint64_t generation = schedule.Request(7, 0);
    CHECK(schedule.Request(7, 150) == generation);
    PrefetchSchedule::Due due = schedule.Next(200);
    CHECK(due.kind == Kind::Run && due.key == 7);

    // While it runs, selecting it again keeps the job; once finished, it is a new request.
    CHECK(schedule.Request(7, 300) == generation);
    schedule.Finished(generation);
    CHECK(schedule.Request(7, 350) != generation);
    CHECK(schedule.Next(400).kind == Kind::Wait);
}

TEST(CancellingDropsTheWaitingRequestAndStopsTheRunningOne) {
    PrefetchSchedule schedule(200);
    schedule.Request(1, 0);
    PrefetchSchedule::Due running = schedule.Next(200);
    uint64_t waiting = schedule.Request(2, 250);
    schedule.Cancel();
    CHECK(!schedule.IsCurrent(running.generation) && !schedule.IsCurrent(waiting));
    CHECK(schedule.Next(1000).kind == Kind::Idle);
}

using State = Retail::PrefetchSchedule::State;

// The browser loads a preview only once its display is prepared, so the main thread reads from the caches.
TEST(APrefetchIsPendingUntilItsJobFinishes) {
    PrefetchSchedule schedule(200);
    CHECK(schedule.StateOf(5) == State::Idle);
    schedule.Request(5, 0);
    CHECK(schedule.StateOf(5) == State::Pending);
    PrefetchSchedule::Due running = schedule.Next(200);
    CHECK(schedule.StateOf(5) == State::Pending);
    schedule.Finished(running.generation);
    CHECK(schedule.StateOf(5) == State::Ready);
    CHECK(schedule.StateOf(6) == State::Idle);
}

TEST(AStaleJobIsNotReady) {
    PrefetchSchedule schedule(200);
    schedule.Request(5, 0);
    PrefetchSchedule::Due running = schedule.Next(200);
    schedule.Request(6, 300);
    CHECK(schedule.StateOf(5) == State::Idle);   // Replaced: a preview of it would load cold.
    schedule.Finished(running.generation);
    CHECK(schedule.StateOf(5) == State::Idle && schedule.StateOf(6) == State::Pending);
}

TEST(RequestingTheRunningDisplayKeepsItsJob) {
    PrefetchSchedule schedule(200);
    uint64_t generation = schedule.Request(5, 0);
    PrefetchSchedule::Due running = schedule.Next(200);
    CHECK(schedule.Request(5, 250) == generation && schedule.IsCurrent(running.generation));
    CHECK(schedule.Next(1000).kind == Kind::Idle);
    schedule.Finished(running.generation);
    CHECK(schedule.StateOf(5) == State::Ready);
}

TEST(OnlyTheLatestReadyDisplaysAreKept) {
    PrefetchSchedule schedule(200);
    uint64_t now = 0;
    for (uint32_t key = 1; key <= Retail::PREFETCH_READY_KEPT + 1; key++) {
        schedule.Request(key, now);
        now += 200;
        schedule.Finished(schedule.Next(now).generation);
    }
    CHECK(schedule.StateOf(1) == State::Idle);
    CHECK(schedule.StateOf(2) == State::Ready && schedule.StateOf(Retail::PREFETCH_READY_KEPT + 1) == State::Ready);
}
