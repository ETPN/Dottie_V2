#pragma once

#include <cstdint>

#include "BuzzerSequencer.h"

class BuzzerAudio {
public:
    void begin();
    void play(SoundEvent ev);
    void update(uint32_t nowMs, bool enabled);
    bool isPlaying() const { return sequencer_.isBusy() || lastFreqHz_ != 0; }

private:
    static constexpr uint8_t kBuzzerChannel = 2;
    static constexpr uint32_t kDefaultFreqHz = 2000;
    static constexpr uint8_t kResolutionBits = 8;

    BuzzerSequencer sequencer_;
    bool ready_ = false;
    uint16_t lastFreqHz_ = 0;
#ifdef DOTTIE_BOARD_S3_185
    float phase_ = 0.0f;
#endif
};
