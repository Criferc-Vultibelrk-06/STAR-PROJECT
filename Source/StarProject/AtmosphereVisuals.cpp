#include "AtmosphereVisuals.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"
#include "SurveyWorld.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace AtmosphereVisuals
{
namespace
{
const TCHAR* const CloudMaterialPath = TEXT("/Game/Survey/Atmosphere/M_MeridianCloud.M_MeridianCloud");
// Pattern scales, km. Weather banks of a few hundred km, cloud bodies tiling every 13 km,
// erosion detail every 2.1 km. Authored art controls, not derived from physics.
constexpr float WeatherScaleKm = 190.f, ShapeTileKm = 13.f, DetailTileKm = 2.1f;
// Mean wind is sampled at the middle of the nominal cloud layer.
constexpr double WindSampleAltitudeM = 5000.;
TAutoConsoleVariable<int32> CVarCloudView(TEXT("Star.Atmosphere.CloudView"), 1,
    TEXT("Development view of the Meridian cloud field: 1 full, 0 without edge erosion (low cost), ")
    TEXT("2 uniform layer, 3 weather mask and vertical profile only."));
}

const TCHAR* PresetName(EPreset Preset)
{
    switch (Preset)
    {
    case EPreset::Clear: return TEXT("Clear");
    case EPreset::Haze: return TEXT("Haze");
    case EPreset::Dust: return TEXT("Dust");
    case EPreset::Overcast: return TEXT("Overcast");
    default: return TEXT("Authored");
    }
}

bool ParsePreset(const FString& Name, EPreset& Out)
{
    for (uint8 I = 0; I < uint8(EPreset::Count); ++I)
        if (Name.Equals(PresetName(EPreset(I)), ESearchCase::IgnoreCase)) { Out = EPreset(I); return true; }
    return false;
}

FAtmosphereVisualState MakePreset(EPreset Preset)
{
    FAtmosphereVisualState S; // Authored Meridian: broken cumulus deck, 3-7 km, baseline aerosol.
    switch (Preset)
    {
    case EPreset::Clear:
        S.CloudCoverage = .2f; S.Cumuliform = .75f;
        S.AerosolExtinctionScale = .55f;
        break;
    case EPreset::Haze:
        S.CloudCoverage = .42f; S.Cumuliform = .45f;
        S.AerosolExtinctionScale = 1.8f;
        S.HazeExtinctionPerM = 8.e-5f; S.HazeScaleHeightKm = 1.3f; // ~49 km visual range near the floor
        S.HazeAlbedo = FLinearColor(.9f, .82f, .7f);
        break;
    case EPreset::Dust:
        S.CloudCoverage = .3f; S.Cumuliform = .4f; S.CloudExtinctionPerM = .0045f;
        S.AerosolExtinctionScale = 3.5f;
        S.HazeExtinctionPerM = 3.e-4f; S.HazeScaleHeightKm = .8f;  // ~13 km visual range near the floor
        S.HazeAlbedo = FLinearColor(.84f, .66f, .47f);
        S.CloudShadowStrength = .5f;
        break;
    case EPreset::Overcast:
        S.CloudCoverage = .86f; S.Cumuliform = .3f; S.CloudExtinctionPerM = .007f;
        S.CloudShadowStrength = .7f;
        break;
    default:
        break;
    }
    return S;
}

FVector3d WindDisplacementKm(const FVector3d& Up, const FVector2D& EastNorthMS, double Seconds)
{
    const FVector3d U = Up.GetSafeNormal();
    FVector3d East = FVector3d::CrossProduct(FVector3d::ZAxisVector, U);
    East = East.SizeSquared() > 1.e-12 ? East.GetSafeNormal() : FVector3d::YAxisVector;
    const FVector3d North = FVector3d::CrossProduct(U, East);
    return (East*EastNorthMS.X + North*EastNorthMS.Y) * (Seconds * .001);
}
}

FAtmosphereVisualState FAtmosphereVisualState::Sanitized() const
{
    FAtmosphereVisualState S = *this;
    S.CloudCoverage = FMath::Clamp(S.CloudCoverage, 0.f, 1.f);
    S.CloudExtinctionPerM = FMath::Clamp(S.CloudExtinctionPerM, 0.f, .05f);
    S.CloudBaseKm = FMath::Clamp(S.CloudBaseKm, 0.f, 30.f);
    S.CloudTopKm = FMath::Clamp(S.CloudTopKm, S.CloudBaseKm + .5f, 40.f);
    S.CloudBaseSoftnessKm = FMath::Clamp(S.CloudBaseSoftnessKm, .05f, FMath::Min(5.f, S.CloudTopKm - S.CloudBaseKm));
    S.Cumuliform = FMath::Clamp(S.Cumuliform, 0.f, 1.f);
    S.EdgeErosion = FMath::Clamp(S.EdgeErosion, 0.f, 1.f);
    S.CloudWindEastNorthMS = S.CloudWindEastNorthMS.ClampAxes(-150., 150.);
    S.EvolutionPerHour = FMath::Clamp(S.EvolutionPerHour, 0.f, 10.f);
    S.AerosolExtinctionScale = FMath::Clamp(S.AerosolExtinctionScale, .1f, 8.f);
    S.HazeExtinctionPerM = FMath::Clamp(S.HazeExtinctionPerM, 0.f, .002f);
    S.HazeScaleHeightKm = FMath::Clamp(S.HazeScaleHeightKm, .1f, 5.f);
    S.HazeAlbedo = FLinearColor(FMath::Clamp(S.HazeAlbedo.R, 0.f, 1.f), FMath::Clamp(S.HazeAlbedo.G, 0.f, 1.f),
        FMath::Clamp(S.HazeAlbedo.B, 0.f, 1.f));
    S.CloudShadowStrength = FMath::Clamp(S.CloudShadowStrength, 0.f, 1.f);
    S.CloudShadowOnAtmosphere = FMath::Clamp(S.CloudShadowOnAtmosphere, 0.f, 1.f);
    S.CloudAmbientFraction = FMath::Clamp(S.CloudAmbientFraction, 0.f, .5f);
    return S;
}

UAtmosphereVisualComponent::UAtmosphereVisualComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork; // after the pawn and star have moved
    // Regional haze collects in the Impact Basin and, more weakly, in the port valley.
    HazeSites.Add({FVector(.89,.42,-.17).GetSafeNormal(), 150.f, 1.f, 0.f});
    HazeSites.Add({FVector::XAxisVector, 30.f, .4f, 0.f});
}

UVolumetricCloudComponent* UAtmosphereVisualComponent::Clouds() const
{
    const auto* Planet = Cast<ASurveyPlanet>(GetOwner());
    return Planet ? Planet->Clouds.Get() : nullptr;
}
USkyAtmosphereComponent* UAtmosphereVisualComponent::Sky() const
{
    const auto* Planet = Cast<ASurveyPlanet>(GetOwner());
    return Planet ? Planet->Atmosphere.Get() : nullptr;
}
UDirectionalLightComponent* UAtmosphereVisualComponent::StarLight() const
{
    if (const UWorld* World = GetWorld())
        for (TActorIterator<ASurveyStar> Star(World); Star; ++Star) return Star->Sunlight;
    return nullptr;
}
double UAtmosphereVisualComponent::PlanetRadiusKm() const
{
    return SurveyAtmosphere::GetPlanet(0).RadiusKm; // Meridian; the only playable body so far
}
double UAtmosphereVisualComponent::DatumToRendererKm() const
{
    // Renderer altitudes start at the sky atmosphere floor, which ASurveyPlanet places below datum.
    const auto* S = Sky();
    return S ? PlanetRadiusKm() - S->BottomRadius : 0.;
}
double UAtmosphereVisualComponent::GetCloudLayerBottomAboveDatumKm() const
{
    const auto* C = Clouds();
    return C ? C->LayerBottomAltitude - DatumToRendererKm() : 0.;
}

void UAtmosphereVisualComponent::BeginPlay()
{
    Super::BeginPlay();
    if (auto* C = Clouds())
    {
        OriginalCloudMaterial = C->GetMaterial();
        CloudTemplate = LoadObject<UMaterialInterface>(nullptr, AtmosphereVisuals::CloudMaterialPath);
        if (CloudTemplate)
        {
            CloudMaterial = UMaterialInstanceDynamic::Create(CloudTemplate, this, TEXT("MeridianCloudVisuals"));
            C->SetMaterial(CloudMaterial);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Atmosphere visuals: %s not found; keeping %s. Cook /Game/Survey/Atmosphere."),
                AtmosphereVisuals::CloudMaterialPath, *GetNameSafe(OriginalCloudMaterial));
        }
    }
    FString Requested;
    AtmosphereVisuals::EPreset FromCommandLine;
    if (FParse::Value(FCommandLine::Get(), TEXT("AtmospherePreset="), Requested) && AtmosphereVisuals::ParsePreset(Requested, FromCommandLine))
        ApplyPreset(FromCommandLine);
    else
        ApplyPreset(AtmosphereVisuals::EPreset::Authored);
}

void UAtmosphereVisualComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* S = Sky(); S && BaseMieScattering >= 0.f)
    {
        S->SetMieScatteringScale(BaseMieScattering);
        S->SetMieAbsorptionScale(BaseMieAbsorption);
    }
    if (auto* C = Clouds(); C && CloudMaterial) C->SetMaterial(OriginalCloudMaterial);
    for (auto& Volume : HazeVolumes) if (Volume) Volume->DestroyComponent();
    HazeVolumes.Reset();
    Super::EndPlay(Reason);
}

void UAtmosphereVisualComponent::ApplyPreset(AtmosphereVisuals::EPreset InPreset)
{
    Preset = InPreset;
    State = AtmosphereVisuals::MakePreset(InPreset);
    Apply();
}

void UAtmosphereVisualComponent::Advance(double Seconds)
{
    const FAtmosphereVisualState S = State.Sanitized();
    FVector2D Wind = S.CloudWindEastNorthMS;
    FVector3d Up = FVector3d(.89,.42,-.17).GetSafeNormal();
    if (const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
    {
        FVector Eye; FRotator Unused;
        PC->GetPlayerViewPoint(Eye, Unused);
        const FVector3d Relative = FVector3d(Eye) - FVector3d(GetOwner()->GetActorLocation());
        if (!Relative.IsNearlyZero()) Up = GetOwner()->GetActorQuat().Inverse().RotateVector(Relative).GetSafeNormal();
    }
    if (bWindFromAtmosphereModel)
    {
        const auto Air = SurveyAtmosphere::Sample(SurveyAtmosphere::GetPlanet(0), AtmosphereVisuals::WindSampleAltitudeM,
            FMath::Asin(FMath::Clamp(Up.Z, -1., 1.)));
        Wind = FVector2D(Air.EastWindMS, Air.NorthWindMS);
        State.CloudWindEastNorthMS = Wind;
    }
    WindKm += AtmosphereVisuals::WindDisplacementKm(Up, Wind, Seconds);
    EvolutionPhase = FMath::Fmod(EvolutionPhase + Seconds / 3600. * S.EvolutionPerHour, 4096.);
}

void UAtmosphereVisualComponent::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(Dt, TickType, ThisTickFunction);
    Advance(Dt); // game time; the authoritative environment clock replaces this when it exists
    Apply();
}

void UAtmosphereVisualComponent::EnsureHazeVolumes()
{
    AActor* Owner = GetOwner();
    while (HazeVolumes.Num() < HazeSites.Num())
    {
        auto* Volume = NewObject<ULocalFogVolumeComponent>(Owner, *FString::Printf(TEXT("RegionalHaze_%d"), HazeVolumes.Num()));
        Volume->SetupAttachment(Owner->GetRootComponent());
        Volume->RegisterComponent();
        HazeVolumes.Add(Volume);
    }
}

void UAtmosphereVisualComponent::Apply()
{
    const FAtmosphereVisualState S = State.Sanitized();
    AActor* Owner = GetOwner();
    if (!Owner) return;
    const double RadiusKm = PlanetRadiusKm();
    const FQuat Body = Owner->GetActorQuat();

    // Cloud layer geometry, measured from the renderer's floor below datum.
    if (auto* C = Clouds())
    {
        const float Bottom = float(DatumToRendererKm() + S.CloudBaseKm), Height = S.CloudTopKm - S.CloudBaseKm;
        if (!FMath::IsNearlyEqual(C->LayerBottomAltitude, Bottom, 1.e-4f)) C->SetLayerBottomAltitude(Bottom);
        if (!FMath::IsNearlyEqual(C->LayerHeight, Height, 1.e-4f)) C->SetLayerHeight(Height);
    }

    UDirectionalLightComponent* Light = StarLight();
    FVector SunBody = FVector(.58,.72,-.38).GetSafeNormal();
    float Illuminance = 12.f;
    if (Light)
    {
        SunBody = Body.Inverse().RotateVector(-Light->GetDirection());
        Illuminance = Light->Intensity;
        const float ResolutionScale = FParse::Param(FCommandLine::Get(), TEXT("CloudShadowFull")) ? 1.f : CloudShadowMapResolutionScale;
        const float SampleScale = FParse::Param(FCommandLine::Get(), TEXT("CloudShadowFull")) ? 1.f : CloudShadowRaySampleScale;
        if (!FMath::IsNearlyEqual(Light->CloudShadowOnSurfaceStrength, S.CloudShadowStrength)
            || !FMath::IsNearlyEqual(Light->CloudShadowOnAtmosphereStrength, S.CloudShadowOnAtmosphere)
            || Light->CloudShadowMapResolutionScale != ResolutionScale || Light->CloudShadowRaySampleCountScale != SampleScale)
        {
            Light->CloudShadowOnSurfaceStrength = S.CloudShadowStrength;
            Light->CloudShadowOnAtmosphereStrength = S.CloudShadowOnAtmosphere;
            Light->CloudShadowMapResolutionScale = ResolutionScale;
            Light->CloudShadowRaySampleCountScale = SampleScale;
            Light->MarkRenderStateDirty();
        }
    }

    if (CloudMaterial)
    {
        const FVector Center = Owner->GetActorLocation();
        CloudMaterial->SetDoubleVectorParameterValue(TEXT("PlanetCenter"), FVector4(Center.X, Center.Y, Center.Z, 0.));
        CloudMaterial->SetVectorParameterValue(TEXT("Body"), FLinearColor(Body.X, Body.Y, Body.Z, Body.W));
        CloudMaterial->SetVectorParameterValue(TEXT("Layer"), FLinearColor(RadiusKm, S.CloudBaseKm, S.CloudTopKm, S.CloudBaseSoftnessKm));
        CloudMaterial->SetVectorParameterValue(TEXT("Cover"), FLinearColor(S.CloudCoverage, S.CloudExtinctionPerM, S.Cumuliform, S.EdgeErosion));
        // The material samples at P + Wind, so a pattern drifting by +D needs Wind = -D.
        CloudMaterial->SetVectorParameterValue(TEXT("Wind"), FLinearColor(-WindKm.X, -WindKm.Y, -WindKm.Z, EvolutionPhase));
        CloudMaterial->SetVectorParameterValue(TEXT("Scale"), FLinearColor(AtmosphereVisuals::WeatherScaleKm,
            AtmosphereVisuals::ShapeTileKm, AtmosphereVisuals::DetailTileKm,
            float(FMath::Clamp(AtmosphereVisuals::CVarCloudView.GetValueOnGameThread(), 0, 3))));
        CloudMaterial->SetVectorParameterValue(TEXT("Sun"), FLinearColor(SunBody.X, SunBody.Y, SunBody.Z, S.CloudAmbientFraction * Illuminance));
    }

    // Planet-wide aerosol: scale the authored Mie terms once per state change, never per position.
    if (auto* Atmosphere = Sky())
    {
        if (BaseMieScattering < 0.f)
        {
            BaseMieScattering = Atmosphere->MieScatteringScale;
            BaseMieAbsorption = Atmosphere->MieAbsorptionScale;
        }
        if (AppliedAerosolScale != S.AerosolExtinctionScale)
        {
            Atmosphere->SetMieScatteringScale(BaseMieScattering * S.AerosolExtinctionScale);
            Atmosphere->SetMieAbsorptionScale(BaseMieAbsorption * S.AerosolExtinctionScale);
            AppliedAerosolScale = S.AerosolExtinctionScale;
        }
    }

    // Regional low haze. Each site is a local fog volume whose local Z is the site's vertical.
    // Radial extinction sets the horizontal Beer-Lambert visibility and falls to zero at the
    // rim; the height term confines it to an exponential layer above the haze floor.
    EnsureHazeVolumes();
    for (int32 I = 0; I < HazeSites.Num(); ++I)
    {
        const FAtmosphereHazeSite& Site = HazeSites[I];
        ULocalFogVolumeComponent* Volume = HazeVolumes[I];
        const float Extinction = S.HazeExtinctionPerM * Site.Weight;
        Volume->SetVisibility(Extinction > 0.f);
        if (Extinction <= 0.f) continue;
        const FVector Dir = Site.Direction.GetSafeNormal();
        const FVector Floor = Dir * (SurveyTerrain::GroundRadius(Dir) + Site.FloorKm * 1.e5);
        const double Scale = Site.RadiusKm * 1.e5 / ULocalFogVolumeComponent::GetBaseVolumeSize();
        Volume->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromZ(Dir).ToQuat(), Floor, FVector(Scale)));
        Volume->SetRadialFogExtinction(Extinction);
        Volume->SetHeightFogExtinction(Extinction);
        Volume->SetHeightFogFalloff(FMath::Max(1.f, Site.RadiusKm / S.HazeScaleHeightKm));
        Volume->SetHeightFogOffset(0.f);
        Volume->SetFogPhaseG(.55f);
        Volume->SetFogAlbedo(S.HazeAlbedo);
    }
}

namespace
{
FAutoConsoleCommandWithWorldAndArgs GAtmospherePresetCommand(
    TEXT("Star.AtmospherePreset"),
    TEXT("Development only. Star.AtmospherePreset <Authored|Clear|Haze|Dust|Overcast> sets the visual atmosphere state."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        AtmosphereVisuals::EPreset Preset;
        if (!World || Args.Num() < 1 || !AtmosphereVisuals::ParsePreset(Args[0], Preset)) return;
        for (TActorIterator<ASurveyPlanet> Planet(World); Planet; ++Planet)
            if (auto* Visuals = Planet->FindComponentByClass<UAtmosphereVisualComponent>()) Visuals->ApplyPreset(Preset);
    }));
}
