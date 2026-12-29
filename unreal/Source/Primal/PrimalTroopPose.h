#pragma once

#include "CoreMinimal.h"

// Per animal. Empty unless a social action asks the regular ground solver for
// attention or a free hand. Pad is in world space, at the knuckle marker.
struct FTroopPose
{
    bool Sit=false, Stand=false;
    bool Idle=true;     // free to scratch and yawn where it sits
    double Lie=0;       // on its back, 0 to 1
    double Sprawl=0;    // sits with the legs out in front
    double Attention=0, Yaw=0, Nod=0, Mouth=0;
    int Hand=INDEX_NONE;
    double Reach=0;
    FVector Pad=FVector::ZeroVector;
    FQuat Grip=FQuat::Identity;
    // The other hand helps.
    double Aid=0;
    FVector AidPad=FVector::ZeroVector;
    FQuat AidGrip=FQuat::Identity;
};
