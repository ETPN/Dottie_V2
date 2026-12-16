// Dottie 1.85" (Waveshare ESP32-S3-LCD-1.85 Without Touch) Gauge Shell
// 4x flush M3x8-10mm rear-screw fastening + 4x self-centering alignment tabs.
// Supports 52mm stepped automotive pod mode (default) or 60mm straight JDM pod mode.
// All dimensions in millimeters.

part = "assembly"; // "assembly" | "body" | "rear_cap"
pod_mode = "52mm"; // "52mm" | "60mm"
$fn = 96;

// --- Waveshare ESP32-S3-LCD-1.85 Dimensions ---
active_view_dia  = 45.8;   // 45.68mm active area + 0.12mm clearance
pcb_pocket_dia   = 50.6;   // Fits 48.08 x 49.95mm board cleanly
front_wall       = 2.2;
pcb_pocket_depth = 8.8;    // Display + ESP32-S3 board stack

// --- Housing Dimensions ---
bezel_od         = (pod_mode == "60mm") ? 63.0 : 58.6;
barrel_od        = (pod_mode == "60mm") ? 59.7 : 51.7;
barrel_id        = (pod_mode == "60mm") ? 54.0 : 46.8;
collar_len       = 12.9;   // Front collar housing 50mm Waveshare PCB + 45-deg internal taper
rear_len         = 25.5;   // Rear speaker & connector chamber (total 38.4mm)
total_len        = collar_len + rear_len;

// --- 4x Flush M3 Screw Fastening ---
bolt_r           = 21.2;
bolt_angles      = [50, 130, 230, 310];
pilot_d          = 2.85;
pilot_depth      = 8.0;

module dottie_185_body() {
    r_in = barrel_id / 2;
    difference() {
        union() {
            difference() {
                union() {
                    // Chamfered front bezel collar
                    cylinder(d1 = bezel_od - 2.4, d2 = bezel_od, h = 2.0);
                    translate([0, 0, 2.0])
                        cylinder(d = bezel_od, h = collar_len - 2.0);
                    // Stepped rear 52mm (or 60mm) barrel
                    translate([0, 0, collar_len])
                        cylinder(d = barrel_od, h = rear_len);
                }

                // Front viewing aperture + 45 deg chamfer
                translate([0, 0, -0.5])
                    cylinder(d1 = active_view_dia + 2.2, d2 = active_view_dia, h = front_wall + 0.5);

                // Front Waveshare PCB pocket
                translate([0, 0, front_wall])
                    cylinder(d = pcb_pocket_dia, h = pcb_pocket_depth);

                // 45-deg support-free internal taper from PCB pocket to rear barrel ID
                translate([0, 0, front_wall + pcb_pocket_depth - 0.01])
                    cylinder(d1 = pcb_pocket_dia, d2 = barrel_id, h = (pcb_pocket_dia - barrel_id) / 2 + 0.02);

                // Rear chamber for 20x30mm 8-ohm 2W speaker + wiring
                translate([0, 0, collar_len])
                    cylinder(d = barrel_id, h = total_len);
            }

            // 4x internal M3 screw bosses at 50, 130, 230, 310 deg (support-free 45-deg ramp)
            for (a = bolt_angles) {
                rotate([0, 0, a - 10.5])
                    rotate_extrude(angle = 21)
                        polygon([
                            [r_in, total_len - 13.6],
                            [r_in + 0.2, total_len - 13.6],
                            [r_in + 0.2, total_len],
                            [r_in - 5.2, total_len],
                            [r_in - 5.2, total_len - 8.4]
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

module dottie_185_rear_cap() {
    cap_t = 4.0;
    r_in = barrel_id / 2;
    tab_specs = [[0, 18], [90, 16], [180, 18], [270, 16]];
    difference() {
        union() {
            // Outer flush disk with 0.6mm bottom chamfer
            cylinder(d1 = barrel_od - 1.2, d2 = barrel_od, h = 0.6);
            translate([0, 0, 0.6])
                cylinder(d = barrel_od, h = cap_t - 0.6);

            // 4x self-centering alignment tabs
            for (ts = tab_specs) {
                a = ts[0];
                half_span = ts[1];
                rotate([0, 0, a - half_span])
                    rotate_extrude(angle = 2 * half_span)
                        polygon([
                            [r_in - 2.7, cap_t],
                            [r_in - 0.3, cap_t],
                            [r_in - 0.3, cap_t + 4.7],
                            [r_in - 1.0, cap_t + 5.5],
                            [r_in - 2.7, cap_t + 5.5]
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

        // Bottom USB-C right-angle cable slot
        translate([-6.0, -14.75, -1])
            cube([12.0, 7.5, cap_t + 2]);

        // Top OBD2 UART / GPS pass-through (5.5mm ID)
        translate([0, 14.0, -1])
            cylinder(d = 5.5, h = cap_t + 2);

        // 2030 Speaker acoustic grille slots
        for (sy = [-4.5, -1.5, 1.5, 4.5]) {
            translate([-10.0, sy - 0.8, -1])
                cube([20.0, 1.6, cap_t + 2]);
        }
    }
}

if (part == "body") {
    dottie_185_body();
} else if (part == "rear_cap") {
    dottie_185_rear_cap();
} else {
    dottie_185_body();
    translate([0, 0, total_len + 12.0]) rotate([0, 180, 0]) color("orange", 0.85) dottie_185_rear_cap();
}
