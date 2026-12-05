#pragma once
// The face shadow's SDF picture (as Genshin's / the MeshBites generator's) made from light steps, inside HairHarpy.
// Recording 20261126-212449 (SDF, 26.11): 12 light steps painted in 3D-Coat, each saved from Photoshop by hand (13 × Save As, one
// lost in the Temp folder), then an outside generator — about 40 minutes, a step down the face's middle and flat islands on the nose.
// Here the steps are the Paint room's layers (or the PNG pictures already made) and the picture goes straight to the shader.
#include <QImage>
#include <QString>
#include <vector>

namespace hm::paint {

struct FaceSdfResult {
  QImage sdf;                  // Grayscale16: per texel the light's turn (0 — from the front, 1 — from behind) where it goes dark
  QImage mask;                 // Grayscale8: 255 — the face (Packed_SDF's blue, as the outside generator writes it)
  int steps = 0;               // the masks used
  long long face = 0;          // texels of the face
  long long relit = 0;         // texels dark at a step and lit again at a later one (dark from the step after their last lit one)
  int jumpAt = -1;             // the step where the most of the face went dark at once (an in-between step would smooth it); -1 — even
  double jumpShare = 0;        // that step's share of the face
  QString err;                 // empty — made
};

// lit: one picture per light step in order — step 0 the light in front (the most lit), the last from the side or behind; > 127 = lit
// (any format: the gray of the colour, transparent — dark). face: > 127 = the face (null — where step 0 is lit). a0 / a1: the first
// and the last step's light as a share of 180°. Between two steps a texel goes dark where the shadow's edge passes it: by its
// distances to the shadow of the step before and to the light of the step after — smooth, no bands.
FaceSdfResult faceSdf(const std::vector<QImage>& lit, const QImage& face = {}, double a0 = 0, double a1 = 1);
// (30.11, the Face SDF map painted in the Paint room) the same with each step's own light angle (a share of 180°, rising; at[0] — the base)
FaceSdfResult faceSdf(const std::vector<QImage>& lit, const QImage& face, const std::vector<double>& at);

// pictures given in any order: sorted by how much is lit, the most first
std::vector<QImage> sortStepsByLight(std::vector<QImage> pics);

}  // namespace hm::paint
