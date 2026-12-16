#include "GifSlot.h"

#include <cstdio>
#include <cstring>

namespace GifSlot {

namespace {

constexpr const char* kSlotNames[kSlotCount] = {
    "idle", "happy", "brake", "accel", "corner", "dance", "dance2", "dance3", "scared", "surprised", "chime", "sleepy"
};

}  // namespace

const char* slotName(size_t index) {
    if (index >= kSlotCount) {
        return nullptr;
    }
    return kSlotNames[index];
}

bool isValidSlotName(const char* name) {
    if (name == nullptr) {
        return false;
    }
    for (size_t i = 0; i < kSlotCount; ++i) {
        if (std::strcmp(name, kSlotNames[i]) == 0) {
            return true;
        }
    }
    return false;
}

bool isValidPackId(const char* packId) {
    if (packId == nullptr || packId[0] == '\0') {
        return false;
    }
    const size_t len = std::strlen(packId);
    if (len > 24u) {
        return false;
    }
    const char first = packId[0];
    if (!((first >= 'a' && first <= 'z') || (first >= '0' && first <= '9'))) {
        return false;
    }
    for (size_t i = 1; i < len; ++i) {
        const char ch = packId[i];
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool isValidPackRev(const char* rev) {
    if (rev == nullptr || rev[0] == '\0') {
        return false;
    }
    const size_t len = std::strlen(rev);
    if (len > 16u) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        const char ch = rev[i];
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) {
            return false;
        }
    }
    return true;
}

bool isValidGifHeader(const uint8_t* data, size_t len) {
    if (data == nullptr || len < 6) {
        return false;
    }
    return (std::memcmp(data, "GIF87a", 6) == 0) ||
           (std::memcmp(data, "GIF89a", 6) == 0);
}

const char* primarySlotFor(ReactionState state, IdleMood mood, uint8_t danceVariant) {
    switch (state) {
        case ReactionState::Scared:
            return "scared";
        case ReactionState::Surprised:
            return "surprised";
        case ReactionState::ChimeParked:
        case ReactionState::ChimeDriving:
            return "chime";
        case ReactionState::HardBrake:
            return "brake";
        case ReactionState::HardAccel:
        case ReactionState::HighSpeed:
            return "accel";
        case ReactionState::HardCornerLeft:
        case ReactionState::HardCornerRight:
            return "corner";
        case ReactionState::Dancing:
            if (danceVariant == 1u) return "dance2";
            if (danceVariant == 2u) return "dance3";
            return "dance";
        case ReactionState::Idle:
            if (mood == IdleMood::Happy) return "happy";
            if (mood == IdleMood::Sleepy) return "sleepy";
            return "idle";
        case ReactionState::Sleepy:
        default:
            return "sleepy";
    }
}

void formatGifPath(const char* slot, char* out, size_t outSize) {
    if (out == nullptr || outSize == 0) {
        return;
    }
    if (!isValidSlotName(slot)) {
        out[0] = '\0';
        return;
    }
    std::snprintf(out, outSize, "/gifs/%s.gif", slot);
}

void formatPackGifPath(const char* packId, const char* slot, char* out, size_t outSize) {
    if (out == nullptr || outSize == 0) {
        return;
    }
    if (packId == nullptr || packId[0] == '\0') {
        formatGifPath(slot, out, outSize);
        return;
    }
    if (!isValidPackId(packId) || !isValidSlotName(slot)) {
        out[0] = '\0';
        return;
    }
    std::snprintf(out, outSize, "/gifs/%s/%s.gif", packId, slot);
}

}  // namespace GifSlot
