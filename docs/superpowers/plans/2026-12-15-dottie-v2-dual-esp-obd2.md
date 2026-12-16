# Dottie v2 Dual-ESP OBD-II Companion Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build Dottie v2 as a unified PlatformIO monorepo with a dedicated Bluetooth Classic ELM327 OBD-II bridge (`obd_esp32dev`) wired over 115200 baud UART to Dottie's Visuals firmware (`visual_esp32dev` 1.28" bench and `visual_esp32s3_185` 1.85" dash) to display 1 selectable live PID, detect confirmed/pending DTCs with offline plain-English descriptions, and clear DTCs via Web UI or 4× button press.

**Architecture:** One PlatformIO monorepo with a shared protocol/catalog library (`lib/dottie_proto/`), OBD2 bridge firmware (`src/obd/`), Visuals firmware ported from Dottie v1 (`src/visual/`), and host Unity tests (`test/`). `obd_esp32dev` handles Bluetooth Classic SPP, clone-safe ELM327 parsing, canonical SI PID math, and an offline `PROGMEM` SAE J2012 DTC dictionary (`<= 160 KB`), communicating via CRC-16 NDJSON over wired UART so the Visuals ESP stays at 60 FPS with zero SD card dependency.

**Tech Stack:** C++17, PlatformIO Core 6.2 (`espressif32@6.9.0`, Arduino framework, Unity native tests), `BluetoothSerial`, `ArduinoJson@7.4.3`, `TFT_eSPI@2.5.43` (`visual_esp32dev`), `GFX Library for Arduino@1.4.9` (`visual_esp32s3_185`), `AnimatedGIF@2.2.3`, Python 3 build scripts (`build_dtc_table.py`, `build_webui.py`, `build_ca_bundle.py`).

**Spec:** `docs/superpowers/specs/2026-12-15-dottie-v2-dual-esp-obd2-design.md`

---

## Global Constraints

- **PlatformIO environments:** `visual_esp32dev`, `visual_esp32s3_185`, `obd_esp32dev`, `native`.
- **Flash budgets:** `visual_esp32dev` `<= 1.375 MB` (`partitions.csv` `0x160000`), `obd_esp32dev` `<= 1.875 MB` (`partitions_obd.csv` `0x1E0000`), `DtcTableData.cpp` `<= 160 KB` (`163840` bytes) in flash.
- **Wired UART link:** `115200 baud`, `8N1`, `<compact-json>*<4-hex-CRC16>\n` (CRC-16/CCITT-FALSE `poly=0x1021`, `init=0xFFFF`), max frame length `1536` bytes.
- **Link supervision:** `obd_esp32dev` emits `st` every `1000 ms` (and on state change); Visuals marks `obdLinkAlive = false` after `3500 ms` silence and pushes `cfg` on link-up or when `st.cfg == false`.
- **Pin safety:** `visual_esp32dev` UART2 `RX=16, TX=17`, `MODE_BTN=14`, `AUX_BTN=0` (NEVER `GPIO 12` MTDI strapping pin); `visual_esp32s3_185` UART `RX=44, TX=43`, `MODE_BTN=0`, `AUX_BTN=-1`; `obd_esp32dev` UART2 `RX=16, TX=17`, status LED `GPIO 2`.
- **Canonical units on UART:** SI/metric (`°C`, `km/h`, `kPa`, `RPM`, `%`, `V`, `g/s`, `deg`); Visuals formats Imperial/Metric per `DottieConfig::speedUnit`.
- **Phase 1 boundaries:** Zero SD card dependency for OBD2 PIDs or SAE DTC translations; plain-English fault text on screen only (no TTS); 1 primary wanted PID at a time; `obd_esp32dev` is USB-flashed only.
- **Windows PlatformIO note:** `C:\Users\rowsw\.platformio` sits outside the workspace; run `python -m platformio` commands with `BypassSandbox: true` when sandbox denies access to `~/.platformio/appstate.json` or toolchain packages.

---

## Review Focus

1. **Cheap ELM327 v2.1 clone quirks:** Clone ignores `ATE0`/`ATS0`, returns `?` on `ATL0`, and prepends `SEARCHING...` with embedded spaces → `Elm327Parser` and `Elm327Client` still extract hex bytes and complete init without infinite retry (Task 4).
2. **CAN ISO-TP multi-frame Mode 03/07 + deduplication:** Multi-frame response (`0: 43 ...`, `1: ...`, `2: ...`) with >2 DTCs, `0000` padding, and duplicate Confirmed+Pending codes → reassembles frames, skips `0000`, and deduplicates with Confirmed (`C`) precedence (Tasks 3 & 4).
3. **Max-capacity `dtc` UART frame:** 12 DTCs with 80-char descriptions serialized into one `dtc` frame → stays `<= 1536` bytes with valid CRC-16 and round-trips without being dropped (Task 2).
4. **Wake-safe & disconnect-safe 4× button clear:** 4× press while asleep, 3×/bouncy press while awake, or 4× while OBD is disconnected → wake absorbs press without clearing, 3× never clears, and 4× while disconnected triggers `"OBD NOT CONNECTED"` feedback without blocking (Tasks 6 & 10).
5. **OBD2 ESP brownout during crank:** `obd_esp32dev` reboots while Visuals stays powered → Visuals marks link down after `3500 ms`, re-pushes `cfg` when `st.cfg == false`, and does not re-trigger the 12 s popup for already-acknowledged DTCs (Task 6).

---

## File Structure

```text
├── platformio.ini                       # 4 envs: visual_esp32dev, visual_esp32s3_185, obd_esp32dev, native
├── partitions.csv                       # 4 MB visual_esp32dev layout (1.375 MB OTA slots + LittleFS)
├── partitions_16mb.csv                  # 16 MB visual_esp32s3_185 layout
├── partitions_obd.csv                   # 4 MB obd_esp32dev layout (1.875 MB OTA slots, no LittleFS)
├── lib/dottie_proto/                    # Shared UART framing, CRC-16, message structs, 17-PID catalog
│   ├── ProtoCrc.h / .cpp
│   ├── ObdTypes.h
│   ├── ProtoFrame.h / .cpp
│   └── PidCatalog.h / .cpp
├── include/obd/ & src/obd/              # OBD2 Bridge firmware (obd_esp32dev)
│   ├── DtcDecoder.h / .cpp              # Mode 03/07 byte-pair & CAN/legacy frame decoder
│   ├── DtcLookup.h / .cpp               # PROGMEM binary search + manufacturer category fallback
│   ├── DtcTableData.cpp                 # Generated compressed SAE J2012 generic DTC table (<= 160 KB)
│   ├── Elm327Parser.h / .cpp            # Clone-safe response sanitizer, ISO-TP reassembly, ATRV/MIL
│   ├── Elm327Client.h / .cpp            # Non-blocking ELM327 state machine + IElmTransport interface
│   ├── BtClassicManager.h / .cpp        # BluetoothSerial master + discovery + PIN fallback + backoff
│   ├── ObdUartBridge.h / .cpp           # Serial2 NDJSON heartbeat, cfg/cmd RX, pid/dtc/ack TX
│   └── main_obd.cpp                     # obd_esp32dev setup/loop + GPIO 2 status LED
├── include/visual/ & src/visual/        # Visuals firmware (ported from v1 + OBD2 UI/link)
│   ├── Pins.h                           # Board pins (v1 + OBD UART2 + AUX_BTN on GPIO 0 / -1)
│   ├── ConfigModel.h / .cpp             # Extended with DisplayMode::WantedPid/DtcViewer & OBD BT/PID cfg
│   ├── ConfigStore.h / .cpp             # NVS persistence for v2 fields
│   ├── ButtonController.h / .cpp        # Debounced 1x/2x/4x/LongPress + optional AUX_BTN state machine
│   ├── ObdLink.h / .cpp                 # Visuals UART2 client, 3500 ms watchdog, new-DTC popup tracker
│   ├── DisplayGeometry.h                # Resolution/shape abstraction (240x240, 360x360, future 480x480/rect)
│   ├── SensorSnapshot.h                 # Extended with ObdSnapshot
│   ├── SimulatorOverride.h / .cpp       # Extended with desk OBD PID & DTC simulation
│   ├── PersonalityEngine.h / .cpp       # Extended with ObdAlert reaction + OBD speed input
│   ├── BuzzerSequencer.h / .cpp         # Extended with DtcAlert & DtcCleared tones
│   ├── AutoSleepTracker.h / .cpp        # Wakes on OBD speed > 0
│   ├── Renderer.h / .cpp                # Companion + WantedPid + DtcViewer + 12s popup + Clear toasts
│   ├── WebPortal.h / .cpp               # Extended with /api/obd* & OBD sim endpoints
│   ├── WebUiHtml.h                      # Generated gzipped Web UI header
│   ├── SensorHub.h / .cpp               # IMU/Mic + ButtonController (GPS UART disabled when OBD UART active)
│   └── main_visual.cpp                  # Visuals setup/loop wiring ObdLink, buttons, popup, Renderer
├── scripts/
│   ├── sae_dtc_generic.tsv              # Public generic SAE J2012 DTC dataset
│   ├── build_dtc_table.py               # Generates DtcTableData.cpp (--check supported)
│   ├── build_webui.py                   # Generates include/visual/WebUiHtml.h (--check supported)
│   └── build_ca_bundle.py               # Generates RootCaBundle.h from certs/
├── web/index.html                       # Mobile Web UI (Live | OBD2 | Simulate | GIFs | OTA | Settings)
├── test/                                # Host Unity unit tests (pio test -e native)
└── README.md                            # Dual-ESP wiring, build, button & bench-test guide
```

---

### Task 1: Project Scaffold, Git Repo & Dottie v1 Portable Visuals Baseline

**Files:**
- Create: `platformio.ini`, `partitions.csv`, `partitions_16mb.csv`, `partitions_obd.csv`, `.gitignore`, `.gitattributes`, `LICENSE`
- Create: `include/visual/*`, `src/visual/*`, `certs/*`, `scripts/build_ca_bundle.py`, `scripts/build_webui.py`, `web/index.html`, `src/obd/main_obd.cpp`
- Port: `test/test_config_and_solar/test_main.cpp`, `test/test_imu_and_beat/test_main.cpp`, `test/test_personality/test_main.cpp`, `test/test_buzzer_and_sim/test_main.cpp`, `test/test_renderer_fps/test_main.cpp`

**Interfaces:**
- Consumes: Dottie v1 source files in `C:\Projects\Mochi wannabe`.
- Produces: Compilable PlatformIO monorepo with 4 environments (`visual_esp32dev`, `visual_esp32s3_185`, `obd_esp32dev`, `native`), `partitions_obd.csv` (`app0`/`app1` at `0x1E0000` each), and passing baseline `native` Unity tests.

- [ ] **Step 1: Initialize Git repository & root config files**
  Create `.gitignore` (ignore `.pio/`, `__pycache__/`, `.superpowers/`), `.gitattributes`, `LICENSE`, `partitions.csv`, `partitions_16mb.csv` (copied from `C:\Projects\Mochi wannabe`), and `partitions_obd.csv` (`nvs` `0x5000`, `otadata` `0x2000`, `app0` `0x1E0000`, `app1` `0x1E0000`, `coredump` `0x10000`).

- [ ] **Step 2: Create `platformio.ini` with 4 environments**
  Configure `[env:visual_esp32dev]` (`-DDOTTIE_OBD_UART=1`, `build_src_filter = +<visual/>`, `include/visual` include path), `[env:visual_esp32s3_185]` (`-DDOTTIE_BOARD_S3_185=1 -DDOTTIE_OBD_UART=1`, `build_src_filter = +<visual/>`), `[env:obd_esp32dev]` (`board_build.partitions = partitions_obd.csv`, `ArduinoJson@7.4.3`, `build_src_filter = +<obd/>`, `include/obd` include path), and `[env:native]` (`-std=c++17 -DDOTTIE_NATIVE_TEST=1`, `lib_deps = bblanchon/ArduinoJson@7.4.3`, explicit `build_src_filter` for testable `visual/`, `obd/`, and `lib/dottie_proto/` units).

- [ ] **Step 3: Port Dottie v1 Visuals baseline & stub `src/obd/main_obd.cpp`**
  Copy v1 headers/sources into `include/visual/` and `src/visual/` (renaming `src/visual/main.cpp` to `src/visual/main_visual.cpp`), copy `certs/`, `scripts/`, `web/`, and the 5 v1 `test/` suites (adjusting include paths if needed), and create a minimal `setup()`/`loop()` stub in `src/obd/main_obd.cpp`.

- [ ] **Step 4: Run native baseline tests**
  Run: `python -m platformio test -e native`
  Expected: All 5 ported v1 test suites build and PASS.

- [ ] **Step 5: Commit baseline scaffold**
  ```bash
  git init
  git add .
  git commit -m "chore: scaffold dual-esp monorepo and port Dottie v1 baseline"
  ```

---

### Task 2: Shared UART Protocol & 17-PID Catalog (`lib/dottie_proto/`)

**Files:**
- Create: `lib/dottie_proto/ProtoCrc.h`, `lib/dottie_proto/ProtoCrc.cpp`
- Create: `lib/dottie_proto/ObdTypes.h`
- Create: `lib/dottie_proto/ProtoFrame.h`, `lib/dottie_proto/ProtoFrame.cpp`
- Create: `lib/dottie_proto/PidCatalog.h`, `lib/dottie_proto/PidCatalog.cpp`
- Create: `test/test_dottie_proto/test_main.cpp`

**Interfaces:**
- Consumes: `ArduinoJson@7.4.3`.
- Produces:
  - `uint16_t ProtoCrc::ccittFalse(const uint8_t* data, size_t len)`
  - `struct ObdDtcEntry { char code[6]; char status; char desc[81]; }` (`'C'` or `'P'`)
  - `struct ObdStatusMsg`, `struct ObdPidMsg`, `struct ObdDtcMsg` (`kMaxDtcs = 12`, `kMaxDescLen = 80`), `struct ObdAckMsg`, `struct ObdCfgMsg`, `struct ObdCmdMsg`
  - `struct ObdSnapshot` (combined visual-side state)
  - `ProtoFrame::kMaxFrameLen = 1536`
  - `bool ProtoFrame::encode(const char* json, char* out, size_t outCap)`
  - `bool ProtoFrame::validateAndExtract(const char* line, size_t len, const char*& jsonStart, size_t& jsonLen)`
  - Typed encoders/decoders: `encodeStatus`, `encodePid`, `encodeDtc`, `encodeAck`, `encodeCfg`, `encodeCmd`, and `decodeMessage(...)`
  - `struct PidMeta { uint8_t id; const char* shortName; const char* metricUnit; const char* imperialUnit; float minVal; float maxVal; float warnVal; bool warnLow; uint8_t decimals; }`
  - `const PidMeta* PidCatalog::findById(uint8_t pid)`, `size_t count()`, `const PidMeta* byIndex(size_t idx)`
  - `bool PidCatalog::decodeMode01(uint8_t pid, const uint8_t* data, size_t len, float& outSiVal)`
  - `float PidCatalog::toDisplayValue(uint8_t pid, float siVal, bool imperial)`
  - `const char* PidCatalog::unitLabel(uint8_t pid, bool imperial)`
  - `bool PidCatalog::isSupportedInMask(const char* sup24Hex, uint8_t pid)`

- [ ] **Step 1: Write failing tests in `test/test_dottie_proto/test_main.cpp`**
  Assert:
  - `ProtoCrc::ccittFalse("123456789", 9) == 0x29B1`.
  - `ProtoFrame::encode` + `validateAndExtract` round-trips valid JSON; rejects mutated byte, missing `*XXXX`, and lines `> 1536` bytes.
  - Round-trip encode/decode for `st`, `pid` (including 24-hex-char `sup`), `dtc`, `ack`, `cfg`, `cmd`.
  - **Review Focus #3 test:** `ObdDtcMsg` with `tot = 12` and 12 entries each having 80-char descriptions encodes to `<= 1536` bytes and decodes back with all 12 entries intact.
  - `PidCatalog::count() == 17`; `decodeMode01` produces exact SI values for all 16 Mode 01 PIDs (`0x0C` `{0x1A,0xF8}` -> `1726.0`, `0x05` `{0x82}` -> `90.0`, `0x06` `{0x80}` -> `0.0`, `0x42` `{0x35,0x20}` -> `13.6`, etc.); `toDisplayValue` converts `90.0 °C -> 194.0 °F`, `100 km/h -> 62.137 MPH`, `100 kPa -> 14.504 PSI`; `isSupportedInMask` checks `0x05` (`0100`), `0x2F` (`0120`), `0x42` & `0x46` (`0140`), and always returns `true` for `0xFE`.

- [ ] **Step 2: Run test to verify it fails**
  Run: `python -m platformio test -e native -f test_dottie_proto`
  Expected: FAIL (missing headers/sources).

- [ ] **Step 3: Implement `ProtoCrc`, `ObdTypes`, `ProtoFrame`, and `PidCatalog` in `lib/dottie_proto/`**
  Use static `ArduinoJson::JsonDocument` / `StaticJsonDocument` serialization with zero heap churn on hot paths, clamp DTC descriptions to 80 chars, and implement all 17 PID formulas from spec Section 6.

- [ ] **Step 4: Run test to verify it passes**
  Run: `python -m platformio test -e native -f test_dottie_proto`
  Expected: PASS (all assertions green).

- [ ] **Step 5: Commit**
  ```bash
  git add lib/dottie_proto test/test_dottie_proto
  git commit -m "feat(proto): add CRC-16 NDJSON UART protocol and 17-PID catalog"
  ```

---

### Task 3: Offline SAE J2012 DTC Decoder & Compressed Flash Dictionary

**Files:**
- Create: `scripts/sae_dtc_generic.tsv`, `scripts/build_dtc_table.py`
- Create: `include/obd/DtcDecoder.h`, `src/obd/DtcDecoder.cpp`
- Create: `include/obd/DtcLookup.h`, `src/obd/DtcLookup.cpp`, `src/obd/DtcTableData.cpp`
- Create: `test/test_obd_dtc/test_main.cpp`

**Interfaces:**
- Consumes: `ObdTypes.h` (`ObdDtcEntry`).
- Produces:
  - `bool DtcLookup::packCode(const char* code5, uint16_t& outPacked)` & `void unpackCode(uint16_t packed, char outCode5[6])`
  - `bool DtcLookup::lookupDescription(uint16_t packed, char* outBuf, size_t outCap)` (returns `true` if exact generic SAE hit, `false` after writing category fallback `"Manufacturer Powertrain Code"` / Chassis / Body / Network so `outBuf` is never empty)
  - `size_t DtcLookup::tableSizeBytes()` (for flash budget test)
  - `size_t DtcDecoder::parseModeBytes(uint8_t modeResponseByte, const uint8_t* bytes, size_t len, bool isCanCountPrefixed, uint16_t* outPacked, size_t maxCodes)`
  - `size_t DtcDecoder::mergeConfirmedAndPending(const uint16_t* confirmed, size_t cCount, const uint16_t* pending, size_t pCount, ObdDtcEntry* outEntries, size_t maxEntries, uint16_t& outTotalCount)`

- [ ] **Step 1: Create `scripts/sae_dtc_generic.tsv` and `scripts/build_dtc_table.py`**
  Include a clean public generic SAE J2012 dataset (`P0xxx`, `P2xxx`, `C0xxx`, `B0xxx`, `U0xxx`, ~3,500+ codes, explicitly including `P0174\tSystem Too Lean (Bank 2)`, `P0171\tSystem Too Lean (Bank 1)`, `P0300\tRandom/Multiple Cylinder Misfire Detected`, `P0420\tCatalyst System Efficiency Below Threshold (Bank 1)`). Write `build_dtc_table.py` with `--check` mode to pack sorted 16-bit codes + token-compressed strings (`<= 80` chars each) into `src/obd/DtcTableData.cpp` (`<= 163840` bytes total). Run `python scripts/build_dtc_table.py` to generate `src/obd/DtcTableData.cpp`.

- [ ] **Step 2: Write failing tests in `test/test_obd_dtc/test_main.cpp`**
  Assert:
  - `DtcLookup::tableSizeBytes() <= 163840u`.
  - `packCode`/`unpackCode` round-trip `P0174`, `C0035`, `B0100`, `U0100`.
  - `lookupDescription` for `P0174` returns `true` and `"System Too Lean (Bank 2)"`.
  - `lookupDescription` for manufacturer code `P1456` returns `false` and `"Manufacturer Powertrain Code"` (and `C1234`/`B1234`/`U1234` return Chassis/Body/Network fallbacks).
  - **Review Focus #2 test:** `parseModeBytes` parses CAN count-prefixed `43 03 01 74 03 00 00 00` (extracts `P0174`, `P0300`, skips `0000`) and non-CAN `43 01 71 00 00 00 00`, and `mergeConfirmedAndPending` deduplicates `P0174` present in both Confirmed and Pending into a single `'C'` entry.

- [ ] **Step 3: Run test to verify it fails**
  Run: `python -m platformio test -e native -f test_obd_dtc`
  Expected: FAIL.

- [ ] **Step 4: Implement `DtcLookup` and `DtcDecoder` in `src/obd/`**
  Implement binary search over `PROGMEM` sorted packed code table, token expansion into `outBuf` (native-safe `pgm_read_*` compatibility), and CAN/non-CAN Mode 03/07 byte decoding.

- [ ] **Step 5: Run tests & table check**
  Run: `python scripts/build_dtc_table.py --check; python -m platformio test -e native -f test_obd_dtc`
  Expected: `--check` returns 0 and all Unity tests PASS.

- [ ] **Step 6: Commit**
  ```bash
  git add scripts/sae_dtc_generic.tsv scripts/build_dtc_table.py include/obd src/obd test/test_obd_dtc
  git commit -m "feat(obd): add SAE J2012 DTC decoder and compressed flash dictionary"
  ```

---

### Task 4: Clone-Safe ELM327 Response Sanitizer & Non-Blocking State Machine

**Files:**
- Create: `include/obd/Elm327Parser.h`, `src/obd/Elm327Parser.cpp`
- Create: `include/obd/Elm327Client.h`, `src/obd/Elm327Client.cpp`
- Create: `test/test_elm327/test_main.cpp`

**Interfaces:**
- Consumes: `PidCatalog` (`lib/dottie_proto/`), `DtcDecoder`, `DtcLookup`.
- Produces:
  - `enum class ElmParseStatus : uint8_t { Ok, NoData, BusError, UnknownCmd, Empty }`
  - `ElmParseStatus Elm327Parser::sanitizeAndExtractBytes(const char* raw, uint8_t* outBytes, size_t maxBytes, size_t& outLen, bool& outIsCanMultiFrame)`
  - `bool Elm327Parser::parseAtrv(const char* raw, float& outVolts)`
  - `bool Elm327Parser::parseMilStatus(const uint8_t* mode0101Bytes, size_t len, bool& outMil)`
  - `class IElmTransport { public: virtual ~IElmTransport() = default; virtual bool isConnected() const = 0; virtual bool writeLine(const char* cmd) = 0; virtual int readByte() = 0; }`
  - `enum class ElmState : uint8_t { Idle, Init, Ready, Error }`
  - `class Elm327Client`:
    - `void begin(IElmTransport& transport)`
    - `void update(uint32_t nowMs)`
    - `void setWantedPid(uint8_t pid)`
    - `void requestClearDtc()`
    - `void requestScanDtc()`
    - `ElmState state() const`, `const char* protocolName() const`, `const char* lastError() const`, `bool hasActiveDtcs() const`
    - `bool consumePidEvent(ObdPidMsg& outMsg)`
    - `bool consumeDtcEvent(ObdDtcMsg& outMsg)`
    - `bool consumeAckEvent(ObdAckMsg& outMsg)`

- [ ] **Step 1: Write failing tests in `test/test_elm327/test_main.cpp`**
  Using a deterministic mock `IElmTransport`, assert:
  - **Review Focus #1 test:** Clone echoes `"ATE0\rOK\r>"`, returns `"?"` on `ATL0`, includes spaces `"41 05 82\r>"` despite `ATS0`, and emits `"SEARCHING...\r41 00 BE 3F A8 13\r>"` → `Elm327Client` reaches `ElmState::Ready` and decodes `0x05 -> 90.0f`.
  - **Review Focus #2 test:** CAN ISO-TP multi-frame Mode 03 (`"0: 43 04 01 74 03 00\r1: 04 20 01 71 00 00\r>"`) extracts 4 DTCs (`P0174`, `P0300`, `P0420`, `P0171`).
  - Background companion polling schedules `0x0C` (RPM), `0x0D` (Speed), `0x05` (Coolant) on a 1:4 ratio around the wanted PID.
  - `requestClearDtc()` while disconnected emits `ack(clear_dtc, ok=false, "OBD Not Connected")`; while ready sends `"04"`, waits `400 ms`, re-polls Mode 03 + Mode 07, and emits `ack(ok=true)` + updated `dtc`.
  - 3 consecutive `CAN ERROR` / timeouts trigger re-init (`ATZ`) without hanging.

- [ ] **Step 2: Run test to verify it fails**
  Run: `python -m platformio test -e native -f test_elm327`
  Expected: FAIL.

- [ ] **Step 3: Implement `Elm327Parser` and `Elm327Client` in `src/obd/`**
  Implement exact timeouts (`ATZ 2500 ms`, `ATSP0/0100 8000 ms`, PID `1500 ms`, Mode 03/07/04 `3000 ms`, Mode 04 settle `400 ms`, periodic DTC `10000 ms`) and `0100`/`0120`/`0140` probe chaining for the 24-hex-char `sup` bitmask.

- [ ] **Step 4: Run test to verify it passes**
  Run: `python -m platformio test -e native -f test_elm327`
  Expected: PASS.

- [ ] **Step 5: Commit**
  ```bash
  git add include/obd src/obd test/test_elm327
  git commit -m "feat(obd): implement clone-safe ELM327 parser and state machine"
  ```

---

### Task 5: OBD2 Bridge Firmware (`obd_esp32dev`) — BT Classic, UART Link & Main

**Files:**
- Create: `include/obd/BtClassicManager.h`, `src/obd/BtClassicManager.cpp`
- Create: `include/obd/ObdUartBridge.h`, `src/obd/ObdUartBridge.cpp`
- Modify: `src/obd/main_obd.cpp`

**Interfaces:**
- Consumes: `IElmTransport`, `Elm327Client`, `ProtoFrame` (`lib/dottie_proto/`).
- Produces: Complete `obd_esp32dev` firmware with `BtClassicManager` (master SPP, MAC/name + fallback list, PIN `"1234"`/`"0000"`, `2s -> 5s -> 10s` backoff), `ObdUartBridge` (`Serial2` `RX=16, TX=17, 115200 8N1`, `1000 ms` `st` heartbeat), and `GPIO 2` status LED patterns.

- [ ] **Step 1: Implement `BtClassicManager`**
  Implement `IElmTransport` around `BluetoothSerial`: `begin()`, `setTarget(const char* name, const char* mac, const char* pin)`, `update(uint32_t nowMs)`, `btStateStr()` (`"off"|"scan"|"conn"|"up"`), `connectedMac()`. Ensure reconnect/discovery uses non-blocking state transitions or short bounded steps with `2s → 5s → 10s` backoff.

- [ ] **Step 2: Implement `ObdUartBridge` and `src/obd/main_obd.cpp`**
  Wire `Serial2` (`RX=16, TX=17, 115200 8N1`) to receive `cfg` and `cmd` (`clear_dtc`, `scan_dtc`, `reconnect_bt`), emit `st` every `1000 ms` and on state changes, forward `pid`/`dtc`/`ack` events, and drive `GPIO 2` LED (1 Hz slow blink = disconnected, 4 Hz fast blink = connecting/init, solid = ready, double-flash = DTC present).

- [ ] **Step 3: Build `obd_esp32dev` and verify flash budget**
  Run: `python -m platformio run -e obd_esp32dev`
  Expected: Build succeeds and Program flash size is `<= 1966080` bytes (`1.875 MB` slot).

- [ ] **Step 4: Commit**
  ```bash
  git add include/obd src/obd
  git commit -m "feat(obd): add Bluetooth Classic manager, UART bridge, and main loop"
  ```

---

### Task 6: Visuals Config, Multi-Click Button Controller & OBD2 UART Link

**Files:**
- Modify: `include/visual/ConfigModel.h`, `src/visual/ConfigModel.cpp`, `src/visual/ConfigStore.cpp`, `include/visual/Pins.h`
- Create: `include/visual/ButtonController.h`, `src/visual/ButtonController.cpp`
- Create: `include/visual/ObdLink.h`, `src/visual/ObdLink.cpp`
- Modify: `include/visual/SensorSnapshot.h`, `include/visual/SimulatorOverride.h`, `src/visual/SimulatorOverride.cpp`
- Create: `test/test_buttons_and_obd_link/test_main.cpp`

**Interfaces:**
- Consumes: `lib/dottie_proto/` (`ProtoFrame`, `ObdTypes.h`, `PidCatalog`).
- Produces:
  - `enum class DisplayMode : uint8_t { Companion = 0, WantedPid = 1, DtcViewer = 2 }` (replaces v1 `Speedometer` enum value; `sanitizeConfig` clamps `<= 2`)
  - `DottieConfig` additions: `uint8_t wantedPid` (default `0x0C`), `char btName[33]` (`"OBDII"`), `char btMac[18]` (`""`), `char btPin[9]` (`"1234"`)
  - `Pins::OBD_RX` (`16` on `esp32dev`, `44` on `s3_185`), `Pins::OBD_TX` (`17` on `esp32dev`, `43` on `s3_185`), `Pins::AUX_BTN` (`0` on `esp32dev`, `-1` on `s3_185`)
  - `enum class ButtonAction : uint8_t { None = 0, ShortPress, DoublePress, QuadPress, LongPress, AuxShortPress, AuxLongPress }`
  - `class ButtonController { public: void reset(bool modePressed, bool auxPressed, uint32_t nowMs); ButtonAction update(bool modePressed, bool auxPressed, uint32_t nowMs); }`
  - `class ObdLink`:
    - `void feedBytes(const uint8_t* data, size_t len, uint32_t nowMs)`
    - `void update(uint32_t nowMs, const DottieConfig& cfg)`
    - `bool takePendingTx(char* outBuf, size_t outCap)`
    - `void queueCommand(const char* op)`
    - `void queueConfig(const DottieConfig& cfg)`
    - `const ObdSnapshot& snapshot() const`
    - `bool consumeNewDtcAlert()`
    - `bool consumeAck(ObdAckMsg& outAck)`
  - `SimulatorOverride::setObdPid(...)`, `setObdDtcs(...)`, `clearObdDtcs(...)`

- [ ] **Step 1: Write failing tests in `test/test_buttons_and_obd_link/test_main.cpp`**
  Assert:
  - `ConfigModel` defaults (`wantedPid=0x0C`, `btName="OBDII"`, `btPin="1234"`) and `sanitizeConfig` invalid-PID fallback to `0x0C`.
  - `ButtonController` (`30 ms` debounce, `1200 ms` long press, `380 ms` click window): 1× -> `ShortPress`, 2× -> `DoublePress`, **Review Focus #4:** 3× -> `None` (never triggers `QuadPress`), 4× -> `QuadPress` immediately on 4th release, hold `>= 1200 ms` -> `LongPress`, `AUX_BTN` short/long -> `AuxShortPress`/`AuxLongPress`.
  - `ObdLink` parses valid `st`, `pid`, `dtc`, `ack` frames; marks `linkAlive = false` after `3500 ms` silence; **Review Focus #5:** when `st.cfg == false` (OBD reboot), queues a fresh `cfg` frame and does NOT re-fire `consumeNewDtcAlert()` for the same `P0174` DTC already acknowledged before reboot.

- [ ] **Step 2: Run test to verify it fails**
  Run: `python -m platformio test -e native -f test_buttons_and_obd_link`
  Expected: FAIL.

- [ ] **Step 3: Implement `ConfigModel`, `ConfigStore`, `Pins`, `ButtonController`, `ObdLink`, `SensorSnapshot`, `SimulatorOverride`**
  Ensure `ObdLink` uses a `1536`-byte RX line buffer and tracks the acknowledged DTC code+status set to prevent duplicate popups across polls or OBD reboots.

- [ ] **Step 4: Run tests to verify they pass**
  Run: `python -m platformio test -e native -f test_buttons_and_obd_link`
  Expected: PASS (also re-run `test_config_and_solar` and update any v1 `DisplayMode::Speedometer` references to `DisplayMode::WantedPid`).

- [ ] **Step 5: Commit**
  ```bash
  git add include/visual src/visual test/test_buttons_and_obd_link test/test_config_and_solar
  git commit -m "feat(visual): add OBD2 config, multi-click button controller, and ObdLink"
  ```

---

### Task 7: PersonalityEngine, BuzzerSequencer & AutoSleep OBD2 Integration

**Files:**
- Modify: `include/visual/PersonalityEngine.h`, `src/visual/PersonalityEngine.cpp`
- Modify: `include/visual/BuzzerSequencer.h`, `src/visual/BuzzerSequencer.cpp`
- Modify: `src/visual/AutoSleepTracker.cpp`
- Modify: `test/test_personality/test_main.cpp`, `test/test_buzzer_and_sim/test_main.cpp`

**Interfaces:**
- Consumes: `SensorSnapshot`, `ObdSnapshot`, `DottieConfig`.
- Produces:
  - `ReactionState::ObdAlert`
  - `SoundEvent::DtcAlert`, `SoundEvent::DtcCleared`
  - `PersonalityEngine::update(const SensorSnapshot& snap, const ObdSnapshot& obd, const DottieConfig& cfg, uint32_t nowMs)` (overload or default `ObdSnapshot{}` parameter so existing tests stay clean)
  - `AutoSleepTracker::update(...)` wakes on `obd.linkAlive && obd.speedKmh > 2.0f`.

- [ ] **Step 1: Add failing unit tests in `test/test_personality/test_main.cpp` and `test/test_buzzer_and_sim/test_main.cpp`**
  Assert:
  - `obd.coolantC >= 105.0f` (when `obd.linkAlive`) triggers `ReactionState::ObdAlert`.
  - `obd.speedKmh >= cfg.highwayThresholdKmh` triggers `ReactionState::HighSpeed` in `Companion` mode even without GPS.
  - `AutoSleepTracker` wakes when `obd.speedKmh > 2.0f`.
  - `BuzzerSequencer` enqueues and plays non-zero notes for `SoundEvent::DtcAlert` and `SoundEvent::DtcCleared`.

- [ ] **Step 2: Run tests to verify they fail**
  Run: `python -m platformio test -e native -f test_personality; python -m platformio test -e native -f test_buzzer_and_sim`
  Expected: FAIL.

- [ ] **Step 3: Implement `PersonalityEngine`, `BuzzerSequencer`, and `AutoSleepTracker` updates**
  Keep high-G safety reactions (`HardBrake`, `Scared`, `HardCorner*`) higher priority than `ObdAlert`.

- [ ] **Step 4: Run tests to verify they pass**
  Run: `python -m platformio test -e native -f test_personality; python -m platformio test -e native -f test_buzzer_and_sim`
  Expected: PASS.

- [ ] **Step 5: Commit**
  ```bash
  git add include/visual src/visual test/test_personality test/test_buzzer_and_sim
  git commit -m "feat(visual): integrate OBD2 alerts, speed, and DTC tones into core behavior"
  ```

---

### Task 8: DisplayGeometry & Renderer (`WantedPid`, `DtcViewer`, DTC Popup & Toasts)

**Files:**
- Create: `include/visual/DisplayGeometry.h`
- Modify: `include/visual/Renderer.h`, `src/visual/Renderer.cpp`
- Modify: `test/test_renderer_fps/test_main.cpp`

**Interfaces:**
- Consumes: `DottieCanvas`, `PersonalityOutput`, `SensorSnapshot`, `ObdSnapshot`, `PidCatalog` (`lib/dottie_proto/`).
- Produces:
  - `struct DisplayGeometry { int16_t width; int16_t height; bool isRound; int16_t safeMarginPx; static DisplayGeometry fromCanvas(const DottieCanvas& c); }`
  - `struct VisualOverlayState { bool dtcPopupActive; uint8_t dtcPageIndex; const char* toastTitle; const char* toastDetail; bool toastError; }`
  - `DirtyRect Renderer::renderFrame(DottieCanvas& spr, const PersonalityOutput& p, const SensorSnapshot& snap, const ObdSnapshot& obd, const DottieConfig& cfg, bool isNight, uint32_t nowMs, GifPlayer* gifPlayer = nullptr, const VisualOverlayState* overlay = nullptr)`

- [ ] **Step 1: Add failing renderer tests in `test/test_renderer_fps/test_main.cpp`**
  Assert:
  - `DisplayGeometry::fromCanvas` computes `240×240` (`safeMarginPx = 14`) and `360×360` (`safeMarginPx = 20`).
  - Rendering `DisplayMode::WantedPid` (live coolant, offline link, unsupported PID), `DisplayMode::DtcViewer` (with `P0174 — System Too Lean (Bank 2)` and empty `"ALL CLEAR"`), and `VisualOverlayState` popup/toast all fit well within the `16667 us` (60 FPS) frame budget at both `240×240` and `360×360` (on native mock `DottieCanvas`, also assert the rendered text buffers include `"P0174"` and `"System Too Lean"`).

- [ ] **Step 2: Run test to verify it fails**
  Run: `python -m platformio test -e native -f test_renderer_fps`
  Expected: FAIL.

- [ ] **Step 3: Implement `DisplayGeometry.h` and `Renderer` v2 screens**
  Implement:
  - `Companion` subtle `⚠ N DTC` pill badge when `obd.dtcCount > 0`.
  - `WantedPid` single-PID radial gauge (top short name, center formatted Imperial/Metric value + unit, `accent → warn → alert` arc, bottom OBD status dot + `⚠` badge).
  - `DtcViewer` & 12 s alert popup (`CONFIRMED` red / `PENDING` amber pill, bold code, circular-safe word-wrapped plain-English text, `1 / N` footer, green `ALL CLEAR` when empty).
  - Transient Clear DTC overlays (`"CLEARING DTCs..."`, `"DTCs CLEARED"`, `"OBD NOT CONNECTED"`, `"CLEAR FAILED"`).

- [ ] **Step 4: Run test to verify it passes**
  Run: `python -m platformio test -e native -f test_renderer_fps`
  Expected: PASS.

- [ ] **Step 5: Commit**
  ```bash
  git add include/visual src/visual test/test_renderer_fps
  git commit -m "feat(renderer): add DisplayGeometry, WantedPid gauge, and plain-English DTC viewer"
  ```

---

### Task 9: WebPortal REST API & Mobile Web UI (`OBD2` Tab + Desk Simulator)

**Files:**
- Modify: `include/visual/WebPortal.h`, `src/visual/WebPortal.cpp`
- Modify: `web/index.html`, `include/visual/WebUiHtml.h`

**Interfaces:**
- Consumes: `ObdLink`, `PidCatalog`, `DottieConfig`, `SimulatorOverride`.
- Produces:
  - `WebPortal` endpoints: `GET /api/obd`, `POST /api/obd/clear`, `POST /api/obd/scan`, `POST /api/obd/reconnect`, extended `GET/POST /api/config` (`wantedPid`, `btName`, `btMac`, `btPin`), extended `POST /api/simulate` (OBD PID + DTC presets including `P0174`).
  - `WebPortal::consumeClearDtcRequest()`, `consumeScanDtcRequest()`, `consumeReconnectBtRequest()` (or direct `ObdLink&` reference passed in `WebPortal::begin(...)`).

- [ ] **Step 1: Extend `WebPortal` REST endpoints**
  Pass `ObdLink&` into `WebPortal::begin(...)`. Implement `GET /api/obd` (link/BT/ELM status, protocol, wanted PID value+unit, `sup` bitmask, full `dtcs` array), `POST /api/obd/clear`, `POST /api/obd/scan`, `POST /api/obd/reconnect`, `wantedPid`/`btName`/`btMac`/`btPin` in `/api/config`, and OBD simulation actions in `/api/simulate`.

- [ ] **Step 2: Update `web/index.html` and regenerate `include/visual/WebUiHtml.h`**
  Add the **`OBD2`** tab (`Live | OBD2 | Simulate | GIFs | OTA | Settings`) with live status badges, 17-PID selector (highlighting supported PIDs), Imperial/Metric unit toggle, Confirmed/Pending DTC list, **Clear DTCs (Mode 04)** button with confirmation dialog, Bluetooth target fields, and OBD2 desk simulator controls. Run `python scripts/build_webui.py`.

- [ ] **Step 3: Verify Web UI header check**
  Run: `python scripts/build_webui.py --check`
  Expected: `OK: WebUiHtml.h up to date`.

- [ ] **Step 4: Commit**
  ```bash
  git add include/visual/WebPortal.h src/visual/WebPortal.cpp web/index.html include/visual/WebUiHtml.h
  git commit -m "feat(web): add OBD2 tab, DTC clear API, and OBD desk simulator"
  ```

---

### Task 10: Visuals Main Wiring, 3-Target Build Verification & README

**Files:**
- Modify: `include/visual/SensorHub.h`, `src/visual/SensorHub.cpp`, `src/visual/main_visual.cpp`
- Create/Update: `README.md`

**Interfaces:**
- Consumes: `ObdLink`, `ButtonController`, `PersonalityEngine`, `Renderer`, `WebPortal`, `BuzzerAudio`, `AutoSleepTracker`.
- Produces: Complete end-to-end `visual_esp32dev` and `visual_esp32s3_185` firmware + updated `README.md`.

- [ ] **Step 1: Update `SensorHub` and `main_visual.cpp`**
  Guard `Serial2` GPS init in `SensorHub.cpp` behind `#if !defined(DOTTIE_OBD_UART)` so `Serial2` (`Pins::OBD_RX`/`Pins::OBD_TX` @ 115200 8N1) is owned by `ObdLink`. Wire `ButtonController` in `main_visual.cpp`:
  - **Review Focus #4:** Any press while `gScreenOff` only wakes the screen without mutating mode or clearing DTCs.
  - `ShortPress`: dismisses 12 s DTC popup if active; else cycles `Companion → WantedPid → DtcViewer`.
  - `DoublePress`: steps PID in `WantedPid`, steps DTC in `DtcViewer`, toggles mute in `Companion`.
  - `QuadPress`: if `!obd.linkAlive || !obd.elmReady` shows `"OBD NOT CONNECTED"` toast (2 s); else shows `"CLEARING DTCs..."`, sends `clear_dtc`, and updates to `"DTCs CLEARED"` or `"CLEAR FAILED"` on `ack`.
  - `LongPress`: toggles `manualNight`.
  - `AuxShortPress` / `AuxLongPress`: steps PID/DTC or sends `scan_dtc`.
  - `ObdLink::consumeNewDtcAlert()` plays `SoundEvent::DtcAlert` and starts the 12 s DTC popup overlay; `DtcViewer` auto-pages every `4 s` when `dtcCount > 1`.

- [ ] **Step 2: Write `README.md`**
  Document the dual-ESP architecture, wiring table (`visual_esp32dev` & `visual_esp32s3_185` ↔ `obd_esp32dev`), 17 supported PIDs, physical button controls (`1×`, `2×`, `4×` clear, `1.2 s` hold, optional `AUX_BTN`), Web UI OBD2 tab, and bench-testing instructions.

- [ ] **Step 3: Run full verification gate**
  Run:
  - `python scripts/build_dtc_table.py --check`
  - `python scripts/build_webui.py --check`
  - `python -m platformio test -e native`
  - `python -m platformio run -e visual_esp32dev` (verify flash `<= 1.375 MB`)
  - `python -m platformio run -e visual_esp32s3_185`
  - `python -m platformio run -e obd_esp32dev` (verify flash `<= 1.875 MB`)
  Expected: All scripts, unit tests, and all 3 firmware builds pass with zero errors and within flash budgets.

- [ ] **Step 4: Commit**
  ```bash
  git add include/visual src/visual README.md
  git commit -m "feat(visual): wire ObdLink, multi-click DTC clear, and verify all 3 ESP targets"
  ```
