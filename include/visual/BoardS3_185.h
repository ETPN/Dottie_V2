#pragma once

#ifdef DOTTIE_BOARD_S3_185

#include <cstdint>

namespace BoardS3 {

enum class S3AudioRev : uint8_t {
    Unknown = 0,
    V1_PCM5101 = 1,
    V2_ES8311 = 2
};

bool initExpanderAndResetLcd();
S3AudioRev detectAudioRev();
bool initAudioCodec();
S3AudioRev audioRev();
void setI2s0Ready(bool ready);
bool isI2s0Ready();
const char* boardTag();

}  // namespace BoardS3

#endif
