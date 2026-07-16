// Arc Reactor Alarm Clock — Front Housing
// Compatible with 2.4" ILI9341 TFT (320×240) + WS2812B LED ring

difference() {
  // Main circular face plate
  cylinder(h = 5, r = 60, center = true);

  // Center cutout for NeoPixel ring (inner diameter ~36mm)
  translate([0, 0, -1])
    cylinder(h = 7, r = 18, center = true);

  // Outer ring channel for LEDs (depth 5mm, width 6mm)
  translate([0, 0, 2.5])
    linear_extrude(height = 3, center = true)
    difference() {
      circle(r = 48);
      circle(r = 42);
    }

  // Display window cutout (TFT is ~56×41mm)
  translate([0, -12, -1])
    linear_extrude(height = 7, center = true) {
      square(size = [58, 43], center = true);
    }

  // Mounting holes (M3, 4 corners at r=50mm)
  for (a = [45, 135, 225, 315]) {
    translate([50 * cos(a), 50 * sin(a), -1])
      cylinder(h = 7, r = 2.2, center = true);
  }

  // Button hole (bottom edge)
  translate([0, -55, -1])
    linear_extrude(height = 7, center = true)
      circle(r = 4);
}

// Outer rim / bezel lip
translate([0, 0, -2.5])
  cylinder(h = 3, r = 62, center = true);

// Display cover glass (optional print)
translate([0, -12, 3])
  linear_extrude(height = 1.5, center = true) {
    square(size = [60, 45], center = true);
  }
