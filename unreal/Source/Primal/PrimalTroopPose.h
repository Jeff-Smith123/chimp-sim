#pragma once

#include "CoreMinimal.h"

// Per animal. Empty unless a social action asks the regular ground solver for
// attention or a free hand. Pad is in world space, at the knuckle marker.
struct FTroopPose
{
    bool Sit=false, Stand=false;
    double Attention=0, Yaw=0, Nod=0, Mouth=0;
    int Hand=INDEX_NONE;
    double Reach=0;
    FVector Pad=FVector::ZeroVector;
    FQuat Grip=FQuat::Identity;
};
