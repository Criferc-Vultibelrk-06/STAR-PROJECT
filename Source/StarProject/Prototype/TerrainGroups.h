#pragma once

#include "CoreMinimal.h"

namespace TerrainGroups
{
    enum class EBody : uint8 { Meridian, Cinder };
    enum class EFamily : uint8 { VolcanicTableland, ImpactStructure, Count };
    // Butte is appended so the existing variant values stay stable.
    enum class EVariant : uint8 { Plateau, Mesa, SimpleCrater, ComplexCrater, Butte };
    constexpr int32 FamilyCount = static_cast<int32>(EFamily::Count);
    constexpr int32 RegionCount = 24;
    constexpr int32 DemoPlanetCount = 2;

    struct FRecipe
    {
        int32 Seed;
        double RadiusCm;
        // Relative shares of the region sites, in EFamily order. Zero excludes a family.
        double FamilyWeights[FamilyCount];
        EBody Body;
    };

    struct FRegion
    {
        EFamily Family;
        EVariant Variant;
        FVector3d Center, Across, Along; // unit directions in body-local axes
        int32 Seed;
        int32 Order; // bedrock first, impact excavation and ejecta second
        double SizeMeters, StrikeRadians, ReliefMeters;
        // Individual features are uniformly miniaturized to fit neighboring cells on the exhibit globe.
        double DemoCmPerMeter;
        double Aspect;
    };

    struct FPlanet
    {
        double RadiusCm; // exhibit radius, not the host planet's physical radius
        EBody Body;
        FRegion Regions[RegionCount];
    };

    struct FMaterialWeights
    {
        double ExposedRock, SurfaceCover, Ejecta;
    };

    struct FSample
    {
        double HeightCm; // signed radial displacement from RadiusCm
        FLinearColor Color;
        EFamily Family;  // family of the closest region site
        int32 RegionIndex;
        float DominantWeight; // largest normalized region contribution
        EVariant Variant; // variant of the dominant region
        FMaterialWeights Materials;
    };

    // Horizontal sizes, in authored metres, that a volcanic tableland's scarp needs the
    // surface sampler to keep: the narrowest bench, the narrowest cliff run (horizontal
    // width of one cliff tier) and the widest rim-to-cliff-foot band. All zero for other families.
    struct FScarpExtent
    {
        double NarrowestBenchMeters = 0., NarrowestCliffRunMeters = 0., ScarpBandMeters = 0.;
    };

    const TCHAR* FamilyName(EFamily Family);
    const TCHAR* VariantName(EVariant Variant);
    // Returns false for an invalid radius or weights and leaves Out untouched.
    bool BuildPlanet(const FRecipe& Recipe, FPlanet& Out);
    const FPlanet& DemoPlanet(int32 Index);
    FSample Sample(const FPlanet& Planet, const FVector3d& BodyDirection);

    // The full-scale fixture uses the same tableland cross-section, in metres.
    using FVolcanicSampler = TFunction<double(FVector2D, FMaterialWeights&, double& OutCoverage)>;
    FVolcanicSampler MakeVolcanicSampler(const FRegion& Region, EBody Body, bool bIncludeRemnants = true);
    FScarpExtent ScarpExtent(const FRegion& Region, EBody Body);
}
