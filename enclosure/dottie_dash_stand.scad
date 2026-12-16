// Dottie Shared Tool-Free Snap-In C-Clip 52mm On-Dash Stand
// Fits both dottie_128_body and dottie_185_body (51.7mm OD barrel) with a firm tool-free snap.
// All dimensions in millimeters.

barrel_od    = 51.7;
collar_id    = 51.2;    // 0.5mm snug spring preload on 51.7mm barrel
collar_od    = 59.2;    // 4.0mm spring wall
collar_depth = 23.5;
tilt_deg     = 12.0;    // Driver-facing upward tilt
open_deg     = 78.0;    // Top snap entry opening (282-deg wrap)
base_w       = 58.0;
base_d       = 32.0;
base_h       = 4.5;
$fn = 96;

module dottie_dash_stand() {
    ring_cy = collar_od / 2 + 8.0;
    half_open = open_deg / 2;

    difference() {
        union() {
            // Flat 3M VHB mounting base
            translate([-base_w / 2, -base_d / 2, 0])
                cube([base_w, base_d, base_h]);

            // Flared pedestal neck connecting base to tilted C-clip cradle
            hull() {
                translate([-20.0, -12.0, base_h - 0.5])
                    cube([40.0, 24.0, 1.0]);
                translate([0, 0, ring_cy])
                    rotate([90 - tilt_deg, 0, 0])
                        translate([0, 0, -collar_depth / 2])
                            cylinder(d = collar_od - 4.0, h = collar_depth);
            }

            // Tilted 52mm C-clip collar
            translate([0, 0, ring_cy])
                rotate([90 - tilt_deg, 0, 0])
                    translate([0, 0, -collar_depth / 2])
                        cylinder(d = collar_od, h = collar_depth);
        }

        // Collar 51.2mm inner bore
        translate([0, 0, ring_cy])
            rotate([90 - tilt_deg, 0, 0])
                translate([0, 0, -collar_depth / 2 - 1.0])
                    cylinder(d = collar_id, h = collar_depth + 2.0);

        // Top 78-deg snap-in C-clip opening
        translate([0, 0, ring_cy])
            rotate([90 - tilt_deg, 0, 0])
                translate([0, 0, -collar_depth / 2 - 1.0])
                    linear_extrude(height = collar_depth + 2.0) {
                        r_cut = collar_od + 20;
                        polygon([
                            [0, 0],
                            [-r_cut * sin(half_open), r_cut * cos(half_open)],
                            [r_cut * sin(half_open),  r_cut * cos(half_open)]
                        ]);
                    }
    }
}

dottie_dash_stand();
