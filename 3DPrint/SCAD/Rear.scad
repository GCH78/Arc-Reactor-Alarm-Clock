// -----------------------------------------
// Arc Reactor Alarm Clock - Rear Housing V2
// For ESP32 DevKitC (USB offset 1.5mm) + TFT 2.4"
// Author: Gaëtan + Copilot
// -----------------------------------------

$fn=100;  // Smooth curves

// Dimensions
outer_diameter = 150;
depth = 35;

// ESP32 parameters
esp32_w = 28.5;
esp32_h = 58;
esp32_usb_offset = 1.5;  // distance under PCB
usb_width = 8.5;
usb_height = 4.5;

// TFT parameters
tft_w = 42.72;
tft_h = 77.18;
tft_depth = 5.6;  // tolerance included

// NeoPixel ring placement
ring_d = 68;
ring_depth = 4;

// Housing
difference() {

    // Main body
    cylinder(h = depth, d = outer_diameter);

    // Hollow pocket
    translate([0,0,2])
        cylinder(h = depth-2, d = outer_diameter-6);

    // TFT cavity
    translate([0, -40, 5])
        cube([tft_w+1, tft_h+1, tft_depth], center=true);

    // ESP32 cavity
    translate([0, 30, 10])
        cube([esp32_w+2, esp32_h+2, 14], center=true);

    // USB opening (front bottom)
    translate([0, -outer_diameter/2 + 8, esp32_usb_offset + 8])
        cube([usb_width, 12, usb_height], center=true);

    // NeoPixel recess
    translate([0,0,8])
        cylinder(h = ring_depth, d = ring_d+4);
}

// Add USB chamfer
translate([0, -outer_diameter/2 + 8, esp32_usb_offset + 8])
    rotate([90,0,0])
        cylinder(h=3, r1=usb_width/2, r2=usb_width/2 + 1);

// Internal support posts (4x)
for (i=[-1,1], j=[-1,1]) {
    translate([i*40, j*40, 0])
        cylinder(h=depth, d=6);
}