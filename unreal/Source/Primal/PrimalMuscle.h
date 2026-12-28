#pragma once

#include "CoreMinimal.h"

// Muscles, shoulder blades and soft tissue under the skin. The skeleton
// decides where a limb is and how hard it works. The coat and skin materials
// then push every vertex and hair near a muscle outwards, so no bone moves
// and the meshes stay as they are.
//
// Each muscle fills one row of a small float texture, four texels wide:
//   0  centre in the bind pose (cm), and the edge of its side of the body
//   1  axis in the bind pose divided by the half length, and 1/radius
//   2  how far it pushes, in world space (cm), at the centre, and the body's scale
//   3  rotation from the bind pose to the world
// The rows of the frame before follow, for the motion vectors. Without them the
// temporal anti-aliasing smears the coat where a muscle swells.
namespace PrimalMuscle
{
inline constexpr int PerSide=16;
inline constexpr int Count=2*PerSide+1; // left, right, belly
inline constexpr int Columns=4;
inline constexpr int Rows=2*Count; // this frame, then the frame before it
// The skin between two muscles sinks a little as they swell. Keep in step
// with the shader in MuscleMaterials.inl and the preview in tests/motion.
inline constexpr double Groove=2.2;
// Width in cm of the fade towards the other side of the body.
inline constexpr double EdgeWidth=6.;
}
