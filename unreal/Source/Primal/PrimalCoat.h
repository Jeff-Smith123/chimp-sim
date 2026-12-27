#pragma once

#include "CoreMinimal.h"

// Centimetres in the unscaled character rig. The same sample sites are used
// at import to map the surface and during play to follow the animated limbs.
namespace PrimalCoat
{
struct FSite
{
    const TCHAR* Joint;
    FVector Offset;
    double Radius;
};

inline const FSite Sites[]={
    {TEXT("l_frontMidToe2"),{0,0,0},4}, {TEXT("handL"),{0,0,-2},8}, {TEXT("foreL"),{4,0,-6},10},
    {TEXT("r_frontMidToe2"),{0,0,0},4}, {TEXT("handR"),{0,0,-2},8}, {TEXT("foreR"),{4,0,-6},10},
    {TEXT("soleL"),{0,0,4},5}, {TEXT("footL"),{0,0,7},8}, {TEXT("shankL"),{0,0,0},11},
    {TEXT("soleR"),{0,0,4},5}, {TEXT("footR"),{0,0,7},8}, {TEXT("shankR"),{0,0,0},11},
    {TEXT("thighL"),{0,0,-10},14}, {TEXT("thighR"),{0,0,-10},14}, {TEXT("hips"),{-9,0,0},13},
    {TEXT("lumbar"),{6,0,-35},11}, {TEXT("thorax"),{8,0,-29},12}, {TEXT("neck"),{8,0,-11},10},
    {TEXT("upperL"),{0,2,-8},13}, {TEXT("upperR"),{0,-2,-8},13}, {TEXT("thorax"),{-8,0,8},12},
    {TEXT("c_lipUpr"),{-3,0,-4},5}, {TEXT("c_lipUpr"),{-3,0,10},6}, {TEXT("head"),{4,0,12},10}
};
inline constexpr int Count=UE_ARRAY_COUNT(Sites);
static_assert(Count==24,"Keep the coat shader and its eight RGB vectors in sync");
inline constexpr int LightScaleIndex=32;
}
