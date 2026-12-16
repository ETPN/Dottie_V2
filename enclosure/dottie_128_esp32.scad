// Dottie 1.28" (GC9A01 + ESP-WROOM-32 + Breakout PCBs) 52mm Gauge Shell
// 4x flush M3x8-10mm rear-screw fastening + 4x self-centering alignment tabs + slide-in PCB sled.
// All dimensions in millimeters.

part = "assembly"; // "assembly" | "body" | "sled" | "rear_cap"
$fn = 96;

// --- Shared 52mm Pod Interface ---
barrel_od        = 51.7;   // Fits standard 52mm (2-1/16") gauge pod & snap stand
barrel_id        = 46.8;   // 2.45mm wall thickness (R = 23.4)
bezel_od         = 67.0;   // Chamfered front bezel (clears 39.4mm round + 29.0x27.8mm pin tab)
bezel_len        = 22.0;   // Deep front collar for keyhole PCB pocket + 45-deg Dupont wire bay
total_len        = 74.0;   // Deep barrel for ESP-WROOM-32 + rear connectors

// --- 4x Flush M3 Screw Fastening ---
bolt_r           = 21.2;   // Bolt circle radius
bolt_angles      = [50, 130, 230, 310];
pilot_d          = 2.85;   // Self-tapping M3 pilot (or M3x4mm heat-set insert)
pilot_depth      = 8.0;

// --- 1.28" GC9A01 Display Cutout & Asymmetric Keyhole Pocket ---
view_dia         = 32.8;   // Active area 32.4mm + 0.4mm clearance
front_wall       = 2.4;
pcb_dia          = 39.4;   // 38.0mm round PCB + 0.7mm radial clearance
pcb_tab_w        = 29.0;   // 27mm 7-pin tab width + clearance
pcb_tab_reach    = 27.8;   // 26.5mm 7-pin tab reach from LCD center + 1.3mm clearance
pcb_pocket_depth = 4.4;

// --- Dual-Deck Axial Sled ---
sled_len         = 57.6;   // Snugly trapped behind rear cap alignment tabs
sled_rail_w      = 46.24;  // Snug ~0.25mm slip-fit inside 46.8mm ID / rail slots
esp_w            = 29.0;   // ESP-WROOM-32 width
deck_gap         = 15.5;   // Clearance above lower deck for ESP32 + headers

module dottie_128_body() {
    difference() {
        union() {
            difference() {
                union() {
                    // Chamfered front bezel
                    cylinder(d1 = bezel_od - 2.4, d2 = bezel_od, h = 2.0);
                    translate([0, 0, 2.0])
                        cylinder(d = bezel_od, h = bezel_len - 2.0);
                    // Main 52mm barrel
                    translate([0, 0, bezel_len])
                        cylinder(d = barrel_od, h = total_len - bezel_len);
                }

                // Front viewing aperture + 45 deg chamfer
                translate([0, 0, -0.5])
                    cylinder(d1 = view_dia + 2.2, d2 = view_dia, h = front_wall + 0.5);

                // Recessed asymmetric keyhole display PCB pocket (round LCD + 7-pin tab)
                translate([0, 0, front_wall]) {
                    cylinder(d = pcb_dia, h = pcb_pocket_depth + 0.05);
                    translate([-pcb_tab_w / 2, -pcb_tab_reach, 0])
                        cube([pcb_tab_w, pcb_tab_reach, pcb_pocket_depth + 0.05]);
                }

                // Rear 7-pin header / Dupont wire relief bay + 45-deg support-free taper to barrel bore
                translate([0, 0, front_wall + pcb_pocket_depth]) {
                    cylinder(d = barrel_id, h = 7.2);
                    translate([-pcb_tab_w / 2, -pcb_tab_reach, 0])
                        cube([pcb_tab_w, pcb_tab_reach, 7.2]);
                }
                hull() {
                    translate([0, 0, 13.95]) {
                        cylinder(d = barrel_id, h = 0.1);
                        translate([-pcb_tab_w / 2, -pcb_tab_reach, 0])
                            cube([pcb_tab_w, pcb_tab_reach, 0.1]);
                    }
                    translate([0, 0, 21.95])
                        cylinder(d = barrel_id, h = 0.1);
                }

                // Main internal barrel bore
                translate([0, 0, 22.0])
                    cylinder(d = barrel_id, h = total_len);
            }

            // Internal axial sled guide rails (left & right, anchored into barrel wall with 45-deg lead-in ramp)
            rail_len = 38.3;
            for (sx = [-1, 1]) {
                hull() {
                    translate([sx * (barrel_id / 2 + 0.5), 0, 22.5]) {
                        translate([-0.5, -5.63, 0]) cube([1.0, 2.2, 0.1]);
                        translate([-0.5, 3.43, 0]) cube([1.0, 2.2, 0.1]);
                    }
                    translate([sx * (barrel_id / 2 - 2.2), 0, 24.7]) {
                        translate([-1.5, -5.63, 0]) cube([3.0, 2.2, 0.1]);
                        translate([-1.5, 3.43, 0]) cube([3.0, 2.2, 0.1]);
                    }
                }
                translate([sx * (barrel_id / 2 - 2.2), 0, 24.7]) {
                    translate([-1.5, -5.63, 0])
                        cube([3.7, 2.2, rail_len]);
                    translate([-1.5, 3.43, 0])
                        cube([3.7, 2.2, rail_len]);
                }
            }

            // 4x internal M3 screw bosses at 50, 130, 230, 310 deg (support-free 45-deg ramp)
            for (a = bolt_angles) {
                rotate([0, 0, a - 10.5])
                    rotate_extrude(angle = 21)
                        polygon([
                            [23.4, total_len - 13.6],
                            [23.6, total_len - 13.6],
                            [23.6, total_len],
                            [18.2, total_len],
                            [18.2, total_len - 8.4]
                        ]);
            }
        }

        // 4x blind M3 pilot holes in rear face
        for (a = bolt_angles) {
            translate([bolt_r * cos(a), bolt_r * sin(a), total_len - pilot_depth])
                cylinder(d = pilot_d, h = pilot_depth + 0.1);
        }
    }
}

module dottie_128_pcb_sled() {
    linear_extrude(height = sled_len)
        difference() {
            polygon([
                [-16.8, -10.5], [16.8, -10.5],
                [16.8, -2.95],  [22.85, -2.95],
                [23.12, -1.80], [23.12, 1.80],
                [22.85, 2.95],  [17.5, 2.95],
                [17.5, 8.8],    [-17.5, 8.8],
                [-17.5, 2.95],  [-22.85, 2.95],
                [-23.12, 1.80], [-23.12, -1.80],
                [-22.85, -2.95], [-16.8, -2.95]
            ]);
            polygon([
                [-14.6, -8.2], [-14.6, 6.4],
                [14.6, 6.4],   [14.6, -8.2]
            ]);
        }
}

module dottie_128_rear_cap() {
    cap_t = 4.0;
    tab_specs = [[0, 18], [90, 16], [180, 18], [270, 16]];
    difference() {
        union() {
            // Outer flush disk with 0.6mm bottom chamfer
            cylinder(d1 = barrel_od - 1.2, d2 = barrel_od, h = 0.6);
            translate([0, 0, 0.6])
                cylinder(d = barrel_od, h = cap_t - 0.6);

            // 4x self-centering alignment tabs (clears 46.8mm barrel ID + 4 screw bosses)
            for (ts = tab_specs) {
                a = ts[0];
                half_span = ts[1];
                rotate([0, 0, a - half_span])
                    rotate_extrude(angle = 2 * half_span)
                        polygon([
                            [20.7, cap_t],
                            [23.1, cap_t],
                            [23.1, cap_t + 4.7],
                            [22.4, cap_t + 5.5],
                            [20.7, cap_t + 5.5]
                        ]);
            }
        }

        // 4x flush M3 countersunk/counterbored screw holes (support-free 45-deg cone)
        for (a = bolt_angles) {
            translate([bolt_r * cos(a), bolt_r * sin(a), -0.1]) {
                cylinder(d = 6.0, h = 1.6);
                translate([0, 0, 1.5])
                    cylinder(d1 = 6.0, d2 = 3.4, h = 1.3);
                cylinder(d = 3.4, h = cap_t + 0.2);
            }
        }

        // USB cable cutout (bottom)
        translate([-6.0, -14.0, -1])
            cube([12.0, 8.0, cap_t + 2]);

        // MicroSD card slot access (upper-left)
        translate([-12.5, 6.8, -1])
            cube([14.0, 3.4, cap_t + 2]);

        // MODE button socket (3x6x5mm 2-pin DIP tact switch, 6.3x3.8mm press-fit)
        translate([8.5 - 3.15, 8.5 - 1.9, -1])
            cube([6.3, 3.8, cap_t + 2]);

        // OBD2 UART / GPS cable pass-through (top, 5.5mm ID)
        translate([0, 14.2, -1])
            cylinder(d = 5.5, h = cap_t + 2);

        // Acoustic vent slots for mic & buzzer
        for (sy = [-2.5, 0.5, 3.5]) {
            translate([-7.5, sy - 0.8, -1])
                cube([15.0, 1.6, cap_t + 2]);
        }
    }
}

if (part == "body") {
    dottie_128_body();
} else if (part == "sled") {
    dottie_128_pcb_sled();
} else if (part == "rear_cap") {
    dottie_128_rear_cap();
} else {
    dottie_128_body();
    translate([0, 0, 6.8]) color("cyan", 0.75) dottie_128_pcb_sled();
    translate([0, 0, total_len + 12.0]) rotate([0, 180, 0]) color("orange", 0.85) dottie_128_rear_cap();
}
