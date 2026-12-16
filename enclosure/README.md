# Dottie 3D-Printable 52 mm Gauge Enclosures (Flush M3 Screw-Secured)

Modular automotive gauge shells for both supported Dottie hardware builds, plus a shared detachable 12° snap-in dash stand. Every part shares a standard **52 mm (2-1/16")** pod barrel (`Ø 51.7 mm` OD), so either Dottie shell snaps into the included dash stand **or** slips directly into an aftermarket 52 mm A-pillar / dash gauge pod.

## How Everything Locks Together (Rattle-Proof)
1. **Rear Caps → Gauge Bodies:** **4× flush M3 × 8–10 mm screws** (`R = 21.0 mm` bolt circle at `50°, 130°, 230°, 310°`) + **4× self-centering internal alignment tabs** (`0°, 90°, 180°, 270°`). Drops straight on with zero wire twist, seats completely flush inside the `Ø 51.7 mm` barrel, and never rattles loose.
   - Works directly with **M3 × 8–10 mm self-tapping / machine screws** into the `Ø 2.85 mm × 8.0 mm` blind pilot holes (or M3×4 mm heat-set brass inserts).
   - Rear cap pockets fit both **M3 socket/button-head** (`Ø 6.0 mm` counterbore) and **M3 flat-head / countersunk** screws (45°/90° seat).
2. **PCB Sled → 1.28" Body:** **Slide-in axial rails** inside the barrel. Once the rear cap bolts down, the alignment tabs trap the sled and display cleanly with zero rattle.
3. **Gauge Body → Dash Stand:** **282° snap-in C-clip cradle** (`Ø 51.2 mm` ID). Press the `Ø 51.7 mm` barrel down through the top opening until it snaps in firmly with zero slide, rotate dead-level, and pop it out anytime by hand.

## Files

> Print **only** the shell set matching your build (`dottie_128_*` **OR** `dottie_185_*`), plus the optional shared `dottie_dash_stand.stl`.

### Ready-to-Slice Binary STLs (`enclosure/stl/`)

| File | Build | Dimensions (mm) | Purpose |
| :--- | :--- | :--- | :--- |
| `dottie_128_body.stl` | 1.28" ESP32 | `67.0 × 67.0 × 74.0` | Deep 52 mm barrel, `Ø 32.8` chamfered bezel, `Ø 39.4` keyhole display pocket + `29.0 × 27.8` 7-pin tab & Dupont wire relief bay, axial sled rails, 4× internal M3 screw bosses |
| `dottie_128_pcb_sled.stl` | 1.28" ESP32 | `45.0 × 19.3 × 57.6` | Dual-deck carrier: lower bay for **ESP-WROOM-32**, upper mezzanine for **MPU6050**, **WWZMDiB SD**, **INMP441 / MAX4466 mic**, & **12 mm buzzer** |
| `dottie_128_rear_cap.stl` | 1.28" ESP32 | `51.7 × 51.7 × 9.5` | Flush 4-screw cap with 4× alignment tabs, USB cutout, MicroSD slot, `6.3×3.8 mm` MODE button socket (`3×6×5 mm` tact switch), `Ø 5.5 mm` UART/GPS pass-through, acoustic slots |
| `dottie_185_body.stl` | 1.85" S3 | `58.6 × 58.6 × 38.4` | Compact stepped 52 mm shell: `Ø 45.8` bezel, `Ø 50.6` front PCB pocket, rear chamber for `20×30 mm` 8Ω 2W speaker, 4× internal M3 screw bosses |
| `dottie_185_rear_cap.stl` | 1.85" S3 | `51.7 × 51.7 × 9.5` | Flush 4-screw cap with 4× alignment tabs, speaker acoustic grille, bottom USB-C slot, top `Ø 5.5 mm` UART/GPS pass-through |
| `dottie_dash_stand.stl` | Shared | `59.2 × 37.7 × 68.3` | Tool-free 282° snap-in C-clip 52 mm pedestal (`Ø 51.2 mm` ID) with **12° driver tilt** |

### Parametric OpenSCAD Sources (`enclosure/`)
- `dottie_128_esp32.scad` (`part = "assembly" | "body" | "sled" | "rear_cap"`)
- `dottie_185_s3.scad` (`part = "assembly" | "body" | "rear_cap"`, `pod_mode = "52mm" | "60mm"`)
- `dottie_dash_stand.scad` (parametric `barrel_od`, `tilt_deg`, `open_deg`, `collar_depth`)
- `build_stls.py` (pure-Python generator + strict 2-manifold watertight verifier)

---

## Printing Recommendations

> [!WARNING]
> **Do NOT use PLA** if Dottie will live on a car dashboard or near a windshield — cabin temperatures easily exceed `60–75 °C` (`140–167 °F`) in sunlight and will warp PLA.

- **Material:** **ASA** or **ABS** (best UV + heat resistance up to `95–105 °C`, and great springiness for the snap-in C-clip stand). **PETG** is the minimum acceptable alternative for shaded dash locations.
- **Settings:** `0.2 mm` layer height, **3 perimeters/walls**, **20–25% Gyroid infill**.
- **Print Orientation (Zero Supports Needed):**
  - `dottie_128_body` / `dottie_185_body`: **Face down** (front bezel flat on build plate — the 45° internal screw-boss ramps print support-free).
  - `dottie_128_pcb_sled`: **Rear-end down** (axial extrusion vertical).
  - `dottie_128_rear_cap` / `dottie_185_rear_cap`: **Outer rear face down** (`Z = 0` on build plate — the 45° countersunk screw seats and alignment tabs print support-free).
  - `dottie_dash_stand`: **Flat dash base down** (`Z = 0` on build plate).

---

## Hardware Needed
- **4× M3 × 8 mm or M3 × 10 mm** flat-head (DIN 7991) or button/socket-head screws per gauge.

## Mounting
- **3M VHB double-sided automotive tape** on the bottom of `dottie_dash_stand` (or slip the `Ø 51.7 mm` barrel directly into an aftermarket 52 mm gauge pod).
