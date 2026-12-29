#pragma once
#include "CoreMinimal.h"

namespace ForestLight
{
    // Only static scenery receives the terrain sky bake. Do not bind it to
    // moving splines, the water, atmospheric sprites, or character materials.
    inline bool Receives(FName Material)
    {
        static const TSet<FName> Receivers={
            TEXT("M_ForestFloor"),TEXT("M_Litter"),TEXT("M_Undergrowth"),TEXT("M_Bark"),
            TEXT("M_Stone"),TEXT("M_rock_moss_set_01"),TEXT("M_rock_moss_set_02"),
            TEXT("M_rock_face_02"),TEXT("M_root_cluster_01"),TEXT("M_tree_stump_01"),
            TEXT("M_dead_tree_trunk_02"),TEXT("M_dry_branches_medium_01"),TEXT("M_figwood"),
            TEXT("M_tree_small_02_trunk"),TEXT("M_island_tree_01_trunk"),TEXT("M_jacaranda_tree_trunk")
        };
        return Receivers.Contains(Material);
    }
}
