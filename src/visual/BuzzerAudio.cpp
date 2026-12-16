#include "BuzzerAudio.h"

#include <Arduino.h>

#ifndef DOTTIE_BOARD_S3_185
// platformio.ini defines TFT_* pin macros for TFT_eSPI; undefine them before Pins.h
#undef TFT_SCLK
#undef TFT_MOSI
#undef TFT_CS
#undef TFT_DC
#undef TFT_RST
#include "Pins.h"

void BuzzerAudio::begin() {
    ledcSetup(kBuzzerChannel, kDefaultFreqHz, kResolutionBits);
    ledcAttachPin(Pins::BUZZER_PWM, kBuzzerChannel);
    ledcWriteTone(kBuzzerChannel, 0);
    ready_ = true;
    lastFreqHz_ = 0;
}

void BuzzerAudio::play(SoundEvent ev) {
    sequencer_.enqueue(ev);
}

void BuzzerAudio::update(uint32_t nowMs, bool enabled) {
    const uint16_t freq = sequencer_.tick(nowMs, !enabled);
    if (!ready_) {
        return;
    }
    if (freq != lastFreqHz_) {
        ledcWriteTone(kBuzzerChannel, freq);
        lastFreqHz_ = freq;
    }
}

#else

#include <cmath>
#include <driver/i2s.h>

#include "BoardS3_185.h"
#include "Pins.h"

namespace {

constexpr uint32_t kSampleRateHz = 16000;
constexpr float kTwoPi = 6.283185307179586f;
constexpr int16_t kToneAmplitude = 3600;
constexpr size_t kChunkFrames = 128;

}  // namespace

void BuzzerAudio::begin() {
    const BoardS3::S3AudioRev rev = BoardS3::detectAudioRev();
    const bool isV2 = (rev == BoardS3::S3AudioRev::V2_ES8311);

    i2s_config_t cfg{};
    cfg.mode = static_cast<i2s_mode_t>(isV2 ? (I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_RX)
                                            : (I2S_MODE_MASTER | I2S_MODE_TX));
    cfg.sample_rate = kSampleRateHz;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    cfg.dma_buf_count = 6;
    cfg.dma_buf_len = 128;
    cfg.use_apll = false;
    cfg.tx_desc_auto_clear = true;
    cfg.fixed_mclk = 0;
    cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;

    if (i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr) != ESP_OK) {
        BoardS3::setI2s0Ready(false);
        ready_ = false;
        return;
    }

    i2s_pin_config_t pins{};
    pins.mck_io_num = isV2 ? Pins::V2_MCLK : I2S_PIN_NO_CHANGE;
    pins.bck_io_num = Pins::I2S_BCK;
    pins.ws_io_num = Pins::I2S_LRCK;
    pins.data_out_num = Pins::I2S_DOUT;
    pins.data_in_num = isV2 ? Pins::I2S_DIN : I2S_PIN_NO_CHANGE;

    if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) {
        i2s_driver_uninstall(I2S_NUM_0);
        BoardS3::setI2s0Ready(false);
        ready_ = false;
        return;
    }

    i2s_zero_dma_buffer(I2S_NUM_0);
    BoardS3::setI2s0Ready(true);
    if (isV2) {
        BoardS3::initAudioCodec();
    }
    ready_ = true;
    lastFreqHz_ = 0;
    phase_ = 0.0f;
}

void BuzzerAudio::play(SoundEvent ev) {
    sequencer_.enqueue(ev);
}

void BuzzerAudio::update(uint32_t nowMs, bool enabled) {
    const uint16_t freq = sequencer_.tick(nowMs, !enabled);
    if (!ready_) {
        return;
    }

    if (freq == 0) {
        if (lastFreqHz_ != 0) {
            phase_ = 0.0f;
            lastFreqHz_ = 0;
        }
        return;
    }

    lastFreqHz_ = freq;
    int16_t pcm[kChunkFrames * 2];
    const float step = (kTwoPi * static_cast<float>(freq)) / static_cast<float>(kSampleRateHz);
    for (int chunk = 0; chunk < 4; ++chunk) {
        const float phaseBefore = phase_;
        for (size_t i = 0; i < kChunkFrames; ++i) {
            const int16_t sample = static_cast<int16_t>(std::sin(phase_) * static_cast<float>(kToneAmplitude));
            pcm[i * 2] = sample;
            pcm[i * 2 + 1] = sample;
            phase_ += step;
            if (phase_ >= kTwoPi) {
                phase_ -= kTwoPi;
            }
        }

        size_t written = 0;
        const esp_err_t err = i2s_write(I2S_NUM_0, pcm, sizeof(pcm), &written, 0);
        if (err != ESP_OK || written < sizeof(pcm)) {
            const size_t framesWritten = written / (2u * sizeof(int16_t));
            phase_ = std::fmod(phaseBefore + step * static_cast<float>(framesWritten), kTwoPi);
            break;
        }
    }
}

#endif
