#include "BuzzerSequencer.h"

void BuzzerSequencer::pushNote(uint16_t freqHz, uint16_t durationMs) {
    if (count_ >= kCapacity || durationMs == 0) {
        return;
    }
    queue_[tail_] = Note{freqHz, durationMs};
    tail_ = (tail_ + 1u) % kCapacity;
    ++count_;
}

void BuzzerSequencer::enqueue(SoundEvent ev) {
    switch (ev) {
        case SoundEvent::None:
            break;
        case SoundEvent::Boot:
            pushNote(523u, 70u);
            pushNote(659u, 70u);
            pushNote(784u, 110u);
            break;
        case SoundEvent::HardBrake:
            pushNote(880u, 75u);
            pushNote(587u, 110u);
            break;
        case SoundEvent::HardAccel:
            pushNote(440u, 60u);
            pushNote(660u, 90u);
            break;
        case SoundEvent::ModeClick:
            pushNote(1200u, 25u);
            break;
        case SoundEvent::CalibrateOk:
            pushNote(659u, 70u);
            pushNote(988u, 120u);
            break;
        case SoundEvent::DtcAlert:
            pushNote(880u, 85u);
            pushNote(698u, 85u);
            pushNote(880u, 110u);
            break;
        case SoundEvent::DtcCleared:
            pushNote(523u, 60u);
            pushNote(659u, 60u);
            pushNote(1046u, 120u);
            break;
    }
}

uint16_t BuzzerSequencer::tick(uint32_t nowMs, bool muted) {
    if (active_) {
        const uint32_t elapsed = static_cast<uint32_t>(nowMs - noteStartMs_);
        if (elapsed >= currentNote_.durationMs) {
            active_ = false;
        }
    }

    if (!active_ && count_ > 0u) {
        currentNote_ = queue_[head_];
        head_ = (head_ + 1u) % kCapacity;
        --count_;
        noteStartMs_ = nowMs;
        active_ = true;
    }

    if (muted || !active_) {
        return 0u;
    }
    return currentNote_.freqHz;
}

bool BuzzerSequencer::isBusy() const {
    return active_ || count_ > 0u;
}
