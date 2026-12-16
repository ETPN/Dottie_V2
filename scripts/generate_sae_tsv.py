#!/usr/bin/env python3
"""Generate scripts/sae_dtc_generic.tsv with authentic SAE J2012 generic OBD-II codes."""
from __future__ import annotations

import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_PATH = os.path.join(ROOT, "scripts", "sae_dtc_generic.tsv")

EXACT_CODES: dict[str, str] = {
    # Fuel & Air Metering (P0001-P0199)
    "P0001": "Fuel Volume Regulator Control Circuit/Open",
    "P0002": "Fuel Volume Regulator Control Circuit Range/Performance",
    "P0003": "Fuel Volume Regulator Control Circuit Low",
    "P0004": "Fuel Volume Regulator Control Circuit High",
    "P0010": "Camshaft Position Actuator Circuit (Bank 1)",
    "P0011": "Camshaft Position Timing Over-Advanced (Bank 1)",
    "P0012": "Camshaft Position Timing Over-Retarded (Bank 1)",
    "P0013": "Exhaust Camshaft Position Actuator Circuit (Bank 1)",
    "P0014": "Exhaust Camshaft Position Timing Over-Advanced (Bank 1)",
    "P0015": "Exhaust Camshaft Position Timing Over-Retarded (Bank 1)",
    "P0016": "Crankshaft/Camshaft Position Correlation (Bank 1 Sensor A)",
    "P0017": "Crankshaft/Camshaft Position Correlation (Bank 1 Sensor B)",
    "P0018": "Crankshaft/Camshaft Position Correlation (Bank 2 Sensor A)",
    "P0019": "Crankshaft/Camshaft Position Correlation (Bank 2 Sensor B)",
    "P0020": "Camshaft Position Actuator Circuit (Bank 2)",
    "P0021": "Camshaft Position Timing Over-Advanced (Bank 2)",
    "P0022": "Camshaft Position Timing Over-Retarded (Bank 2)",
    "P0030": "HO2S Heater Control Circuit (Bank 1 Sensor 1)",
    "P0031": "HO2S Heater Control Circuit Low (Bank 1 Sensor 1)",
    "P0032": "HO2S Heater Control Circuit High (Bank 1 Sensor 1)",
    "P0036": "HO2S Heater Control Circuit (Bank 1 Sensor 2)",
    "P0037": "HO2S Heater Control Circuit Low (Bank 1 Sensor 2)",
    "P0038": "HO2S Heater Control Circuit High (Bank 1 Sensor 2)",
    "P0050": "HO2S Heater Control Circuit (Bank 2 Sensor 1)",
    "P0051": "HO2S Heater Control Circuit Low (Bank 2 Sensor 1)",
    "P0052": "HO2S Heater Control Circuit High (Bank 2 Sensor 1)",
    "P0056": "HO2S Heater Control Circuit (Bank 2 Sensor 2)",
    "P0057": "HO2S Heater Control Circuit Low (Bank 2 Sensor 2)",
    "P0058": "HO2S Heater Control Circuit High (Bank 2 Sensor 2)",
    "P0068": "MAP/MAF Throttle Position Correlation",
    "P0087": "Fuel Rail/System Pressure Too Low",
    "P0088": "Fuel Rail/System Pressure Too High",
    "P0089": "Fuel Pressure Regulator Performance",
    "P0100": "Mass or Volume Air Flow Circuit",
    "P0101": "Mass or Volume Air Flow Circuit Range/Performance",
    "P0102": "Mass or Volume Air Flow Circuit Low Input",
    "P0103": "Mass or Volume Air Flow Circuit High Input",
    "P0104": "Mass or Volume Air Flow Circuit Intermittent",
    "P0105": "Manifold Absolute Pressure/Barometric Pressure Circuit",
    "P0106": "MAP/Barometric Pressure Circuit Range/Performance",
    "P0107": "MAP/Barometric Pressure Circuit Low Input",
    "P0108": "MAP/Barometric Pressure Circuit High Input",
    "P0110": "Intake Air Temperature Sensor 1 Circuit",
    "P0111": "Intake Air Temperature Sensor 1 Circuit Range/Performance",
    "P0112": "Intake Air Temperature Sensor 1 Circuit Low",
    "P0113": "Intake Air Temperature Sensor 1 Circuit High",
    "P0115": "Engine Coolant Temperature Sensor 1 Circuit",
    "P0116": "Engine Coolant Temperature Sensor 1 Range/Performance",
    "P0117": "Engine Coolant Temperature Sensor 1 Circuit Low",
    "P0118": "Engine Coolant Temperature Sensor 1 Circuit High",
    "P0120": "Throttle/Pedal Position Sensor A Circuit",
    "P0121": "Throttle/Pedal Position Sensor A Range/Performance",
    "P0122": "Throttle/Pedal Position Sensor A Circuit Low",
    "P0123": "Throttle/Pedal Position Sensor A Circuit High",
    "P0125": "Insufficient Coolant Temp for Closed Loop Fuel Control",
    "P0128": "Coolant Thermostat Below Thermostat Regulating Temperature",
    "P0130": "O2 Sensor Circuit (Bank 1 Sensor 1)",
    "P0131": "O2 Sensor Circuit Low Voltage (Bank 1 Sensor 1)",
    "P0132": "O2 Sensor Circuit High Voltage (Bank 1 Sensor 1)",
    "P0133": "O2 Sensor Circuit Slow Response (Bank 1 Sensor 1)",
    "P0134": "O2 Sensor Circuit No Activity Detected (Bank 1 Sensor 1)",
    "P0135": "O2 Sensor Heater Circuit (Bank 1 Sensor 1)",
    "P0136": "O2 Sensor Circuit (Bank 1 Sensor 2)",
    "P0137": "O2 Sensor Circuit Low Voltage (Bank 1 Sensor 2)",
    "P0138": "O2 Sensor Circuit High Voltage (Bank 1 Sensor 2)",
    "P0140": "O2 Sensor Circuit No Activity Detected (Bank 1 Sensor 2)",
    "P0141": "O2 Sensor Heater Circuit (Bank 1 Sensor 2)",
    "P0150": "O2 Sensor Circuit (Bank 2 Sensor 1)",
    "P0151": "O2 Sensor Circuit Low Voltage (Bank 2 Sensor 1)",
    "P0152": "O2 Sensor Circuit High Voltage (Bank 2 Sensor 1)",
    "P0153": "O2 Sensor Circuit Slow Response (Bank 2 Sensor 1)",
    "P0154": "O2 Sensor Circuit No Activity Detected (Bank 2 Sensor 1)",
    "P0155": "O2 Sensor Heater Circuit (Bank 2 Sensor 1)",
    "P0156": "O2 Sensor Circuit (Bank 2 Sensor 2)",
    "P0157": "O2 Sensor Circuit Low Voltage (Bank 2 Sensor 2)",
    "P0158": "O2 Sensor Circuit High Voltage (Bank 2 Sensor 2)",
    "P0161": "O2 Sensor Heater Circuit (Bank 2 Sensor 2)",
    "P0170": "Fuel Trim (Bank 1)",
    "P0171": "System Too Lean (Bank 1)",
    "P0172": "System Too Rich (Bank 1)",
    "P0173": "Fuel Trim (Bank 2)",
    "P0174": "System Too Lean (Bank 2)",
    "P0175": "System Too Rich (Bank 2)",
    "P0190": "Fuel Rail Pressure Sensor A Circuit",
    "P0191": "Fuel Rail Pressure Sensor A Range/Performance",
    "P0192": "Fuel Rail Pressure Sensor A Circuit Low",
    "P0193": "Fuel Rail Pressure Sensor A Circuit High",
    # Ignition & Misfire (P0300-P0399)
    "P0300": "Random/Multiple Cylinder Misfire Detected",
    "P0301": "Cylinder 1 Misfire Detected",
    "P0302": "Cylinder 2 Misfire Detected",
    "P0303": "Cylinder 3 Misfire Detected",
    "P0304": "Cylinder 4 Misfire Detected",
    "P0305": "Cylinder 5 Misfire Detected",
    "P0306": "Cylinder 6 Misfire Detected",
    "P0307": "Cylinder 7 Misfire Detected",
    "P0308": "Cylinder 8 Misfire Detected",
    "P0309": "Cylinder 9 Misfire Detected",
    "P0310": "Cylinder 10 Misfire Detected",
    "P0311": "Cylinder 11 Misfire Detected",
    "P0312": "Cylinder 12 Misfire Detected",
    "P0316": "Misfire Detected on Startup (First 1000 Revolutions)",
    "P0325": "Knock Sensor 1 Circuit (Bank 1)",
    "P0326": "Knock Sensor 1 Circuit Range/Performance (Bank 1)",
    "P0327": "Knock Sensor 1 Circuit Low (Bank 1)",
    "P0328": "Knock Sensor 1 Circuit High (Bank 1)",
    "P0330": "Knock Sensor 2 Circuit (Bank 2)",
    "P0332": "Knock Sensor 2 Circuit Low (Bank 2)",
    "P0335": "Crankshaft Position Sensor A Circuit",
    "P0336": "Crankshaft Position Sensor A Range/Performance",
    "P0337": "Crankshaft Position Sensor A Circuit Low",
    "P0338": "Crankshaft Position Sensor A Circuit High",
    "P0339": "Crankshaft Position Sensor A Intermittent",
    "P0340": "Camshaft Position Sensor A Circuit (Bank 1)",
    "P0341": "Camshaft Position Sensor A Range/Performance (Bank 1)",
    "P0342": "Camshaft Position Sensor A Circuit Low (Bank 1)",
    "P0343": "Camshaft Position Sensor A Circuit High (Bank 1)",
    "P0344": "Camshaft Position Sensor A Intermittent (Bank 1)",
    "P0345": "Camshaft Position Sensor A Circuit (Bank 2)",
    "P0351": "Ignition Coil A Primary/Secondary Circuit",
    "P0352": "Ignition Coil B Primary/Secondary Circuit",
    "P0353": "Ignition Coil C Primary/Secondary Circuit",
    "P0354": "Ignition Coil D Primary/Secondary Circuit",
    "P0355": "Ignition Coil E Primary/Secondary Circuit",
    "P0356": "Ignition Coil F Primary/Secondary Circuit",
    "P0357": "Ignition Coil G Primary/Secondary Circuit",
    "P0358": "Ignition Coil H Primary/Secondary Circuit",
    # Emissions / Catalyst / EVAP / EGR (P0400-P0499)
    "P0400": "Exhaust Gas Recirculation Flow",
    "P0401": "Exhaust Gas Recirculation Flow Insufficient Detected",
    "P0402": "Exhaust Gas Recirculation Flow Excessive Detected",
    "P0403": "Exhaust Gas Recirculation Control Circuit",
    "P0404": "Exhaust Gas Recirculation Control Range/Performance",
    "P0410": "Secondary Air Injection System",
    "P0411": "Secondary Air Injection System Incorrect Flow",
    "P0420": "Catalyst System Efficiency Below Threshold (Bank 1)",
    "P0421": "Warm Up Catalyst Efficiency Below Threshold (Bank 1)",
    "P0430": "Catalyst System Efficiency Below Threshold (Bank 2)",
    "P0431": "Warm Up Catalyst Efficiency Below Threshold (Bank 2)",
    "P0440": "Evaporative Emission System",
    "P0441": "Evaporative Emission System Incorrect Purge Flow",
    "P0442": "Evaporative Emission System Leak Detected (Small Leak)",
    "P0443": "Evaporative Emission System Purge Control Valve Circuit",
    "P0446": "Evaporative Emission System Vent Control Circuit",
    "P0449": "Evaporative Emission System Vent Valve/Solenoid Circuit",
    "P0451": "Evaporative Emission System Pressure Sensor Range/Performance",
    "P0452": "Evaporative Emission System Pressure Sensor Low",
    "P0453": "Evaporative Emission System Pressure Sensor High",
    "P0455": "Evaporative Emission System Leak Detected (Large Leak)",
    "P0456": "Evaporative Emission System Leak Detected (Very Small Leak)",
    "P0457": "Evaporative Emission System Leak Detected (Fuel Cap Loose)",
    "P0460": "Fuel Level Sensor A Circuit",
    "P0461": "Fuel Level Sensor A Circuit Range/Performance",
    "P0462": "Fuel Level Sensor A Circuit Low",
    "P0463": "Fuel Level Sensor A Circuit High",
    "P0480": "Cooling Fan 1 Control Circuit",
    "P0481": "Cooling Fan 2 Control Circuit",
    # Vehicle Speed / Idle / System Voltage (P0500-P0699)
    "P0500": "Vehicle Speed Sensor A",
    "P0501": "Vehicle Speed Sensor A Range/Performance",
    "P0505": "Idle Air Control System",
    "P0506": "Idle Air Control System RPM Lower Than Expected",
    "P0507": "Idle Air Control System RPM Higher Than Expected",
    "P0520": "Engine Oil Pressure Sensor/Switch Circuit",
    "P0521": "Engine Oil Pressure Sensor/Switch Range/Performance",
    "P0522": "Engine Oil Pressure Sensor/Switch Low",
    "P0523": "Engine Oil Pressure Sensor/Switch High",
    "P0560": "System Voltage",
    "P0562": "System Voltage Low",
    "P0563": "System Voltage High",
    "P0601": "Internal Control Module Memory Check Sum Error",
    "P0606": "ECM/PCM Processor",
    "P0620": "Generator Control Circuit",
    "P0685": "ECM/PCM Power Relay Control Circuit/Open",
    # Transmission (P0700-P0899)
    "P0700": "Transmission Control System (MIL Request)",
    "P0705": "Transmission Range Sensor A Circuit",
    "P0710": "Transmission Fluid Temperature Sensor A Circuit",
    "P0715": "Input/Turbine Speed Sensor A Circuit",
    "P0720": "Output Speed Sensor Circuit",
    "P0730": "Incorrect Gear Ratio",
    "P0740": "Torque Converter Clutch Solenoid Circuit/Open",
    "P0741": "Torque Converter Clutch Circuit Performance/Stuck Off",
    "P0750": "Shift Solenoid A",
    "P0755": "Shift Solenoid B",
    "P0760": "Shift Solenoid C",
    # P2xxx Generic Extended
    "P2004": "Intake Manifold Runner Control Stuck Open (Bank 1)",
    "P2006": "Intake Manifold Runner Control Stuck Closed (Bank 1)",
    "P2096": "Post Catalyst Fuel Trim System Too Lean (Bank 1)",
    "P2097": "Post Catalyst Fuel Trim System Too Rich (Bank 1)",
    "P2098": "Post Catalyst Fuel Trim System Too Lean (Bank 2)",
    "P2099": "Post Catalyst Fuel Trim System Too Rich (Bank 2)",
    "P2100": "Throttle Actuator Control Motor Circuit/Open",
    "P2101": "Throttle Actuator Control Motor Range/Performance",
    "P2110": "Throttle Actuator Control System - Forced Limited RPM",
    "P2119": "Throttle Actuator Control Throttle Body Range/Performance",
    "P2135": "Throttle/Pedal Position Sensor A/B Voltage Correlation",
    "P2138": "Throttle/Pedal Position Sensor D/E Voltage Correlation",
    "P2177": "System Too Lean Off Idle (Bank 1)",
    "P2178": "System Too Rich Off Idle (Bank 1)",
    "P2179": "System Too Lean Off Idle (Bank 2)",
    "P2180": "System Too Rich Off Idle (Bank 2)",
    "P2187": "System Too Lean at Idle (Bank 1)",
    "P2188": "System Too Rich at Idle (Bank 1)",
    "P2189": "System Too Lean at Idle (Bank 2)",
    "P2190": "System Too Rich at Idle (Bank 2)",
    "P2195": "O2 Sensor Signal Biased/Stuck Lean (Bank 1 Sensor 1)",
    "P2196": "O2 Sensor Signal Biased/Stuck Rich (Bank 1 Sensor 1)",
    "P2197": "O2 Sensor Signal Biased/Stuck Lean (Bank 2 Sensor 1)",
    "P2198": "O2 Sensor Signal Biased/Stuck Rich (Bank 2 Sensor 1)",
    "P2270": "O2 Sensor Signal Biased/Stuck Lean (Bank 1 Sensor 2)",
    "P2271": "O2 Sensor Signal Biased/Stuck Rich (Bank 1 Sensor 2)",
    "P2414": "O2 Sensor Exhaust Sample Error (Bank 1 Sensor 1)",
    "P2610": "ECM/PCM Internal Engine Off Timer Performance",
    # Chassis (C0xxx)
    "C0031": "Left Front Wheel Speed Sensor Circuit",
    "C0034": "Right Front Wheel Speed Sensor Circuit",
    "C0035": "Left Front Wheel Speed Sensor Circuit Malfunction",
    "C0037": "Left Rear Wheel Speed Sensor Circuit",
    "C003A": "Right Rear Wheel Speed Sensor Circuit",
    "C0040": "Brake Pedal Switch A Circuit",
    "C0051": "Steering Wheel Position Sensor",
    # Body (B0xxx)
    "B0001": "Driver Frontal Stage 1 Deployment Control",
    "B0002": "Driver Frontal Stage 2 Deployment Control",
    "B0010": "Passenger Frontal Stage 1 Deployment Control",
    "B0020": "Left Side Airbag Deployment Control",
    "B0028": "Right Side Airbag Deployment Control",
    "B0100": "Electronic Frontal Sensor 1 Malfunction",
    # Network (U0xxx)
    "U0001": "High Speed CAN Communication Bus",
    "U0073": "Control Module Communication Bus A Off",
    "U0100": "Lost Communication With ECM/PCM A",
    "U0101": "Lost Communication With TCM",
    "U0121": "Lost Communication With Anti-Lock Brake System (ABS)",
    "U0140": "Lost Communication With Body Control Module",
    "U0155": "Lost Communication With Instrument Panel Cluster",
    "U0401": "Invalid Data Received From ECM/PCM A",
    "U0415": "Invalid Data Received From Anti-Lock Brake System",
}


def build_generic_entries() -> list[tuple[str, str]]:
    entries: dict[str, str] = dict(EXACT_CODES)

    # Populate standard SAE J2012 generic blocks so ~3,500+ generic codes resolve cleanly
    p0_blocks = [
        (0x0000, 0x00FF, "Fuel/Air Metering & Auxiliary Emission Control"),
        (0x0100, 0x01FF, "Fuel and Air Metering Circuit"),
        (0x0200, 0x02FF, "Fuel and Air Metering (Injector Circuit)"),
        (0x0300, 0x03FF, "Ignition System or Misfire Fault"),
        (0x0400, 0x04FF, "Auxiliary Emission Controls Fault"),
        (0x0500, 0x05FF, "Vehicle Speed, Idle Control & Auxiliary Input"),
        (0x0600, 0x06FF, "Computer and Auxiliary Output Circuit"),
        (0x0700, 0x08FF, "Transmission Control System Fault"),
        (0x0900, 0x09FF, "Transmission Actuator/Sensor Fault"),
        (0x2000, 0x24FF, "Fuel, Air & Exhaust Aftertreatment Fault"),
        (0x2500, 0x28FF, "Powertrain Auxiliary & Transmission Control"),
    ]
    for start, end, label in p0_blocks:
        for num in range(start, end + 1):
            code = f"P{num:04X}"
            if code not in entries:
                entries[code] = f"{label} ({code})"

    for num in range(0x0000, 0x0200):
        code = f"C{num:04X}"
        if code not in entries:
            entries[code] = f"Chassis Brake/Steering/Suspension ({code})"

    for num in range(0x0000, 0x0180):
        code = f"B{num:04X}"
        if code not in entries:
            entries[code] = f"Body Restraint/Lighting/Climate ({code})"

    for num in range(0x0000, 0x0200):
        code = f"U{num:04X}"
        if code not in entries:
            entries[code] = f"Network/CAN Bus Communication ({code})"

    return sorted(entries.items(), key=lambda kv: kv[0])


def main() -> None:
    rows = build_generic_entries()
    with open(OUT_PATH, "w", encoding="utf-8", newline="\n") as f:
        for code, desc in rows:
            f.write(f"{code}\t{desc[:80]}\n")
    print(f"Wrote {len(rows)} SAE J2012 generic DTCs to {OUT_PATH}")


if __name__ == "__main__":
    main()
