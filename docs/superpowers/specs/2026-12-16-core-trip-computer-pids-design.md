# Core Trip Computer Derived PIDs (`0xF0`–`0xF3`) Design

**Date:** 2026-12-16
**Target:** Dottie v2 (`obd_esp32dev`, `visual_esp32dev`, `visual_esp32s3_185`)

## Summary
Add 4 selectable derived trip-computer PIDs tailored for older OBD-II vehicles without factory trip computers, computed on `obd_esp32dev` from live Mode 01 inputs (`0x0D` Speed, `0x10` MAF, `0x2F` Fuel Level) and streamed over the existing CRC-16 NDJSON UART link.

## Virtual PID Table
| ID | Title | Metric | Imperial | Inputs Required | Arc Range (SI) | Warn |
|---|---|---|---|---|---|---|
| `0xF0` | `INST ECON` | `KM/L` | `MPG` | `0x10` + `0x0D` | `0.0 – 25.0` | None |
| `0xF1` | `AVG ECON` | `KM/L` | `MPG` | `0x10` + `0x0D` | `0.0 – 25.0` | None |
| `0xF2` | `RANGE` | `KM` | `MI` | `0x10` + `0x0D` + `0x2F` | `0.0 – 700.0` | `<= 80.0 km` (Low) |
| `0xF3` | `FUEL RATE` | `L/H` | `GPH` | `0x10` | `0.0 – 25.0` | None |

## Physics & Math (`FuelEconomyCalc`)
- Gasoline stoichiometry: `AFR = 14.7`, density `745 g/L` (`10,951.5 g air / L fuel`).
- **Fuel Burn Rate (`0xF3`):** `fuelLph = (mafGps * 3600.0f) / 10951.5f`.
- **Instant Economy (`0xF0`):** `0.0` when `speedKmh < 1.0`, capped at `42.5 km/L` (`~99.9 MPG`) during DFCO coasting, else `speedKmh / fuelLph`.
- **Trip Integration (`0xF1`):** On each `0x10` MAF sample with `0 < dt <= 5.0 s`, integrates `tripFuelL += (mafGps / 10951.5) * dt`, and if speed is fresh (`<= 5.0 s`), `tripDistKm += (speedKmh / 3600.0) * dt`. `AVG ECON = tripDistKm / tripFuelL`.
- **Range / DTE (`0xF2`):** EMA-filtered `0x2F` fuel level (`alpha = 0.15`) × `tankCapacityL` (`15–200 L`, default `50.0 L` / `13.2 gal`) × `effectiveKmPerL`. Startup blends smoothly from `10.0 km/L` (`~23.5 MPG`) seed with `2.0 km` weight toward clamped `[2.0, 35.0] km/L` trip economy.

## Polling & Protocol
- `ObdCfgMsg` adds `float tankL = 50.0f` (`DottieConfig.tankCapacityL`, NVS key `"tankL"`).
- `ObdCmdMsg` handles `"reset_trip"`, resetting `tripDistKm` and `tripFuelL` and returning `"reset_trip"` ack.
- `Elm327Client` polls `0x10` for `0xF3`, alternates `0x10` / `0x0D` for `0xF0`/`0xF1`, and adds `0x2F` once + every `15 s` for `0xF2`. When viewing non-derived PIDs, `0x10` is included in the slow companion cycle if supported in `0100`.
- `PidCatalog::isSupportedInMask` maps `0xF0`/`0xF1` → `0x0D && 0x10`, `0xF2` → `0x0D && 0x10 && 0x2F`, `0xF3` → `0x10`.

## Web UI
- Fix `.tabs` grid to `repeat(5, 1fr)`.
- Add `0xF0`–`0xF3` to `#obdPidSel`, Fuel Tank Size input (Gal/L) + Save, Reset Trip button (`POST /api/obd/reset_trip`), `escHtml()` on DTCs, and 2 desk simulator buttons (`Sim 28.5 MPG`, `Sim 185 MI Range`).
