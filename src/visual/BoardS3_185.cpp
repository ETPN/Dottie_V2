#ifdef DOTTIE_BOARD_S3_185

#include "BoardS3_185.h"

#include <Arduino.h>
#include <Wire.h>

#include "Pins.h"

namespace BoardS3 {

namespace {

constexpr uint8_t kTca9554Addr = 0x20;
constexpr uint8_t kTcaRegOutput = 0x01;
constexpr uint8_t kTcaRegConfig = 0x03;

constexpr uint8_t kEs8311Addr = 0x18;
constexpr uint8_t kEs7210AddrPrimary = 0x40;
constexpr uint8_t kEs7210AddrAlt = 0x41;

bool gI2cStarted = false;
uint8_t gExioOut = 0xFF;
S3AudioRev gAudioRev = S3AudioRev::Unknown;
bool gI2s0Ready = false;

void ensureI2c() {
    if (gI2cStarted) {
        return;
    }
    Wire.begin(Pins::I2C_SDA, Pins::I2C_SCL);
    Wire.setClock(400000);
    Wire.setTimeOut(50);
    gI2cStarted = true;
}

bool writeReg(uint8_t addr, uint8_t reg, uint8_t val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

bool probeAddr(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

void setExioBit(uint8_t bitIndex, bool high) {
    if (high) {
        gExioOut |= static_cast<uint8_t>(1u << bitIndex);
    } else {
        gExioOut &= static_cast<uint8_t>(~(1u << bitIndex));
    }
    writeReg(kTca9554Addr, kTcaRegOutput, gExioOut);
}

void initEs8311() {
    // Enable speaker power amplifier
    pinMode(Pins::V2_PA_CTRL, OUTPUT);
    digitalWrite(Pins::V2_PA_CTRL, HIGH);

    // Minimal ES8311 16-bit I2S slave playback init at 16 kHz (MCLK on GPIO 2)
    writeReg(kEs8311Addr, 0x00, 0x1F);  // Reset
    delay(5);
    writeReg(kEs8311Addr, 0x00, 0x80);  // Power up / CSM_ON
    writeReg(kEs8311Addr, 0x01, 0x3F);  // Clock from MCLK pin (MCLK_SEL=0), all clocks on
    writeReg(kEs8311Addr, 0x02, 0x00);
    writeReg(kEs8311Addr, 0x03, 0x10);
    writeReg(kEs8311Addr, 0x04, 0x10);
    writeReg(kEs8311Addr, 0x05, 0x00);
    writeReg(kEs8311Addr, 0x06, 0x03);
    writeReg(kEs8311Addr, 0x07, 0x00);
    writeReg(kEs8311Addr, 0x08, 0xFF);
    writeReg(kEs8311Addr, 0x09, 0x0C);  // SDP IN: 16-bit I2S
    writeReg(kEs8311Addr, 0x0A, 0x0C);  // SDP OUT: 16-bit I2S
    writeReg(kEs8311Addr, 0x0D, 0x01);  // Analog power up
    writeReg(kEs8311Addr, 0x0E, 0x02);
    writeReg(kEs8311Addr, 0x12, 0x00);  // Enable DAC
    writeReg(kEs8311Addr, 0x13, 0x10);  // Enable HP/SPK driver
    writeReg(kEs8311Addr, 0x31, 0x00);  // Unmute DAC
    writeReg(kEs8311Addr, 0x32, 0xB8);  // DAC volume
    writeReg(kEs8311Addr, 0x37, 0x08);
}

void initEs7210(uint8_t addr) {
    // Minimal ES7210 16-bit I2S slave mic ADC init (MIC1/MIC2)
    writeReg(addr, 0x00, 0xFF);  // Reset
    delay(5);
    writeReg(addr, 0x00, 0x41);  // Power up
    writeReg(addr, 0x01, 0x20);  // Clock & MCLK
    writeReg(addr, 0x06, 0x00);  // Power up analog
    writeReg(addr, 0x07, 0x20);
    writeReg(addr, 0x08, 0x10);  // I2S 16-bit
    writeReg(addr, 0x11, 0x60);  // 16-bit I2S format
    writeReg(addr, 0x40, 0x43);  // Analog enable
    writeReg(addr, 0x43, 0x14);  // MIC1 gain
    writeReg(addr, 0x44, 0x14);  // MIC2 gain
    writeReg(addr, 0x4B, 0x00);  // Active-HIGH power-down cleared: enable MIC1/2 modulators
    writeReg(addr, 0x4C, 0xFF);  // Power down unused MIC3/4 modulators
    writeReg(addr, 0x00, 0x71);  // Restart CSM
    writeReg(addr, 0x00, 0x41);
}

}  // namespace

bool initExpanderAndResetLcd() {
    ensureI2c();

    const bool found = probeAddr(kTca9554Addr);
    if (!found) {
        return false;
    }

    // Configure all EXIO pins as outputs
    gExioOut = 0xFF;
    writeReg(kTca9554Addr, kTcaRegOutput, gExioOut);
    writeReg(kTca9554Addr, kTcaRegConfig, 0x00);

    // Hold SD_CS high for SD_MMC mode, pulse LCD_RST low -> high
    setExioBit(Pins::EXIO_SD_CS, true);
    setExioBit(Pins::EXIO_TP_RST, true);
    setExioBit(Pins::EXIO_LCD_RST, false);
    delay(20);
    setExioBit(Pins::EXIO_LCD_RST, true);
    delay(120);
    return true;
}

S3AudioRev detectAudioRev() {
    if (gAudioRev != S3AudioRev::Unknown) {
        return gAudioRev;
    }
    ensureI2c();

    gAudioRev = probeAddr(kEs8311Addr) ? S3AudioRev::V2_ES8311 : S3AudioRev::V1_PCM5101;
    return gAudioRev;
}

bool initAudioCodec() {
    if (gAudioRev == S3AudioRev::Unknown) {
        detectAudioRev();
    }
    if (gAudioRev != S3AudioRev::V2_ES8311) {
        return false;
    }
    ensureI2c();
    initEs8311();
    if (probeAddr(kEs7210AddrPrimary)) {
        initEs7210(kEs7210AddrPrimary);
    } else if (probeAddr(kEs7210AddrAlt)) {
        initEs7210(kEs7210AddrAlt);
    }
    return true;
}

S3AudioRev audioRev() {
    return gAudioRev;
}

void setI2s0Ready(bool ready) {
    gI2s0Ready = ready;
}

bool isI2s0Ready() {
    return gI2s0Ready;
}

const char* boardTag() {
    return (gAudioRev == S3AudioRev::V2_ES8311) ? "S3-1.85-V2" : "S3-1.85-V1";
}

}  // namespace BoardS3

#endif
