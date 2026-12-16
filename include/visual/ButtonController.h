#pragma once

#include <cstdint>

enum class ButtonAction : uint8_t {
    None = 0,
    ShortPress,
    DoublePress,
    QuadPress,
    LongPress,
    AuxShortPress,
    AuxLongPress
};

class ButtonController {
public:
    void reset(bool modePressed, bool auxPressed, uint32_t nowMs);
    ButtonAction update(bool modePressed, bool auxPressed, uint32_t nowMs);

private:
    struct SinglePinState {
        bool lastRaw = false;
        bool stable = false;
        uint32_t lastDebounceMs = 0;
        uint32_t pressStartMs = 0;
        bool longFired = false;
    };

    SinglePinState mode_{};
    SinglePinState aux_{};
    uint8_t clickCount_ = 0;
    uint32_t lastReleaseMs_ = 0;
};
