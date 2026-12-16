#include "SensorHub.h"

#include <Arduino.h>
#include <Wire.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <driver/gpio.h>
#include <driver/i2s.h>
#ifndef DOTTIE_BOARD_S3_185
// platformio.ini defines TFT_* pin macros for TFT_eSPI; undefine them before Pins.h
#undef TFT_SCLK
#undef TFT_MOSI
#undef TFT_CS
#undef TFT_DC
#undef TFT_RST
#else
#include "BoardS3_185.h"
#endif
#include "Pins.h"

namespace {

#ifndef DOTTIE_BOARD_S3_185
constexpr uint8_t kMpuAddrPrimary = 0x68;
constexpr uint8_t kMpuAddrSecondary = 0x69;
constexpr uint8_t kMpuRegPwrMgmt1 = 0x6B;
constexpr uint8_t kMpuRegAccelConfig = 0x1C;
constexpr uint8_t kMpuRegAccelXoutH = 0x3B;
constexpr float kMpuLsbPerG4g = 8192.0f;
#else
constexpr uint8_t kQmiAddrPrimary = 0x6B;
constexpr uint8_t kQmiAddrSecondary = 0x6A;
constexpr uint8_t kQmiRegWhoAmI = 0x00;
constexpr uint8_t kQmiRegCtrl1 = 0x02;
constexpr uint8_t kQmiRegCtrl2 = 0x03;
constexpr uint8_t kQmiRegCtrl7 = 0x08;
constexpr uint8_t kQmiRegAxL = 0x35;
constexpr float kQmiLsbPerG4g = 8192.0f;
#endif
constexpr uint16_t kI2cTimeoutMs = 50;

constexpr uint32_t kMicIntervalMs = 25;
constexpr size_t kMicSampleCount = 128;
#ifndef DOTTIE_BOARD_S3_185
constexpr size_t kAnalogSampleCount = 64;
constexpr uint32_t kAdcSamplePeriodUs = 125;  // 8000 Hz
constexpr uint32_t kAnalogMicIntervalMs = 50;
#endif
constexpr size_t kMaxGpsBytesPerTick = 256;

constexpr uint32_t kBtnDebounceMs = 30;
constexpr uint32_t kBtnLongPressMs = 1200;
constexpr uint32_t kBtnDoublePressMs = 350;

}  // namespace

void SensorHub::begin(const DottieConfig& cfg) {
    baseSnap_ = SensorSnapshot{};
    snapshot_ = SensorSnapshot{};

    // IMU (I2C)
    Wire.begin(Pins::I2C_SDA, Pins::I2C_SCL);
    Wire.setClock(400000);
    Wire.setTimeOut(kI2cTimeoutMs);
    imuFilter_.setCalibration(cfg.calBaseX, cfg.calBaseY, cfg.calBaseZ);
    baseSnap_.imuPresent = probeImu();

    // Mic
#ifndef DOTTIE_BOARD_S3_185
    analogReadResolution(12);
    analogSetPinAttenuation(Pins::MIC_ADC, ADC_11db);
    initEsp32I2sMic();
    baseSnap_.micPresent = false;
#else
    initS3Mic();
    baseSnap_.micPresent = s3MicReady_;
#endif
    lastMicMs_ = 0;

    // GPS (UART2)
    Serial2.begin(9600, SERIAL_8N1, Pins::GPS_RX, Pins::GPS_TX);
    gpio_set_pull_mode(static_cast<gpio_num_t>(Pins::GPS_RX), GPIO_PULLUP_ONLY);
    while (Serial2.available() > 0) {
        Serial2.read();
    }
    baseSnap_.gpsPresent = false;
    lastGpsPassedChecksums_ = 0;
    lastGpsSentenceMs_ = 0;
    gpsSeenValidSentence_ = false;

    // Mode button
    pinMode(Pins::MODE_BTN, INPUT_PULLUP);
    const bool pressed = (digitalRead(Pins::MODE_BTN) == LOW);
    lastRawPressed_ = pressed;
    stablePressed_ = pressed;
    lastDebounceMs_ = millis();
    pressStartMs_ = lastDebounceMs_;
    longPressFired_ = pressed;
    pendingSingleClick_ = false;
}

void SensorHub::update(const DottieConfig& cfg, uint32_t nowMs, bool speakerActive) {
    if (speakerActive) {
        micGateActive_ = true;
        micGateUntilMs_ = nowMs + 180u;
    } else if (micGateActive_ && static_cast<int32_t>(nowMs - micGateUntilMs_) >= 0) {
        micGateActive_ = false;
    }
    const bool micGated = micGateActive_ && static_cast<int32_t>(nowMs - micGateUntilMs_) < 0;

    updateImu(cfg, nowMs);
    updateMic(cfg, nowMs, micGated);
    updateGps(nowMs);

    snapshot_ = baseSnap_;
    simulator_.apply(snapshot_, nowMs);
}

const SensorSnapshot& SensorHub::snapshot() const {
    return snapshot_;
}

bool SensorHub::calibrateImuNow(DottieConfig& cfg) {
    if (!baseSnap_.imuPresent) {
        baseSnap_.imuPresent = probeImu();
        if (!baseSnap_.imuPresent) {
            return false;
        }
    }

    constexpr int kSamples = 20;
    float sumX = 0.0f;
    float sumY = 0.0f;
    float sumZ = 0.0f;
    int validCount = 0;

    for (int i = 0; i < kSamples; ++i) {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        if (readRawImu(x, y, z)) {
            sumX += x;
            sumY += y;
            sumZ += z;
            ++validCount;
        }
        delay(5);
    }

    if (validCount == 0) {
        return false;
    }

    const float inv = 1.0f / static_cast<float>(validCount);
    imuFilter_.calibrate(sumX * inv, sumY * inv, sumZ * inv);
    cfg.calBaseX = imuFilter_.baseX();
    cfg.calBaseY = imuFilter_.baseY();
    cfg.calBaseZ = imuFilter_.baseZ();
    return true;
}

ButtonAction SensorHub::pollButton(uint32_t nowMs) {
    const bool rawPressed = (digitalRead(Pins::MODE_BTN) == LOW);
    if (rawPressed != lastRawPressed_) {
        lastRawPressed_ = rawPressed;
        lastDebounceMs_ = nowMs;
    }

    if ((nowMs - lastDebounceMs_) >= kBtnDebounceMs && rawPressed != stablePressed_) {
        stablePressed_ = rawPressed;
        if (stablePressed_) {
            pressStartMs_ = nowMs;
            longPressFired_ = false;
        } else {
            if (!longPressFired_) {
                if (pendingSingleClick_ && (nowMs - lastReleaseMs_) <= kBtnDoublePressMs) {
                    pendingSingleClick_ = false;
                    return ButtonAction::DoublePress;
                }
                pendingSingleClick_ = true;
                lastReleaseMs_ = nowMs;
            }
        }
    }

    if (stablePressed_ && !longPressFired_ && (nowMs - pressStartMs_) >= kBtnLongPressMs) {
        longPressFired_ = true;
        pendingSingleClick_ = false;
        return ButtonAction::LongPress;
    }

    if (!stablePressed_ && pendingSingleClick_ && (nowMs - lastReleaseMs_) > kBtnDoublePressMs) {
        pendingSingleClick_ = false;
        return ButtonAction::ShortPress;
    }

    return ButtonAction::None;
}

SimulatorOverride& SensorHub::simulator() {
    return simulator_;
}

void SensorHub::startChimeLearn(uint32_t nowMs) {
    chimeLearnCompleted_ = false;
    chimeLearnedFreqHz_ = 0;
    chimeDetector_.startLearn(nowMs);
}

bool SensorHub::isChimeLearning() const {
    return chimeDetector_.isLearning();
}

bool SensorHub::consumeLearnedChime(uint16_t& outFreqHz) {
    if (!chimeLearnCompleted_) {
        return false;
    }
    outFreqHz = chimeLearnedFreqHz_;
    chimeLearnCompleted_ = false;
    return true;
}

const char* SensorHub::micSourceName() const {
#ifndef DOTTIE_BOARD_S3_185
    if (i2sMicDetected_) {
        return "I2S INMP441";
    }
    if (baseSnap_.micPresent) {
        return "Analog ADC (GPIO34)";
    }
    return "Not Detected";
#else
    if (!s3MicReady_) {
        return "Not Detected";
    }
    return (s3MicPort_ == I2S_NUM_0) ? "Onboard I2S (ES7210)" : "Onboard I2S (MEMS)";
#endif
}

const char* SensorHub::imuName() const {
    if (!baseSnap_.imuPresent) {
        return "Not Detected";
    }
#ifndef DOTTIE_BOARD_S3_185
    if (imuAddr_ == kMpuAddrPrimary) return "MPU6050 (0x68)";
    if (imuAddr_ == kMpuAddrSecondary) return "MPU6050 (0x69)";
    return "MPU6050";
#else
    if (imuAddr_ == kQmiAddrPrimary) return "QMI8658 (0x6B)";
    if (imuAddr_ == kQmiAddrSecondary) return "QMI8658 (0x6A)";
    return "QMI8658";
#endif
}

#ifndef DOTTIE_BOARD_S3_185
bool SensorHub::probeImu() {
    if (initMpu6050(kMpuAddrPrimary)) {
        imuAddr_ = kMpuAddrPrimary;
        imuFailCount_ = 0;
        return true;
    }
    if (initMpu6050(kMpuAddrSecondary)) {
        imuAddr_ = kMpuAddrSecondary;
        imuFailCount_ = 0;
        return true;
    }
    imuAddr_ = 0;
    return false;
}

bool SensorHub::initMpu6050(uint8_t addr) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() != 0) {
        return false;
    }

    // Wake from sleep
    Wire.beginTransmission(addr);
    Wire.write(kMpuRegPwrMgmt1);
    Wire.write(0x00);
    if (Wire.endTransmission() != 0) {
        return false;
    }

    // Set +/-4g range (8192 LSB/g)
    Wire.beginTransmission(addr);
    Wire.write(kMpuRegAccelConfig);
    Wire.write(0x08);
    if (Wire.endTransmission() != 0) {
        return false;
    }

    return true;
}

bool SensorHub::readRawImu(float& xG, float& yG, float& zG) {
    if (imuAddr_ == 0) {
        return false;
    }

    Wire.beginTransmission(imuAddr_);
    Wire.write(kMpuRegAccelXoutH);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }

    if (Wire.requestFrom(imuAddr_, static_cast<uint8_t>(6)) != 6) {
        return false;
    }

    const uint8_t axHi = static_cast<uint8_t>(Wire.read());
    const uint8_t axLo = static_cast<uint8_t>(Wire.read());
    const uint8_t ayHi = static_cast<uint8_t>(Wire.read());
    const uint8_t ayLo = static_cast<uint8_t>(Wire.read());
    const uint8_t azHi = static_cast<uint8_t>(Wire.read());
    const uint8_t azLo = static_cast<uint8_t>(Wire.read());

    const int16_t rawX = static_cast<int16_t>((static_cast<uint16_t>(axHi) << 8) | axLo);
    const int16_t rawY = static_cast<int16_t>((static_cast<uint16_t>(ayHi) << 8) | ayLo);
    const int16_t rawZ = static_cast<int16_t>((static_cast<uint16_t>(azHi) << 8) | azLo);

    xG = static_cast<float>(rawX) / kMpuLsbPerG4g;
    yG = static_cast<float>(rawY) / kMpuLsbPerG4g;
    zG = static_cast<float>(rawZ) / kMpuLsbPerG4g;
    return true;
}

void SensorHub::initEsp32I2sMic() {
    i2sMicDriverReady_ = false;
    i2sMicDetected_ = false;
    i2sValidCount_ = 0;
    i2sInvalidCount_ = 0;

    i2s_config_t cfg{};
    cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX);
    cfg.sample_rate = 16000;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    cfg.dma_buf_count = 4;
    cfg.dma_buf_len = 128;
    cfg.use_apll = false;
    cfg.tx_desc_auto_clear = false;
    cfg.fixed_mclk = 0;

    if (i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr) != ESP_OK) {
        return;
    }

    i2s_pin_config_t pins{};
    pins.mck_io_num = I2S_PIN_NO_CHANGE;
    pins.bck_io_num = Pins::MIC_I2S_SCK;
    pins.ws_io_num = Pins::MIC_I2S_WS;
    pins.data_out_num = I2S_PIN_NO_CHANGE;
    pins.data_in_num = Pins::MIC_I2S_SD;

    if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) {
        i2s_driver_uninstall(I2S_NUM_0);
        return;
    }

    i2s_zero_dma_buffer(I2S_NUM_0);
    i2sMicDriverReady_ = true;
}
#else
bool SensorHub::probeImu() {
    if (initQmi8658(kQmiAddrPrimary)) {
        imuAddr_ = kQmiAddrPrimary;
        imuFailCount_ = 0;
        return true;
    }
    if (initQmi8658(kQmiAddrSecondary)) {
        imuAddr_ = kQmiAddrSecondary;
        imuFailCount_ = 0;
        return true;
    }
    imuAddr_ = 0;
    return false;
}

bool SensorHub::initQmi8658(uint8_t addr) {
    Wire.beginTransmission(addr);
    Wire.write(kQmiRegWhoAmI);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    if (Wire.requestFrom(addr, static_cast<uint8_t>(1)) != 1) {
        return false;
    }
    const uint8_t whoAmI = static_cast<uint8_t>(Wire.read());
    if (whoAmI != 0x05) {
        return false;
    }

    // CTRL1: auto-increment address
    Wire.beginTransmission(addr);
    Wire.write(kQmiRegCtrl1);
    Wire.write(0x60);
    if (Wire.endTransmission() != 0) {
        return false;
    }

    // CTRL2: +/-4g (aFS=001 -> 8192 LSB/g), ODR 250 Hz (0x05) -> 0x15
    Wire.beginTransmission(addr);
    Wire.write(kQmiRegCtrl2);
    Wire.write(0x15);
    if (Wire.endTransmission() != 0) {
        return false;
    }

    // CTRL7: enable accelerometer
    Wire.beginTransmission(addr);
    Wire.write(kQmiRegCtrl7);
    Wire.write(0x01);
    if (Wire.endTransmission() != 0) {
        return false;
    }

    return true;
}

bool SensorHub::readRawImu(float& xG, float& yG, float& zG) {
    if (imuAddr_ == 0) {
        return false;
    }

    Wire.beginTransmission(imuAddr_);
    Wire.write(kQmiRegAxL);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    if (Wire.requestFrom(imuAddr_, static_cast<uint8_t>(6)) != 6) {
        return false;
    }

    const uint8_t axLo = static_cast<uint8_t>(Wire.read());
    const uint8_t axHi = static_cast<uint8_t>(Wire.read());
    const uint8_t ayLo = static_cast<uint8_t>(Wire.read());
    const uint8_t ayHi = static_cast<uint8_t>(Wire.read());
    const uint8_t azLo = static_cast<uint8_t>(Wire.read());
    const uint8_t azHi = static_cast<uint8_t>(Wire.read());

    const int16_t rawX = static_cast<int16_t>((static_cast<uint16_t>(axHi) << 8) | axLo);
    const int16_t rawY = static_cast<int16_t>((static_cast<uint16_t>(ayHi) << 8) | ayLo);
    const int16_t rawZ = static_cast<int16_t>((static_cast<uint16_t>(azHi) << 8) | azLo);

    xG = static_cast<float>(rawX) / kQmiLsbPerG4g;
    yG = static_cast<float>(rawY) / kQmiLsbPerG4g;
    zG = static_cast<float>(rawZ) / kQmiLsbPerG4g;
    return true;
}

void SensorHub::initS3Mic() {
    const BoardS3::S3AudioRev rev = BoardS3::detectAudioRev();
    if (rev == BoardS3::S3AudioRev::V2_ES8311) {
        // V2 shares full-duplex I2S_NUM_0 initialized by BuzzerAudio::begin()
        s3MicPort_ = I2S_NUM_0;
        s3MicReady_ = BoardS3::isI2s0Ready();
        return;
    }

    // V1 uses dedicated I2S_NUM_1 RX for digital MEMS microphone
    i2s_config_t cfg{};
    cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX);
    cfg.sample_rate = 16000;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    cfg.dma_buf_count = 4;
    cfg.dma_buf_len = 128;
    cfg.use_apll = false;

    if (i2s_driver_install(I2S_NUM_1, &cfg, 0, nullptr) != ESP_OK) {
        s3MicReady_ = false;
        return;
    }

    i2s_pin_config_t pins{};
    pins.mck_io_num = I2S_PIN_NO_CHANGE;
    pins.bck_io_num = Pins::V1_MIC_SCK;
    pins.ws_io_num = Pins::V1_MIC_WS;
    pins.data_out_num = I2S_PIN_NO_CHANGE;
    pins.data_in_num = Pins::I2S_DIN;

    if (i2s_set_pin(I2S_NUM_1, &pins) != ESP_OK) {
        i2s_driver_uninstall(I2S_NUM_1);
        s3MicReady_ = false;
        return;
    }

    s3MicPort_ = I2S_NUM_1;
    s3MicReady_ = true;
}
#endif

void SensorHub::updateImu(const DottieConfig& cfg, uint32_t nowMs) {
    if (!baseSnap_.imuPresent) {
        baseSnap_.lonG = 0.0f;
        baseSnap_.latG = 0.0f;
        if (static_cast<uint32_t>(nowMs - lastImuProbeMs_) >= 5000u) {
            lastImuProbeMs_ = nowMs;
            baseSnap_.imuPresent = probeImu();
            if (baseSnap_.imuPresent) {
                imuFailCount_ = 0;
                lastImuMs_ = nowMs;
            }
        }
        return;
    }

    if (static_cast<uint32_t>(nowMs - lastImuMs_) < 16u) {
        return;
    }
    lastImuMs_ = nowMs;

    float xG = 0.0f;
    float yG = 0.0f;
    float zG = 0.0f;
    if (readRawImu(xG, yG, zG)) {
        imuFailCount_ = 0;
        const ImuReading reading = imuFilter_.update(xG, yG, zG, cfg.flipLon, cfg.flipLat);
        baseSnap_.lonG = reading.lonG;
        baseSnap_.latG = reading.latG;
    } else {
        if (++imuFailCount_ >= 10) {
            baseSnap_.imuPresent = false;
            lastImuProbeMs_ = nowMs;
            baseSnap_.lonG = 0.0f;
            baseSnap_.latG = 0.0f;
        }
    }
}

void SensorHub::updateMic(const DottieConfig& cfg, uint32_t nowMs, bool micGated) {
    if (micGated) {
#ifndef DOTTIE_BOARD_S3_185
        if (i2sMicDriverReady_) {
            int32_t discardBuf[kMicSampleCount * 2];
            const size_t reqBytes = sizeof(discardBuf);
            for (int iter = 0; iter < 16; ++iter) {
                size_t bytesRead = 0;
                if (i2s_read(I2S_NUM_0, discardBuf, reqBytes, &bytesRead, 0) != ESP_OK || bytesRead == 0) {
                    break;
                }
            }
        }
#else
        if (s3MicReady_) {
            int16_t discardBuf[kMicSampleCount * 2];
            const bool stereoRx = (s3MicPort_ == I2S_NUM_0);
            const size_t reqBytes = kMicSampleCount * (stereoRx ? 2u : 1u) * sizeof(int16_t);
            for (int iter = 0; iter < 16; ++iter) {
                size_t bytesRead = 0;
                if (i2s_read(static_cast<i2s_port_t>(s3MicPort_), discardBuf, reqBytes, &bytesRead, 0) != ESP_OK ||
                    bytesRead == 0) {
                    break;
                }
            }
        }
#endif
        baseSnap_.micLevel = 0.0f;
        baseSnap_.beatDetected = false;
        baseSnap_.chimeActive = false;
        baseSnap_.chimeFreqHz = 0;
        return;
    }
    if ((nowMs - lastMicMs_) < kMicIntervalMs) {
        return;
    }
    lastMicMs_ = nowMs;

    uint16_t samples[kMicSampleCount];
#ifndef DOTTIE_BOARD_S3_185
    if (i2sMicDriverReady_) {
        int32_t rawBuf[2][kMicSampleCount * 2];
        size_t writeIdx = 0;
        size_t latestIdx = 0;
        size_t latestBytes = 0;
        for (int iter = 0; iter < 16; ++iter) {
            size_t bytesRead = 0;
            if (i2s_read(I2S_NUM_0, rawBuf[writeIdx], sizeof(rawBuf[writeIdx]), &bytesRead, 0) != ESP_OK ||
                bytesRead == 0) {
                break;
            }
            if (bytesRead >= sizeof(int32_t) * 2u * 16u) {
                latestIdx = writeIdx;
                latestBytes = bytesRead;
                writeIdx ^= 1u;
            }
        }

        const size_t frames = std::min<size_t>(kMicSampleCount, latestBytes / (sizeof(int32_t) * 2u));
        if (frames >= 16u) {
            const int32_t* latest = rawBuf[latestIdx];
            size_t activeCh = 0;
            int64_t bestSpan = -1;
            bool validI2s = false;

            for (size_t ch = 0; ch < 2u; ++ch) {
                size_t nonRailCount = 0;
                int32_t minS24 = 0x7FFFFF;
                int32_t maxS24 = -0x7FFFFF;
                for (size_t i = 0; i < frames; ++i) {
                    const int32_t raw = latest[i * 2u + ch];
                    const int32_t s24 = raw >> 8;
                    if (raw != 0 && raw != -1 && std::abs(s24) < 0x7F0000) {
                        ++nonRailCount;
                    }
                    if (s24 < minS24) minS24 = s24;
                    if (s24 > maxS24) maxS24 = s24;
                }
                const int64_t span = static_cast<int64_t>(maxS24) - static_cast<int64_t>(minS24);
                const bool chValid = (nonRailCount >= frames / 2u) && (span >= 8) && (span < 0x700000);
                if (chValid && span > bestSpan) {
                    bestSpan = span;
                    activeCh = ch;
                    validI2s = true;
                }
            }

            if (validI2s) {
                i2sInvalidCount_ = 0;
                if (i2sValidCount_ < 6u) {
                    ++i2sValidCount_;
                }
                if (i2sValidCount_ >= 6u) {
                    i2sMicDetected_ = true;
                }
            } else {
                i2sValidCount_ = 0;
                if (i2sInvalidCount_ < 20u) {
                    ++i2sInvalidCount_;
                }
                if (i2sInvalidCount_ >= 20u) {
                    i2sMicDetected_ = false;
                }
            }

            if (i2sMicDetected_) {
                int64_t chSum = 0;
                for (size_t i = 0; i < frames; ++i) {
                    chSum += static_cast<int64_t>(latest[i * 2u + activeCh]);
                }
                const int64_t chMean = chSum / static_cast<int64_t>(frames);
                for (size_t i = 0; i < frames; ++i) {
                    const int64_t ac = static_cast<int64_t>(latest[i * 2u + activeCh]) - chMean;
                    const int32_t mapped = static_cast<int32_t>(ac >> 15) + 2048;
                    samples[i] = static_cast<uint16_t>(std::max<int32_t>(0, std::min<int32_t>(4095, mapped)));
                }
                baseSnap_.micPresent = true;
                const BeatResult beat = beatDetector_.processBlock(samples, frames, cfg.micSensitivity, nowMs);
                baseSnap_.micLevel = beat.level;
                baseSnap_.beatDetected = beat.beat;
                baseSnap_.musicActive = beat.musicActive;
                const ChimeResult chime = chimeDetector_.processBlock(
                    samples, frames, 16000.0f, cfg.chimeFreqHz, cfg.micSensitivity, nowMs);
                baseSnap_.chimeActive = chime.chimeActive;
                baseSnap_.chimeFreqHz = chime.detectedFreqHz;
                if (chime.learnCompleted) {
                    chimeLearnCompleted_ = true;
                    chimeLearnedFreqHz_ = chime.learnedFreqHz;
                }
                return;
            }
        }
    }

    if ((nowMs - lastAnalogMicMs_) < kAnalogMicIntervalMs) {
        return;
    }
    lastAnalogMicMs_ = nowMs;

    uint32_t sum = 0;

    // Only burn 8 ms pacing ADC reads at 8 kHz when a mic is actually attached
    const bool paced = baseSnap_.micPresent;
    uint32_t nextSampleUs = micros();
    for (size_t i = 0; i < kAnalogSampleCount; ++i) {
        if (paced) {
            while (static_cast<int32_t>(micros() - nextSampleUs) < 0) {
            }
            nextSampleUs += kAdcSamplePeriodUs;
        }
        const uint16_t sample = static_cast<uint16_t>(analogRead(Pins::MIC_ADC));
        samples[i] = sample;
        sum += sample;
    }

    const uint32_t avg = sum / static_cast<uint32_t>(kAnalogSampleCount);

    // Detect valid mid-rail electret bias with hysteresis; allow loud clipping peaks without false disconnect
    const bool validBias = (avg >= 1050u && avg <= 3050u);
    if (validBias) {
        micInvalidCount_ = 0;
        if (micValidCount_ < 8) {
            ++micValidCount_;
        }
        if (micValidCount_ >= 8) {
            baseSnap_.micPresent = true;
        }
    } else {
        micValidCount_ = 0;
        if (micInvalidCount_ < 20) {
            ++micInvalidCount_;
        }
        if (micInvalidCount_ >= 20) {
            baseSnap_.micPresent = false;
        }
    }

    if (baseSnap_.micPresent) {
        const BeatResult beat = beatDetector_.processBlock(samples, kAnalogSampleCount, cfg.micSensitivity, nowMs);
        baseSnap_.micLevel = beat.level;
        baseSnap_.beatDetected = beat.beat;
        baseSnap_.musicActive = beat.musicActive;
        const ChimeResult chime = chimeDetector_.processBlock(
            samples, kAnalogSampleCount, 8000.0f, cfg.chimeFreqHz, cfg.micSensitivity, nowMs);
        baseSnap_.chimeActive = chime.chimeActive;
        baseSnap_.chimeFreqHz = chime.detectedFreqHz;
        if (chime.learnCompleted) {
            chimeLearnCompleted_ = true;
            chimeLearnedFreqHz_ = chime.learnedFreqHz;
        }
    } else {
        baseSnap_.micLevel = 0.0f;
        baseSnap_.beatDetected = false;
        baseSnap_.musicActive = false;
        baseSnap_.chimeActive = false;
        baseSnap_.chimeFreqHz = 0;
        if (chimeDetector_.isLearning()) {
            chimeDetector_.processBlock(nullptr, 0, 0.0f, cfg.chimeFreqHz, cfg.micSensitivity, nowMs);
        }
    }
#else
    if (!s3MicReady_) {
        baseSnap_.micPresent = false;
        baseSnap_.micLevel = 0.0f;
        baseSnap_.beatDetected = false;
        baseSnap_.musicActive = false;
        baseSnap_.chimeActive = false;
        baseSnap_.chimeFreqHz = 0;
        if (chimeDetector_.isLearning()) {
            chimeDetector_.processBlock(nullptr, 0, 0.0f, cfg.chimeFreqHz, cfg.micSensitivity, nowMs);
        }
        return;
    }

    int16_t rawPcm[kMicSampleCount * 2];
    int16_t latestPcm[kMicSampleCount * 2];
    const bool stereoRx = (s3MicPort_ == I2S_NUM_0);
    const size_t reqBytes = kMicSampleCount * (stereoRx ? 2u : 1u) * sizeof(int16_t);
    size_t latestBytes = 0;
    for (int iter = 0; iter < 16; ++iter) {
        size_t bytesRead = 0;
        if (i2s_read(static_cast<i2s_port_t>(s3MicPort_), rawPcm, reqBytes, &bytesRead, 0) != ESP_OK ||
            bytesRead == 0) {
            break;
        }
        if (bytesRead >= sizeof(int16_t) * 16) {
            std::memcpy(latestPcm, rawPcm, bytesRead);
            latestBytes = bytesRead;
        }
    }
    if (latestBytes < sizeof(int16_t) * 16) {
        if (chimeDetector_.isLearning()) {
            chimeDetector_.processBlock(nullptr, 0, 0.0f, cfg.chimeFreqHz, cfg.micSensitivity, nowMs);
        }
        return;
    }

    const size_t step = stereoRx ? 2u : 1u;
    const size_t count = std::min<size_t>(kMicSampleCount, latestBytes / (sizeof(int16_t) * step));
    for (size_t i = 0; i < count; ++i) {
        const int32_t mapped = (static_cast<int32_t>(latestPcm[i * step]) >> 4) + 2048;
        samples[i] = static_cast<uint16_t>(std::max<int32_t>(0, std::min<int32_t>(4095, mapped)));
    }
    baseSnap_.micPresent = true;
    const BeatResult beat = beatDetector_.processBlock(samples, count, cfg.micSensitivity, nowMs);
    baseSnap_.micLevel = beat.level;
    baseSnap_.beatDetected = beat.beat;
    baseSnap_.musicActive = beat.musicActive;
    const ChimeResult chime = chimeDetector_.processBlock(
        samples, count, 16000.0f, cfg.chimeFreqHz, cfg.micSensitivity, nowMs);
    baseSnap_.chimeActive = chime.chimeActive;
    baseSnap_.chimeFreqHz = chime.detectedFreqHz;
    if (chime.learnCompleted) {
        chimeLearnCompleted_ = true;
        chimeLearnedFreqHz_ = chime.learnedFreqHz;
    }
#endif
}

void SensorHub::updateGps(uint32_t nowMs) {
    size_t count = 0;
    while (Serial2.available() > 0 && count < kMaxGpsBytesPerTick) {
        const char ch = static_cast<char>(Serial2.read());
        gps_.encode(ch);
        ++count;
    }

    const uint32_t passed = gps_.passedChecksum();
    if (passed != lastGpsPassedChecksums_) {
        lastGpsPassedChecksums_ = passed;
        lastGpsSentenceMs_ = nowMs;
        if (passed >= 2u) {
            gpsSeenValidSentence_ = true;
        }
    }

    const bool gpsAlive = gpsSeenValidSentence_ &&
                          static_cast<uint32_t>(nowMs - lastGpsSentenceMs_) < 5000u;
    baseSnap_.gpsPresent = gpsAlive;
    baseSnap_.gpsFix = gpsAlive && gps_.location.isValid() && gps_.location.age() < 5000u;
    baseSnap_.gpsSats = (gpsAlive && gps_.satellites.isValid() && gps_.satellites.age() < 5000u)
                            ? static_cast<uint8_t>(gps_.satellites.value())
                            : 0;
    baseSnap_.speedKmh = (gpsAlive && gps_.speed.isValid() && gps_.speed.age() < 5000u)
                             ? static_cast<float>(gps_.speed.kmph())
                             : 0.0f;

    if (gps_.location.isValid()) {
        baseSnap_.latDeg = gps_.location.lat();
        baseSnap_.lonDeg = gps_.location.lng();
    }

    if (gps_.date.isValid() && gps_.time.isValid()) {
        baseSnap_.utcYear = gps_.date.year();
        baseSnap_.utcMonth = gps_.date.month();
        baseSnap_.utcDay = gps_.date.day();
        baseSnap_.utcHour = gps_.time.hour();
        baseSnap_.utcMinute = gps_.time.minute();
    }
}
