#include "ButtonController.h"

namespace {
constexpr uint32_t kDebounceMs = 30u;
constexpr uint32_t kLongPressMs = 1200u;
constexpr uint32_t kMultiClickWindowMs = 380u;
}

void ButtonController::reset(bool modePressed, bool auxPressed, uint32_t nowMs) {
    mode_ = SinglePinState{};
    mode_.lastRaw = modePressed;
    mode_.stable = modePressed;
    mode_.lastDebounceMs = nowMs;
    mode_.pressStartMs = nowMs;
    mode_.longFired = modePressed;

    aux_ = SinglePinState{};
    aux_.lastRaw = auxPressed;
    aux_.stable = auxPressed;
    aux_.lastDebounceMs = nowMs;
    aux_.pressStartMs = nowMs;
    aux_.longFired = auxPressed;

    clickCount_ = 0;
    lastReleaseMs_ = nowMs;
}

ButtonAction ButtonController::update(bool modePressed, bool auxPressed, uint32_t nowMs) {
    // 1. Primary MODE_BTN
    if (modePressed != mode_.lastRaw) {
        mode_.lastRaw = modePressed;
        mode_.lastDebounceMs = nowMs;
    }
    if ((nowMs - mode_.lastDebounceMs) >= kDebounceMs && modePressed != mode_.stable) {
        mode_.stable = modePressed;
        if (mode_.stable) {
            mode_.pressStartMs = nowMs;
            mode_.longFired = false;
        } else if (!mode_.longFired) {
            ++clickCount_;
            lastReleaseMs_ = nowMs;
            if (clickCount_ >= 4u) {
                clickCount_ = 0;
                return ButtonAction::QuadPress;
            }
        }
    }

    if (mode_.stable && !mode_.longFired && (nowMs - mode_.pressStartMs) >= kLongPressMs) {
        mode_.longFired = true;
        clickCount_ = 0;
        return ButtonAction::LongPress;
    }

    if (!mode_.stable && clickCount_ > 0 && (nowMs - lastReleaseMs_) >= kMultiClickWindowMs) {
        const uint8_t n = clickCount_;
        clickCount_ = 0;
        if (n == 1u) return ButtonAction::ShortPress;
        if (n == 2u) return ButtonAction::DoublePress;
        // 3x safely ignored so accidental bounces never clear DTCs
        return ButtonAction::None;
    }

    // 2. Optional AUX_BTN
    if (auxPressed != aux_.lastRaw) {
        aux_.lastRaw = auxPressed;
        aux_.lastDebounceMs = nowMs;
    }
    if ((nowMs - aux_.lastDebounceMs) >= kDebounceMs && auxPressed != aux_.stable) {
        aux_.stable = auxPressed;
        if (aux_.stable) {
            aux_.pressStartMs = nowMs;
            aux_.longFired = false;
        } else if (!aux_.longFired) {
            return ButtonAction::AuxShortPress;
        }
    }
    if (aux_.stable && !aux_.longFired && (nowMs - aux_.pressStartMs) >= kLongPressMs) {
        aux_.longFired = true;
        return ButtonAction::AuxLongPress;
    }

    return ButtonAction::None;
}
