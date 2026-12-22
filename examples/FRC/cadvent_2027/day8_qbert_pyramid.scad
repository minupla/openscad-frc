// CADvent 2027 - Day 8: Q*Bert Pyramid
// Material: Brick (density: 1.765 g/cm^3 / 0.06376 lb/in^3)
// PDF Ref: Volume = 14.766 in^3 (241.97 cm^3), Mass = 0.942 lb (427.07 g), SA = 50.625 in^2 (326.61 cm^2)

IN = 25.4;

/* [Dimensions] */
block_size_in = 0.750;
steps = 5; // [1:1:5]

// Generates a closed 2D staircase polygon with 2*n + 2 vertices for an n x n triangular layer.
function staircase_pts(n, s) = concat(
  [[0, 0]],
  [
    for (i = [0 : n - 1], p = [[(n - i) * s, i * s], [(n - i) * s, (i + 1) * s]]) p
  ],
  [[0, n * s]]
);

module day8_qbert_pyramid() {
  s = block_size_in * IN;
  // Extrude each nested staircase layer from z = 0 to (k + 1) * s (O(steps) extrusions, zero Z seams)
  color([0.74, 0.30, 0.19])
    union() {
      for (k = [0 : steps - 1]) {
        linear_extrude(height = (k + 1) * s, convexity = 6)
          polygon(points = staircase_pts(steps - k, s));
      }
    }
}

day8_qbert_pyramid();
