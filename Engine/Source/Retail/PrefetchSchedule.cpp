#include "Engine/Source/Retail/PrefetchSchedule.h"

namespace Retail {

uint64_t PrefetchSchedule::Request(uint32_t key, uint64_t nowMs) {
    bool runs = !this->m_waiting && this->m_running && this->m_runningKey == key && this->IsCurrent(this->m_runningGeneration);
    if ((this->m_waiting && this->m_key == key) || runs) {
        return this->m_generation;
    }
    this->m_waiting = true;
    this->m_key = key;
    this->m_requestedAt = nowMs;
    return ++this->m_generation;
}

PrefetchSchedule::Due PrefetchSchedule::Next(uint64_t nowMs) {
    Due due;
    if (!this->m_waiting) {
        return due;
    }
    uint64_t rested = nowMs > this->m_requestedAt ? nowMs - this->m_requestedAt : 0;
    if (rested < this->m_restMs) {
        due.kind = Due::Kind::Wait;
        due.waitMs = this->m_restMs - rested;
        return due;
    }
    this->m_waiting = false;
    this->m_running = true;
    this->m_runningKey = this->m_key;
    this->m_runningGeneration = this->m_generation;
    due.kind = Due::Kind::Run;
    due.key = this->m_key;
    due.generation = this->m_generation;
    return due;
}

void PrefetchSchedule::Finished(uint64_t generation) {
    if (!this->m_running || generation != this->m_runningGeneration) {
        return;
    }
    this->m_running = false;
    if (this->IsCurrent(generation)) {
        this->m_ready[this->m_readyNext] = this->m_runningKey;
        this->m_readyNext = (this->m_readyNext + 1) % PREFETCH_READY_KEPT;
    }
}

PrefetchSchedule::State PrefetchSchedule::StateOf(uint32_t key) const {
    if (!key) {
        return State::Idle;
    }
    for (uint32_t ready : this->m_ready) {
        if (ready == key) {
            return State::Ready;
        }
    }
    bool running = this->m_running && this->m_runningKey == key && this->IsCurrent(this->m_runningGeneration);
    return (this->m_waiting && this->m_key == key) || running ? State::Pending : State::Idle;
}

bool PrefetchSchedule::IsCurrent(uint64_t generation) const {
    return generation == this->m_generation;
}

void PrefetchSchedule::Cancel() {
    this->m_waiting = false;
    this->m_generation++;
}

}
