#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../AtmosphereVisuals.h"
#include "../SurveyWorld.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/VolumeTexture.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"

namespace
{
ASurveyPlanet* FindPlanet(FAutomationTestBase& Test)
{
    UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!World) { Test.AddError(TEXT("No game world")); return nullptr; }
    TActorIterator<ASurveyPlanet> Planet(World);
    if (!Planet) { Test.AddError(TEXT("No survey planet")); return nullptr; }
    return *Planet;
}
FLinearColor Param(UMaterialInstanceDynamic* M, const TCHAR* Name)
{
    FLinearColor V(-1, -1, -1, -1);
    M->GetVectorParameterValue(FHashedMaterialParameterInfo(Name), V);
    return V;
}
}

// Asset wiring, layer geometry and parameter flow for the default (authored) state.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAtmosphereVisualConfiguration, "StarProject.Atmosphere.Visual.Configuration",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FAtmosphereVisualConfiguration::RunTest(const FString&)
{
    using namespace AtmosphereVisuals;
    ASurveyPlanet* Planet = FindPlanet(*this);
    if (!Planet) return false;
    UAtmosphereVisualComponent* Visuals = Planet->Visuals;
    if (!TestNotNull(TEXT("Planet owns the visual component"), Visuals)) return false;
    Visuals->ApplyPreset(EPreset::Authored);

    UMaterialInstanceDynamic* Cloud = Visuals->GetCloudMaterial();
    if (!TestNotNull(TEXT("Cloud material instance"), Cloud)) return false;
    TestTrue(TEXT("Clouds render the dynamic instance"), Planet->Clouds->GetMaterial() == Cloud);
    TestTrue(TEXT("Instance of M_MeridianCloud"), Cloud->GetBaseMaterial() && Cloud->GetBaseMaterial()->GetName() == TEXT("M_MeridianCloud"));
    TestTrue(TEXT("Material is a volumetric-cloud volume"), Cloud->GetBaseMaterial()->MaterialDomain == MD_Volume
        && Cloud->GetBaseMaterial()->bUsedWithVolumetricCloud);

    UTexture* Noise = nullptr;
    Cloud->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Noise")), Noise);
    const UVolumeTexture* Volume = Cast<UVolumeTexture>(Noise);
    if (TestNotNull(TEXT("Noise is a volume texture"), Volume))
    {
        TestEqual(TEXT("Noise volume X"), Volume->GetSizeX(), 128);
        TestEqual(TEXT("Noise volume Y"), Volume->GetSizeY(), 128);
        TestEqual(TEXT("Noise volume Z"), Volume->GetSizeZ(), 128);
        TestTrue(TEXT("Noise tiles (wrap addressing)"), Volume->AddressMode == TA_Wrap);
    }

    // Cloud layer: 3-7 km above datum by default, converted to the renderer's floor below datum.
    const auto* Sky = Planet->Atmosphere.Get();
    const double DatumToRenderer = 1500. - Sky->BottomRadius;
    TestTrue(TEXT("Renderer floor sits below datum"), DatumToRenderer > 0.);
    TestTrue(TEXT("Cloud base 3 km above datum"), FMath::IsNearlyEqual(Planet->Clouds->LayerBottomAltitude - DatumToRenderer, 3., 1.e-3));
    TestTrue(TEXT("Cloud layer 4 km thick"), FMath::IsNearlyEqual(Planet->Clouds->LayerHeight, 4.f, 1.e-3f));
    TestTrue(TEXT("Component reports the same datum base"), FMath::IsNearlyEqual(Visuals->GetCloudLayerBottomAboveDatumKm(), 3., 1.e-3));
    const FLinearColor Layer = Param(Cloud, TEXT("Layer"));
    TestTrue(TEXT("Material layer matches the renderer layer"), FMath::IsNearlyEqual(Layer.R, 1500.f) && FMath::IsNearlyEqual(Layer.G, 3.f)
        && FMath::IsNearlyEqual(Layer.B, 7.f));
    const FLinearColor Cover = Param(Cloud, TEXT("Cover"));
    TestTrue(TEXT("Coverage and extinction reach the material"), FMath::IsNearlyEqual(Cover.R, Visuals->State.CloudCoverage)
        && FMath::IsNearlyEqual(Cover.G, Visuals->State.CloudExtinctionPerM));
    // Stellar direction: material vector agrees with the light that casts the shadows.
    TActorIterator<ASurveyStar> Star(Planet->GetWorld());
    if (TestTrue(TEXT("Star present"), bool(Star)))
    {
        const FLinearColor Sun = Param(Cloud, TEXT("Sun"));
        const FVector ToStar = -Star->Sunlight->GetDirection();
        TestTrue(TEXT("Material sun direction follows the stellar light"),
            FVector(Sun.R, Sun.G, Sun.B).Equals(ToStar, 1.e-3));
        TestTrue(TEXT("Cloud shadows on and bounded"), Star->Sunlight->bCastCloudShadows
            && FMath::IsNearlyEqual(Star->Sunlight->CloudShadowOnSurfaceStrength, Visuals->State.CloudShadowStrength));
    }
    // Default keeps the authored aerosol baseline and has no regional haze.
    TestTrue(TEXT("Authored aerosol baseline unchanged"),
        FMath::IsNearlyEqual(Sky->MieScatteringScale, Visuals->GetBaseMieScatteringScale(), 1.e-6f));
    for (const auto& Haze : Visuals->GetHazeVolumes())
        TestFalse(TEXT("No regional haze in the authored state"), Haze->IsVisible());

    // Exactly the expected atmosphere assets; reruns of the build script must not add copies.
    TArray<FString> Files;
    IFileManager::Get().FindFiles(Files, *(FPaths::ProjectContentDir()/TEXT("Survey/Atmosphere/*.uasset")), true, false);
    Files.Sort();
    TestEqual(TEXT("Atmosphere asset set"), FString::Join(Files, TEXT(",")),
        FString(TEXT("M_BasinCloud.uasset,M_MeridianCloud.uasset,T_CloudNoiseAtlas.uasset,VT_CloudNoise.uasset")));
    return true;
}

// Every preset is bounded, deterministic, reaches the renderer, and the authored state
// restores exactly what was there before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAtmosphereVisualPresets, "StarProject.Atmosphere.Visual.Presets",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FAtmosphereVisualPresets::RunTest(const FString&)
{
    using namespace AtmosphereVisuals;
    ASurveyPlanet* Planet = FindPlanet(*this);
    if (!Planet || !TestNotNull(TEXT("Visual component"), Planet->Visuals.Get())) return false;
    UAtmosphereVisualComponent* Visuals = Planet->Visuals;
    TActorIterator<ASurveyStar> Star(Planet->GetWorld());
    if (!Star) return false;
    Visuals->ApplyPreset(EPreset::Authored);
    const float Mie = Planet->Atmosphere->MieScatteringScale, MieAbs = Planet->Atmosphere->MieAbsorptionScale;
    const float Bottom = Planet->Clouds->LayerBottomAltitude, Height = Planet->Clouds->LayerHeight;
    const float Shadow = Star->Sunlight->CloudShadowOnSurfaceStrength;
    const float Rayleigh = Planet->Atmosphere->RayleighScatteringScale;
    const float AtmosphereHeight = Planet->Atmosphere->AtmosphereHeight;

    double PreviousVisualRange = 0.;
    for (const EPreset Preset : {EPreset::Clear, EPreset::Haze, EPreset::Dust, EPreset::Overcast})
    {
        const FString Name = PresetName(Preset);
        EPreset Parsed;
        TestTrue(Name + TEXT(" parses by name"), ParsePreset(Name.ToLower(), Parsed) && Parsed == Preset);
        const FAtmosphereVisualState S = MakePreset(Preset);
        const FAtmosphereVisualState Clamped = S.Sanitized();
        TestTrue(Name + TEXT(" is inside the documented ranges"),
            Clamped.CloudCoverage == S.CloudCoverage && Clamped.AerosolExtinctionScale == S.AerosolExtinctionScale
            && Clamped.HazeExtinctionPerM == S.HazeExtinctionPerM && Clamped.CloudTopKm == S.CloudTopKm);
        TestTrue(Name + TEXT(" keeps the nominal 3-7 km deck"), S.CloudBaseKm == 3.f && S.CloudTopKm == 7.f);
        Visuals->ApplyPreset(Preset);
        TestTrue(Name + TEXT(" scales only the aerosol term"),
            FMath::IsNearlyEqual(Planet->Atmosphere->MieScatteringScale, Mie * S.AerosolExtinctionScale, 1.e-6f)
            && FMath::IsNearlyEqual(Planet->Atmosphere->MieAbsorptionScale, MieAbs * S.AerosolExtinctionScale, 1.e-6f)
            && Planet->Atmosphere->RayleighScatteringScale == Rayleigh && Planet->Atmosphere->AtmosphereHeight == AtmosphereHeight);
        TestTrue(Name + TEXT(" sets cloud shadow strength"),
            FMath::IsNearlyEqual(Star->Sunlight->CloudShadowOnSurfaceStrength, S.CloudShadowStrength));
        for (int32 I = 0; I < Visuals->GetHazeVolumes().Num(); ++I)
        {
            const ULocalFogVolumeComponent* Haze = Visuals->GetHazeVolumes()[I];
            const float Expected = S.HazeExtinctionPerM * Visuals->HazeSites[I].Weight;
            TestEqual(Name + TEXT(" haze visibility"), Haze->IsVisible(), Expected > 0.f);
            if (Expected > 0.f)
            {
                TestTrue(Name + TEXT(" haze extinction (1/m)"), FMath::IsNearlyEqual(Haze->RadialFogExtinction, Expected));
                // Local Z points along the site's vertical, so the height fog is radial on the sphere.
                TestTrue(Name + TEXT(" haze volume aligned with local vertical"),
                    Haze->GetUpVector().Equals(Visuals->HazeSites[I].Direction.GetSafeNormal(), 1.e-3));
            }
        }
        // Beer-Lambert visual range (2% contrast threshold, ln 50 = 3.91) at the basin floor.
        if (S.HazeExtinctionPerM > 0.f)
        {
            const double Range = 3.912 / S.HazeExtinctionPerM / 1000.;
            if (PreviousVisualRange > 0.) TestTrue(TEXT("Dust is thicker than haze"), Range < PreviousVisualRange);
            PreviousVisualRange = Range;
        }
    }
    Visuals->ApplyPreset(EPreset::Authored);
    TestTrue(TEXT("Authored state restores aerosol"), Planet->Atmosphere->MieScatteringScale == Mie
        && Planet->Atmosphere->MieAbsorptionScale == MieAbs);
    TestTrue(TEXT("Authored state restores the cloud layer"), Planet->Clouds->LayerBottomAltitude == Bottom
        && Planet->Clouds->LayerHeight == Height);
    TestEqual(TEXT("Authored state restores cloud shadows"), Star->Sunlight->CloudShadowOnSurfaceStrength, Shadow);
    for (const auto& Haze : Visuals->GetHazeVolumes()) TestFalse(TEXT("Haze removed"), Haze->IsVisible());
    return true;
}

// Wind drift is integrated in double precision in the planet frame. It must be tangent to
// the surface, compose over split intervals, and stay exact over very long sessions.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAtmosphereWindDrift, "StarProject.Atmosphere.Visual.WindDrift",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FAtmosphereWindDrift::RunTest(const FString&)
{
    using namespace AtmosphereVisuals;
    const FVector3d Basin = FVector3d(.89, .42, -.17).GetSafeNormal();
    const FVector2D Wind(7.5, -2.);
    const FVector3d Hour = WindDisplacementKm(Basin, Wind, 3600.);
    TestTrue(TEXT("Drift is horizontal"), FMath::Abs(FVector3d::DotProduct(Hour, Basin)) < 1.e-9);
    TestTrue(TEXT("Drift speed matches the wind"), FMath::IsNearlyEqual(Hour.Size(), Wind.Size() * 3.6, 1.e-9));
    const FVector3d East = FVector3d::CrossProduct(FVector3d::ZAxisVector, Basin).GetSafeNormal();
    TestTrue(TEXT("Positive east wind moves the pattern east"), FVector3d::DotProduct(Hour, East) > 0.);
    // A year of game time, split into frames, equals one step to well under a metre.
    FVector3d Sum = FVector3d::ZeroVector;
    for (int32 I = 0; I < 8760; ++I) Sum += WindDisplacementKm(Basin, Wind, 3600.);
    TestTrue(TEXT("Split intervals compose over a year"), Sum.Equals(WindDisplacementKm(Basin, Wind, 8760. * 3600.), 1.e-6));
    // Poles and zero wind are regular.
    TestTrue(TEXT("Pole is regular"), !WindDisplacementKm(FVector3d::ZAxisVector, Wind, 60.).ContainsNaN());
    TestTrue(TEXT("Calm air does not move clouds"), WindDisplacementKm(Basin, FVector2D::ZeroVector, 1.e6).IsNearlyZero());

    ASurveyPlanet* Planet = FindPlanet(*this);
    if (Planet && Planet->Visuals)
    {
        UAtmosphereVisualComponent* Visuals = Planet->Visuals;
        const FVector3d Before = Visuals->GetWindDisplacementKm();
        Visuals->Advance(600.);
        const FVector3d Step = Visuals->GetWindDisplacementKm() - Before;
        const FVector2D Used = Visuals->State.CloudWindEastNorthMS;
        TestTrue(TEXT("Runtime drift follows the sampled mean wind"), FMath::IsNearlyEqual(Step.Size(), Used.Size() * .6, 1.e-6));
        TestTrue(TEXT("Mean wind from the shared atmosphere model is finite and modest"), Used.Size() < 60.);
    }
    return true;
}
#endif
