# Dottie v2 — Dual-ESP OBD-II Companion & Diagnostic Gauge Design

**Date:** 2026-12-15
**Status:** Draft (Pending Builder Check & User Approval)
**Predecessor:** Dottie v1 (`C:\Projects\Mochi wannabe`)

---

## 1. Intent & Why

Dottie v1 (`C:\Projects\Mochi wannabe`) is a single-ESP32 52 mm round automotive companion gauge (`esp32dev` 1.28" 240×240 GC9A01 or Waveshare `esp32s3_185` 1.85" 360×360 ST77916) that renders animated companion faces, GIF packs, and a speedometer at 60 FPS using local IMU, microphone, and optional UART GPS inputs.

Dottie v2 evolves Dottie into a **dual-ESP32 OBD-II companion and diagnostic gauge** where:
- **ESP #1 (Visuals ESP)** handles all display rendering (60 FPS companion faces, GIF packs, live wanted PID gauge, plain-English DTC alerts/viewer), physical button input, buzzer/speaker audio, and the mobile Wi-Fi Web UI.
- **ESP #2 (OBD2 Bridge ESP)** connects over Bluetooth Classic (SPP) to a cheap ELM327 wireless OBD-II adapter, polls live Mode 01 PIDs and Mode 03/07 DTCs, translates them offline into canonical values and plain-English fault descriptions, and streams them to the Visuals ESP over a wired UART link.

### Why Dual-ESP
1. **Radio Capability:** The Waveshare ESP32-S3-LCD-1.85 (`esp32s3_185`) has BLE only and **no Bluetooth Classic**, whereas cheap ELM327 dongles use Bluetooth Classic SPP. An original ESP32 (`ESP-WROOM-32`) is required for Bluetooth Classic.
2. **Real-Time Isolation:** Cheap ELM327 clones have unpredictable latency (`SEARCHING...`, `NO DATA`, slow ISO 9141 / CAN initialization) and Bluedroid Classic takes ~0.95 MB flash + significant RAM. Offloading Bluetooth Classic and ELM327 parsing to a dedicated ESP32 protects the Visuals ESP's 60 FPS frame budget, keeps the 4 MB 1.28" bench board within flash/RAM limits, and eliminates 2.4 GHz radio coexistence glitches between Bluetooth Classic and the Visuals ESP's Wi-Fi AP/STA Web UI.

### Core User Requirements
- Display **1 wanted live OBD-II PID** at a time on screen.
- Detect and display **Confirmed (Mode 03)** and/or **Pending (Mode 07)** DTC codes when present.
- Display **plain-English fault descriptions on screen** (e.g., `P0174 — System Too Lean (Bank 2)`), without spoken TTS.
- Clear DTCs (Mode 04) via **both** the **Web UI** and a **4× physical button press** (plus support for an optional second physical button).
- Support v1's **1.28" 240×240 GC9A01 (`esp32dev`)** from day one for initial desk/bench testing alongside v1's **1.85" 360×360 ST77916 (`esp32s3_185`)** for dash deployment, while keeping the display/layout layer modular for future **2.1" round (480×480)** and **rectangular (2.8"–4.3")** screens.

---

## 2. Goals, Non-Goals & Anti-Goals

### Goals
- **Unified PlatformIO Monorepo** with 4 environments: `visual_esp32dev`, `visual_esp32s3_185`, `obd_esp32dev`, and `native` (host Unity unit tests).
- **Wired 115200 baud UART link** between Visuals ESP and OBD2 Bridge ESP using a checksummed line-delimited JSON protocol (`lib/dottie_proto/`).
- **Flash-Only Offline SAE J2012 DTC Dictionary** (`P0xxx`, `P2xxx`, `C0xxx`, `B0xxx`, `U0xxx`) and standard Mode 01 PID catalog built into `obd_esp32dev` flash — zero SD card dependency for OBD2 translation.
- **Cheap ELM327 Clone Tolerance:** Resilient to `v1.5`/`v2.1` clone quirks (ignored `ATS0`/`ATE0` commands, `SEARCHING...`, `NO DATA`, `CAN ERROR`, ISO-TP multi-frame CAN responses, and legacy multi-line ISO 9141 / KWP2000 / J1850 responses).
- **Desk/Bench Testability Without a Car:** Web UI Simulate tab supports injecting fake live PID values and Confirmed/Pending DTCs, and the human-readable UART protocol allows injecting test frames directly from a PC serial terminal.

### Non-Goals (Phase 1)
- Spoken TTS voice readout of DTC descriptions.
- Multi-PID grid screens (strictly 1 primary wanted PID at a time).
- SD-card-hosted manufacturer-specific (`P1xxx`, `B1xxx`, `C1xxx`, `U1xxx`) DTC lookup databases.
- BLE or Wi-Fi ELM327 dongles (keep the OBD2 transport interface clean for future addition; implement Bluetooth Classic SPP only in Phase 1).
- 2.1" round (480×480) and rectangular (2.8"–4.3") display drivers (Phase 2 — design clean `DisplayGeometry` / layout abstractions now).
- New 3D-printed dual-ESP enclosure STLs (can follow after bench verification).
- UART-bridged OTA firmware updates for `obd_esp32dev` `[Our call]` (`obd_esp32dev` is USB-flashed in Phase 1; `partitions_obd.csv` reserves dual OTA slots for future use).

### Anti-Goals
- Frame drops or blocking UI waits caused by OBD2 polling or UART traffic.
- Hanging or crashing on boot/loop when the OBD2 ESP is disconnected, the Bluetooth dongle is absent, or the ELM327 returns malformed data.
- Requiring an SD card to translate standard PIDs or generic SAE DTCs.
- Accidental DTC clears from stray single/double button presses or unconfirmed Web UI taps.

---

## 3. Approaches Considered & Decisions

### System Architecture
- **Approach A (Selected): Unified PlatformIO Monorepo + Smart OBD2 Bridge + Checksummed NDJSON UART**
  - `obd_esp32dev` owns Bluetooth Classic SPP, ELM327 state machine, PID math, offline SAE DTC dictionary lookup, and Mode 04 clear.
  - Visuals ESP (`visual_esp32dev` / `visual_esp32s3_185`) owns 60 FPS rendering, animations, buttons, audio, and Web UI, communicating over 115200 baud UART with CRC-16 checksummed NDJSON.
  - *Why:* Keeps the 4 MB 1.28" bench board lean, isolates ELM327 timing from 60 FPS rendering, shares protocol/unit-test code in one repo, and makes bench debugging trivial with a PC serial terminal.
- **Approach B (Rejected): Thin Bluetooth-to-UART Relay**
  - OBD2 ESP32 acts as a dumb serial bridge; Visuals ESP parses raw ELM327 AT responses and stores the DTC dictionary.
  - *Why rejected:* Eats scarce flash/RAM on the 4 MB `visual_esp32dev` board and couples noisy ELM327 timing/quirks into the display firmware.
- **Approach C (Rejected): Smart OBD2 Bridge + Binary UART Across Two Separate Repos**
  - *Why rejected:* Cheap Bluetooth ELM327 adapters poll at ~3–10 Hz, so 115200 baud NDJSON already has huge bandwidth headroom; binary structs + separate repos make bench debugging and protocol versioning harder for no practical gain.

### DTC / PID Translation Storage
- **Route 1 (Selected): Flash-Only (`obd_esp32dev` Internal Flash)**
  - Standard Mode 01 PIDs (~3–4 KB) and generic SAE J2012 DTC dictionary (~100–160 KB compressed in `PROGMEM`) live in `obd_esp32dev` internal flash.
  - *Why:* 100% plug-and-play on bare 1.28" bench setups with no SD module, immune to microSD unseating/corruption in hot vibrating cars, and zero SD bus contention with GIF playback. Brand-specific `P1/P3/C1/B1/U1` codes display a clean category fallback (`Manufacturer Powertrain Code`, etc.).
- **Route 2 (Rejected): SD-Card-Only on Visuals ESP**
  - *Why rejected:* Breaks bare 1.28" bench testing without an SD module and makes English fault translation fail if an SD card is missing or corrupted.
- **Hybrid (Deferred):** Optional SD per-make override layer on Visuals ESP was considered and deferred by user choice in favor of Route 1 simplicity.

---

## 4. Hardware, Pin Mapping & Partition Constraints

### Visuals ESP — `visual_esp32dev` (1.28" 240×240 GC9A01, Bench Target)
Preserves Dottie v1 pinout (`include/Pins.h`):
- **GC9A01 SPI LCD:** `SCK=18`, `MOSI=23`, `CS=5`, `DC=27`, `RST=26`, `BLK=32` (VSPI @ 40 MHz)
- **MPU6050 IMU (I2C):** `SDA=21`, `SCL=22`
- **Audio:** I2S Mic `SCK=15, WS=2, SD=35` (or ADC fallback `GPIO 34`), Passive Buzzer `GPIO 25`
- **MicroSD (HSPI, optional):** `SCK=33`, `MISO=19`, `MOSI=13`, `CS=4`
- **Primary Button (`MODE_BTN`):** `GPIO 14` (`INPUT_PULLUP`)
- **Optional Secondary Button (`AUX_BTN`) `[Our call]`:** `GPIO 0` (onboard BOOT button, already has external pull-up on ESP32 devkits; avoids `GPIO 12` MTDI strapping-pin boot failure).
- **Wired OBD2 Bridge (UART2):** `RX=GPIO 16`, `TX=GPIO 17` (`115200 8N1`).

### Visuals ESP — `visual_esp32s3_185` (1.85" 360×360 ST77916, Dash Target)
Preserves Dottie v1 pinout (`include/Pins.h`, `DOTTIE_BOARD_S3_185`):
- **ST77916 QSPI LCD:** `CS=21`, `SCK=40`, `D0=46`, `D1=45`, `D2=42`, `D3=41`, `TE=18`, `BLK=5`
- **Internal I2C (`TCA9554`, `QMI8658`, `ES8311`, `ES7210`):** `SDA=11`, `SCL=10`
- **Onboard MicroSD (`SD_MMC` 1-bit):** `CLK=14`, `CMD=17`, `D0=16`
- **Audio I2S:** `BCK=48`, `LRCK=38`, `DOUT=47`, `DIN=39`, `V1_MIC_WS/V2_MCLK=2`, `V1_MIC_SCK/V2_PA_CTRL=15`
- **Primary Button (`MODE_BTN`):** `GPIO 0` (onboard BOOT button, `INPUT_PULLUP`)
- **Optional Secondary Button (`AUX_BTN`) `[Our call]`:** `-1` (disabled by default; no extra exposed GPIO button on the 1.85" header).
- **Wired OBD2 Bridge (Expansion UART Header):** `RX=GPIO 44`, `TX=GPIO 43` (`115200 8N1`).

### OBD2 Bridge ESP — `obd_esp32dev` (ESP-WROOM-32, 4 MB Flash)
- **Bluetooth Classic SPP:** Built-in 2.4 GHz radio (`BluetoothSerial` master mode).
- **Wired Visuals Link (UART2):** `RX=GPIO 16`, `TX=GPIO 17` (`115200 8N1`).
  - Cross-wired: `OBD TX (GPIO 17) → Visual RX (GPIO 16 or 44)`, `OBD RX (GPIO 16) ← Visual TX (GPIO 17 or 43)`, shared `GND`, shared `5V` USB supply.
- **Status LED `[Our call]`:** `GPIO 2` (onboard blue LED):
  - Slow blink (1 Hz): Bluetooth disconnected / scanning
  - Fast blink (4 Hz): Connecting / ELM327 initializing
  - Solid ON: ELM327 ready & polling
  - Double-flash pulse: Active or pending DTC present
- **Partition Table (`partitions_obd.csv`) `[Our call]`:**
  - `nvs` (`0x5000`, 20 KB) + `otadata` (`0x2000`, 8 KB) + `app0` (`0x1E0000`, 1.875 MB) + `app1` (`0x1E0000`, 1.875 MB) + `coredump` (`0x10000`, 64 KB).
  - *Why:* Bluedroid Classic (~0.95 MB) + compressed SAE DTC table (~100–160 KB) + ELM327/UART firmware exceeds a standard 1.25 MB partition; removing unused LittleFS yields 1.875 MB per OTA slot.

### GPS & Speed Interaction `[Our call]`
- Because the Visuals ESP's expansion UART (`16/17` or `43/44`) is dedicated to the OBD2 bridge, UART GPS is disabled by default in v2 (`visual_*` envs).
- Vehicle speed for Companion Mode (highway eyes) and `AutoSleepTracker` comes from OBD2 PID `0x0D` when connected.
- `SolarCalc` / `AutoGps` dimming remains compile-safe in `ConfigModel` (falling back to manual Day/Night when no GPS fix is present).

---

## 5. Inter-ESP Wired UART Protocol (`lib/dottie_proto/`)

- **Transport:** `115200 baud`, `8N1`, full-duplex UART.
- **Framing:** `<compact-json>*<4-hex-CRC16>\n`
  - Checksum: CRC-16/CCITT-FALSE (`poly = 0x1021`, `init = 0xFFFF`) computed over the raw JSON bytes before `*`.
  - Max line length `[Our call]`: `1536` bytes (fits up to 12 full DTC entries comfortably without multi-frame pagination). Frames failing CRC, length, or JSON validation are dropped and increment a `uartRxErrors` counter.
- **Liveness & Config Sync:**
  - OBD2 ESP emits `st` every `1000 ms` (and immediately on state change).
  - Visuals ESP marks `obdLinkAlive = false` if no valid frame is received for `3500 ms`.
  - When Visuals ESP first sees `obdLinkAlive` become `true`, or sees `st.cfg == false` (e.g. after OBD2 ESP reboots), Visuals ESP transmits its active `cfg` frame.

### OBD2 → Visuals Messages
1. **Status (`st`)**
   ```json
   {"t":"st","v":1,"bt":"off|scan|conn|up","elm":"idle|init|ready|err","proto":"ISO15765-4","mac":"00:1D:A5:01:02:03","cfg":true,"err":""}
   ```
   - `bt`: `off` (idle/disabled), `scan` (searching/reconnecting), `conn` (SPP handshake), `up` (RFCOMM connected).
   - `elm`: `idle`, `init` (AT sequence), `ready` (polling), `err` (bus/adapter fault).
   - `cfg`: `false` until a `cfg` frame has been applied since boot.

2. **Live PID + Companion Telemetry (`pid`)**
   ```json
   {"t":"pid","id":5,"val":90.0,"ok":true,"rpm":2150,"spd":64.0,"clt":90.0,"sup":"BE3FA8138000000000000000"}
   ```
   - `id`: Decimal Mode 01 PID byte (`5` = `0x05` Coolant Temp, `12` = `0x0C` RPM, etc., or `254` = `0xFE` for `ATRV` adapter voltage).
   - `val`: Always in **canonical SI/metric units** (`°C`, `km/h`, `kPa`, `RPM`, `%`, `V`, `g/s`, `deg`). Visuals ESP converts to Imperial (`°F`, `MPH`, `PSI`) per its `SpeedUnit` / unit setting `[Our call]`.
   - `ok`: `false` if the requested PID is unsupported or timed out (`NO DATA`).
   - `rpm`, `spd`, `clt`: Optional background companion fields, polled at a reduced cadence (~1 every 4 wanted-PID cycles when different from `id`) `[Our call]` so `Companion` mode and `AutoSleepTracker` stay fed without starving the wanted PID.
   - `sup` `[Our call]`: Optional `24`-hex-char Mode `0100` + `0120` + `0140` supported-PID bitmask (96 bits covering PIDs `0x01–0x60`, so `0x2F`, `0x42`, and `0x46` are included; `0xFE` `ATRV` is always marked available when ELM327 is ready).

3. **DTC Snapshot (`dtc`)**
   ```json
   {"t":"dtc","seq":4,"mil":true,"tot":2,"c":[["P0174","C","System Too Lean (Bank 2)"],["P0300","P","Random/Multiple Cylinder Misfire"]]}
   ```
   - `seq`: Monotonic counter incremented on each DTC scan/change.
   - `mil`: Check Engine Light status bit (from Mode `0101` bit 7 when available, or `true` if any Confirmed DTC exists).
   - `tot`: Total DTCs found (array `c` holds up to 12 entries, with descriptions capped at `80` chars to fit comfortably within the `1536`-byte frame limit).
   - Each entry: `[code, status, description]` where `status` is `"C"` (Confirmed, Mode 03) or `"P"` (Pending, Mode 07).
   - Polled once upon ELM327 ready, every `10 s` while polling, and immediately on `scan_dtc` or right after `clear_dtc` `[Our call]`.

4. **Command Ack (`ack`)**
   ```json
   {"t":"ack","op":"clear_dtc","ok":true,"msg":"DTCs Cleared"}
   ```
   - `op`: `"clear_dtc"`, `"scan_dtc"`, or `"reconnect_bt"`.

### Visuals → OBD2 Messages
1. **Runtime Config (`cfg`)**
   ```json
   {"t":"cfg","pid":5,"btName":"OBDII","btMac":"","btPin":"1234"}
   ```
2. **Command (`cmd`)**
   ```json
   {"t":"cmd","op":"clear_dtc"}
   ```
   - Supported `op` values: `"clear_dtc"`, `"scan_dtc"`, `"reconnect_bt"`.

---

## 6. OBD2 Bridge Firmware Architecture (`obd_esp32dev`)

### Bluetooth Classic Manager
- Uses `BluetoothSerial` in master mode (`SerialBT.begin("DottieOBD", true)`).
- **Target Selection:** If `btMac` is configured (valid 6-byte MAC), connects directly by MAC; otherwise connects by `btName` (default `"OBDII"`), with discovery fallback matching common cheap ELM327 names (`OBDII`, `OBD-II`, `V-LINK`, `ELM327`, `OBD2`) if the primary name is not found.
- **PIN Handling:** Uses configured `btPin` (default `"1234"`), automatically retrying `"0000"` if pairing fails.
- **Reconnect Backoff:** Exponential backoff (`2 s → 5 s → 10 s`) when out of range or ignition off, without blocking UART `st` heartbeats.

### Clone-Safe ELM327 State Machine
- Strictly non-blocking state machine driven from `loop()` with per-command timeouts:
  - `ATZ` reset: `2500 ms`
  - `ATSP0` / initial `0100` (`SEARCHING...`): `8000 ms`
  - Normal Mode 01 PID: `1500 ms`
  - Mode 03 / 07 / 04: `3000 ms`
- **Init Sequence:** `ATZ` → `ATE0` → `ATL0` → `ATS0` → `ATH0` → `ATSP0` → `0100` (and `0120`/`0140` if bit 0 indicates next page). Note: some cheap `v2.1` clones return `?` on `ATL0` or `ATS0`; treat `?` on optional formatting AT commands as non-fatal and continue.
- **Response Sanitizer:**
  - Strips `\r`, `\n`, `>`, echoed command prefixes (in case `ATE0` was ignored), spaces (in case `ATS0` was ignored), `SEARCHING...`, and `BUS INIT: ... OK`.
  - Reassembles CAN ISO-TP multi-frame responses (`0: 43 ...`, `1: ...`, `2: ...`) and multi-line legacy ISO 9141 / KWP / J1850 frames into contiguous hex byte arrays before passing to PID/DTC decoders.
  - Recovers cleanly from `NO DATA`, `UNABLE TO CONNECT`, `CAN ERROR`, `BUS INIT: ERROR`, `STOPPED`, and `?` (after 3 consecutive bus errors, re-runs `ATZ` init; after BT drop, returns to BT reconnect).

### Phase 1 Curated Mode 01 PID Catalog (17 Items)

| PID | Name | Canonical Formula (SI/Metric) | Display Range | Warn Threshold |
| :--- | :--- | :--- | :--- | :--- |
| `0x0C` | Engine RPM | `((A*256)+B)/4` RPM | `0–8000` | `>= 6500` |
| `0x0D` | Vehicle Speed | `A` km/h | `0–220` | `—` |
| `0x05` | Coolant Temp | `A - 40` °C | `-40–130` | `>= 105 °C` |
| `0x0F` | Intake Air Temp | `A - 40` °C | `-40–100` | `—` |
| `0x11` | Throttle Pos | `(A * 100) / 255` % | `0–100` | `—` |
| `0x04` | Engine Load | `(A * 100) / 255` % | `0–100` | `—` |
| `0x0B` | Intake MAP | `A` kPa | `0–255` | `—` |
| `0x0E` | Timing Advance | `(A / 2) - 64` deg | `-64–63.5` | `—` |
| `0x10` | MAF Air Flow | `((A*256)+B)/100` g/s | `0–300` | `—` |
| `0x2F` | Fuel Level | `(A * 100) / 255` % | `0–100` | `<= 15%` |
| `0x42` | Control Module V | `((A*256)+B)/1000` V | `10–16` | `<= 11.8 V` |
| `0x06` | STFT Bank 1 | `(A - 128) * 100 / 128` % | `-30–30` | `—` |
| `0x07` | LTFT Bank 1 | `(A - 128) * 100 / 128` % | `-30–30` | `—` |
| `0x08` | STFT Bank 2 | `(A - 128) * 100 / 128` % | `-30–30` | `—` |
| `0x09` | LTFT Bank 2 | `(A - 128) * 100 / 128` % | `-30–30` | `—` |
| `0x46` | Ambient Air Temp | `A - 40` °C | `-40–60` | `—` |
| `0xFE` | Adapter Voltage | `ATRV` parsed float V | `10–16` | `<= 11.8 V` |

### DTC Decoder & Flash Dictionary
- **Frame Decoding:** Parses Mode `03` (response `43`) and Mode `07` (response `47`):
  - Handles CAN ISO-TP count-prefixed format (`43 <dtc_count> <hi> <lo> ...`) and legacy 3-pair-per-frame padded format (`43 <hi> <lo> ...`), ignoring `0000` padding pairs.
  - Converts each 2-byte pair `(hi, lo)` to standard 5-char SAE J2012 code (`P`/`C`/`B`/`U` + 4 hex digits).
  - Deduplicates codes appearing in both Mode 03 and Mode 07, giving Confirmed (`"C"`) precedence over Pending (`"P"`).
- **Offline Dictionary (`scripts/build_dtc_table.py` → `src/obd/DtcTableData.cpp`):**
  - Packs generic SAE J2012 codes (`P0xxx`, `P2xxx`, `C0xxx`, `B0xxx`, `U0xxx`, ~3,500+ entries including `P0174 → System Too Lean (Bank 2)`) into a sorted `PROGMEM` binary-searchable table (`<= 160 KB` flash via word/phrase token compression).
  - **Guaranteed Fallback:** Any unknown or manufacturer-specific code (`P1/P3/C1/B1/U1`) returns a non-empty category string (`"Manufacturer Powertrain Code"`, `"Manufacturer Chassis Code"`, `"Manufacturer Body Code"`, `"Manufacturer Network Code"`) so no code ever displays blank.

### DTC Clearing (Mode 04)
- On `cmd: "clear_dtc"`:
  - If ELM327 is not ready, immediately emits `{"t":"ack","op":"clear_dtc","ok":false,"msg":"OBD Not Connected"}`.
  - Otherwise sends `04`, waits for `44` or `OK` (up to `3000 ms`), waits `400 ms` for ECU reset, immediately re-polls Mode `03` + Mode `07`, and emits `ack` + updated `dtc` snapshot.

---

## 7. Visuals Firmware Architecture (`visual_esp32dev` & `visual_esp32s3_185`)

### Retained v1 Foundation & Display Abstraction
- Carries forward v1's portable modules (`ConfigModel`, `ConfigStore`, `PersonalityEngine`, `Renderer`, `DisplayManager`, `DottieCanvas`, `ImuFilter`, `BeatDetector`, `ChimeDetector`, `AutoSleepTracker`, `BuzzerSequencer`, `GifSlot`, `GifPlayer`, `OtaManifest`, `WebPortal`).
- Adds `ObdSnapshot` (parsed latest `st`, `pid`, `dtc`, and `ack` state) and `ObdLink` (non-blocking UART2 client + CRC-16 validator + `cfg`/`cmd` sender).
- **Future-Screen Modularity:** `Renderer` uses a lightweight `DisplayGeometry` descriptor (`width`, `height`, `isRound`, `safeMarginPx`) so `240×240` and `360×360` round screens render cleanly today and future `480×480` round or rectangular `320×240`–`800×480` screens only require adding a board adapter + layout profile.

### Display Modes (`DisplayMode`)
1. **`Companion`:**
   - v1 animated faces + GIF packs + IMU/music/chime reactions.
   - Uses OBD2 speed (`0x0D`) for high-speed eyes and `AutoSleepTracker` wake.
   - Displays a subtle `⚠ N DTC` pill badge when any Confirmed or Pending DTC is active.
   - Triggers a concerned/alert expression when coolant temperature exceeds threshold (`>= 105 °C`) or when a new DTC arrives.
2. **`WantedPid`:**
   - **1 primary PID at a time** for maximum glanceability on both 1.28" and 1.85" round displays:
     - Top label: PID short name (e.g., `COOLANT`, `RPM`, `BOOST/MAP`).
     - Center: Large bold numeric value + unit (`194 °F` or `90 °C`, formatted per user's unit setting).
     - Outer bezel: Smooth radial progress arc transitioning `accent → warn → alert` across the PID's range/warning threshold.
     - Bottom status: Small OBD link indicator dot + subtle `⚠` badge if DTCs are present.
   - Offline/error states display `"OBD LINK DOWN"`, `"BT CONNECTING..."`, or `"PID UNSUPPORTED"` cleanly without freezing.
3. **`DtcViewer`:**
   - Dedicated plain-English fault screen:
     - Top severity pill: **`CONFIRMED`** (red) or **`PENDING`** (amber).
     - Large bold fault code (e.g., `P0174`).
     - Word-wrapped plain-English description centered in the safe circular area (e.g., `System Too Lean (Bank 2)`).
     - Footer page indicator (`1 / 2`), auto-cycling every `4 s` or manually stepped via double-press / `AUX_BTN`.
   - When no DTCs are present: displays a clean green **`ALL CLEAR / NO FAULTS`** card.

### Auto DTC Popup Interrupt `[Our call]`
- Whenever a newly seen Confirmed or Pending DTC arrives (compared against the previously acknowledged DTC set), Visuals ESP plays a warning chime and shows the `DtcViewer` alert overlay for `12 s` (or until dismissed with a 1× button press), then returns to the previous mode with the persistent `⚠` badge.

### Physical Button Controls
- **Wake (when screen is asleep):** Any press wakes the screen without changing mode, muting, or clearing DTCs.
- **1× Short Press:** Dismisses an active DTC popup; otherwise cycles `Companion → WantedPid → DtcViewer → Companion`.
- **2× Double Press `[Our call]`:** Context-aware:
  - In `WantedPid`: steps to the next PID in the catalog.
  - In `DtcViewer`: steps to the next DTC in the list.
  - In `Companion`: toggles buzzer/speaker mute (preserving v1 muscle memory).
- **4× Quad Press:** Triggers **Clear DTCs (Mode 04)** from any awake mode. Shows `"CLEARING DTCs..."` overlay, sends `cmd: "clear_dtc"`, and displays `"DTCs CLEARED"` or error toast (`"OBD NOT CONNECTED"` / `"CLEAR FAILED"`) for `2 s`.
- **Long Press (`1.2 s`):** Toggles Day ↔ Night theme (same as v1).
- **Optional 2nd Button (`AUX_BTN`, `GPIO 0` on `visual_esp32dev`, `-1` on `visual_esp32s3_185`) `[Our call]`:**
  - Short press: steps Wanted PID (in `WantedPid`) or next DTC (in `DtcViewer`).
  - Long press (`1.2 s`): sends `cmd: "scan_dtc"` for an immediate Mode 03/07 refresh.
- Multi-click detector uses a `380 ms` inter-click window and fires the `4×` Clear DTC action immediately upon the 4th release.

### Web UI (`WebPortal` + `web/index.html`)
- Expands v1's navigation to **`Live | OBD2 | Simulate | GIFs | OTA | Settings`**:
  - **OBD2 Tab:**
    - Live connection badges (`UART Link`, `Bluetooth`, `ELM327`, `Protocol`), plus **Reconnect BT** and **Scan DTCs** action buttons.
    - **Wanted PID** selector (single active PID dropdown/cards, marking supported vs unsupported PIDs from `sup` bitmask) + **Units** toggle (Imperial `°F/MPH/PSI` vs Metric `°C/KM/H/kPa`).
    - **Active & Pending DTCs** table showing code, `CONFIRMED`/`PENDING` badge, and full plain-English text, plus a **Clear DTCs (Mode 04)** button with a confirmation dialog.
    - **Bluetooth ELM327 Settings:** `BT Device Name` (default `OBDII`), optional `BT MAC`, `BT PIN` (default `1234`).
  - **Simulate Tab:**
    - Existing v1 controls (IMU, dance, chime, speed) plus **OBD2 Desk Simulator**: inject a fake live PID value, inject sample Confirmed/Pending DTCs (e.g., `P0174 — System Too Lean (Bank 2)` and `P0300 — Random/Multiple Cylinder Misfire`), and test Clear DTCs offline.

---

## 8. Testing & Verification Strategy

- **Host Unity Tests (`pio test -e native`):**
  - `lib/dottie_proto`: NDJSON serialization/deserialization, CRC-16 calculation, corrupted/truncated frame rejection.
  - ELM327 response sanitizer & state machine: clone echo/spaces, `SEARCHING...`, `NO DATA`, CAN ISO-TP multi-frame Mode 03/07, legacy multi-line Mode 03/07, timeout recovery.
  - Mode 01 PID decoders: all 17 PIDs, formula accuracy, SI-to-Imperial conversion, bounds/NaN safety.
  - DTC decoder & flash dictionary: SAE J2012 byte-pair decoding, `0000` padding skip, Confirmed/Pending deduplication, `P0174 → System Too Lean (Bank 2)` lookup, `P1/B1/C1/U1` fallback strings.
  - Button multi-click state machine: 1×, 2×, 4× clear, long press, wake-without-action, optional `AUX_BTN`.
  - `ObdLink`, `PersonalityEngine` OBD reactions, and `Renderer` layout/FPS tests at both `240×240` and `360×360`.
- **Firmware Build Verification:**
  - Compile `visual_esp32dev`, `visual_esp32s3_185`, and `obd_esp32dev` cleanly in PlatformIO, verifying flash and RAM margins (`obd_esp32dev` within `1.875 MB`, `visual_esp32dev` within `1.375 MB`).
- **Bench Verification (PC + Visuals + OBD2 ESPs):**
  - Inject synthetic NDJSON frames over USB/UART to verify PID display, `P0174` plain-English alert, 4× button clear, and Web UI controls before in-car testing with the ELM327 dongle.

---

## 9. Left to the Builder

- Exact font sizes, arc stroke widths, and circular word-wrap line-breaking metrics tuned for `240×240` vs `360×360` displays.
- Exact compression encoding inside `scripts/build_dtc_table.py` (e.g., word-token dictionary or Huffman/prefix table), provided the generated `DtcTableData.cpp` stays `<= 160 KB` in flash and passes round-trip unit tests.
- Cooperative `loop()` vs FreeRTOS task pinning on `obd_esp32dev` for `BluetoothSerial` reconnect handling so UART `st` heartbeats never stall.
- Sourcing/packaging a clean public-domain / permissive SAE J2012 generic DTC phrase dataset in `scripts/`.
