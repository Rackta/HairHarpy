// The braid segment at the lowest density (Photo Reports/2026-11-23 Fake Braids/Segment Exemplar/segment_lowest.obj):
// the chamfer strip collapsed into one line, each end three triangles, the long sides at the ends' edge size (5 edges),
// fitted so its herringbone copies meet exactly — 16 points, 12 polygons (a triangle: its 4th corner -1).
const int SEGL2_NV = 16, SEGL2_NF = 12;
const double SEGL2_V[SEGL2_NV][3] = {
  {1.210245, 0.021695, 0.002798},
  {0.909755, 0.728802, 0.002798},
  {1.209498, -2.142443, -1.001615},
  {0.910502, -2.849550, -1.001615},
  {-0.044732, -0.786893, -0.246044},
  {0.463771, -1.196824, -0.139954},
  {0.239951, -0.348001, -0.498988},
  {0.788543, 0.000988, 0.186864},
  {0.909755, -0.685411, 0.002798},
  {0.463770, 0.217389, -0.139955},
  {0.774412, -2.145632, -1.176324},
  {0.910502, -1.435337, -1.001615},
  {0.467986, -2.343966, -0.828769},
  {-0.050413, -1.327036, -0.736709},
  {0.467987, -0.929752, -0.828770},
  {0.239951, -1.762215, -0.498988},
};
const int SEGL2_F[SEGL2_NF][4] = {
  {5, 4, 13, 15},
  {4, 6, 14, 13},
  {7, 8, 0, -1},
  {1, 9, 7, -1},
  {1, 7, 0, -1},
  {10, 11, 2, -1},
  {3, 12, 10, -1},
  {3, 10, 2, -1},
  {4, 5, 8, 7},
  {6, 4, 7, 9},
  {11, 10, 13, 14},
  {10, 12, 15, 13},
};
