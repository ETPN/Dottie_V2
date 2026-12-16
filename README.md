# Dottie v2 — Dual-ESP OBD-II Companion & Diagnostic Gauge

Dottie v2 splits Dottie into two ESP32 boards connected over a wired 115200 baud UART link:
- **Visuals ESP (`visual_esp32dev` 1.28" GC9A01 bench / `visual_esp32s3_185` 1.85" ST77916 dash):** 60 FPS companion faces, GIF packs, single wanted live PID gauge, plain-English DTC alerts & viewer, button controls, audio, and mobile Web UI (`http://192.168.4.1`).
- **OBD2 Bridge ESP (`obd_esp32dev`, ESP-WROOM-32):** Bluetooth Classic SPP master connecting to cheap ELM327 dongles (`OBDII` / `V-LINK` / `ELM327`), parsing Mode 01 PIDs and Mode 03/07 DTCs against an offline flash SAE J2012 dictionary (`<= 160 KB`, zero SD card required).

## Wired UART Inter-ESP Wiring

| Signal | `obd_esp32dev` | `visual_esp32dev` (1.28" Bench) | `visual_esp32s3_185` (1.85" Dash) |
| :--- | :--- | :--- | :--- |
| OBD TX → Visual RX | `GPIO 17` | `GPIO 16` | `GPIO 44` |
| OBD RX ← Visual TX | `GPIO 16` | `GPIO 17` | `GPIO 43` |
| Ground | `GND` | `GND` | `GND` |
| Power | `5V / VIN` | `5V / VIN` | `5V` |

## Physical Button Controls (`MODE_BTN`: `GPIO 14` on `esp32dev`, `GPIO 0` on `s3_185`)

| Gesture | Behavior |
| :--- | :--- |
| **Any press (asleep)** | Wakes screen without changing mode or clearing DTCs |
| **1× Short Press** | Dismisses active DTC popup, or cycles `Companion → Wanted PID → DTC Viewer` |
| **2× Double Press** | Steps Wanted PID (in PID mode), steps DTC (in DTC mode), or toggles mute (in Companion mode) |
| **4× Quad Press** | **Clears DTCs (Mode 04)** from any awake mode |
| **Long Press (`1.2 s`)** | Toggles Day ↔ Night theme |
| **`AUX_BTN` (`GPIO 0` on `esp32dev`)** | Short press steps PID/DTC; `1.2 s` long press triggers immediate DTC scan |

## Build, Test & Flash (PlatformIO)

```powershell
# Verify generated DTC table & Web UI header
python scripts/build_dtc_table.py --check
python scripts/build_webui.py --check

# Run host Unity unit tests
python -m platformio test -e native

# Build & flash each board
python -m platformio run -e visual_esp32dev -t upload
python -m platformio run -e visual_esp32s3_185 -t upload
python -m platformio run -e obd_esp32dev -t upload
```

## Connect & Setup (ShoddyHub App or Web Browser)

- **ShoddyHub Android App:** Open **ShoddyHub** and tap the **Dottie V2** preset card to connect directly to the `Dottie-V2` hotspot (`http://192.168.4.1/`) or auto-discover it on your home/hotspot Wi-Fi via mDNS (`http://dottie-v2.local/`).
- **Web Browser:** Join the `Dottie-V2` Wi-Fi network (open by default; configurable in **Settings**) and open `http://192.168.4.1/`, or `http://dottie-v2.local/` when on the same Wi-Fi LAN.

## Desk Bench Testing Without a Car
Join the `Dottie-V2` Wi-Fi network (or use **ShoddyHub**) and open `http://192.168.4.1` → **Test** tab → **OBD2 Desk Simulator** to inject live PIDs (`Coolant 194°F`, `RPM 3450`, `Sim 28.5 MPG`, `Sim 185 MI Range`, `Overheat 230°F`) and sample faults (`P0174 — System Too Lean (Bank 2)`, `P0300`), or test the **OBD2** tab's Clear DTCs flow offline.
