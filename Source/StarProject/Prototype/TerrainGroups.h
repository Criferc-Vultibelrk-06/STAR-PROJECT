#pragma once

#include "CoreMinimal.h"

namespace TerrainGroups
{
    enum class EFamily : uint8 { FoldedRidges, Dunes, ImpactBasins, Count };
    constexpr int32 FamilyCount = static_cast<int32>(EFamily::Count);
    constexpr int32 RegionCount = 24;
    constexpr int32 DemoPlanetCount = 2;

    struct FRecipe
    {
        int32 Seed;
        double RadiusCm;
        // Relative shares of the region sites, in EFamily order. Zero excludes a family.
        double FamilyWeights[FamilyCount];
    };

    struct FRegion
    {
        EFamily Family;
        FVector3d Center, Across, Along; // unit directions in body-local axes
        double WidthCm, ReliefCm, Shape;
    };

    struct FPlanet
    {
        double RadiusCm;
        FRegion Regions[RegionCount];
    };

    struct FSample
    {
        double HeightCm; // signed radial displacement from RadiusCm
        FLinearColor Color;
        EFamily Family;  // family of the closest region site
        int32 RegionIndex;
        float DominantWeight; // largest normalized region contribution
    };

    const TCHAR* FamilyName(EFamily Family);
    // Returns false for an invalid radius or weights and leaves Out untouched.
    bool BuildPlanet(const FRecipe& Recipe, FPlanet& Out);
    const FPlanet& DemoPlanet(int32 Index);
    FSample Sample(const FPlanet& Planet, const FVector3d& BodyDirection);
}
