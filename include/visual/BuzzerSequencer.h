#pragma once

#include <cstddef>
#include <cstdint>

enum class SoundEvent : uint8_t {
    None = 0,
    Boot,
    HardBrake,
    HardAccel,
    ModeClick,
    CalibrateOk,
    DtcAlert,
    DtcCleared
};

class BuzzerSequencer {
public:
    void enqueue(SoundEvent ev);
    uint16_t tick(uint32_t nowMs, bool muted);
    bool isBusy() const;

private:
    struct Note {
        uint16_t freqHz;
        uint16_t durationMs;
    };

    static constexpr size_t kCapacity = 16;

    void pushNote(uint16_t freqHz, uint16_t durationMs);

    Note queue_[kCapacity]{};
    size_t head_ = 0;
    size_t tail_ = 0;
    size_t count_ = 0;

    bool active_ = false;
    Note currentNote_{0, 0};
    uint32_t noteStartMs_ = 0;
};
