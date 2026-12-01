#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AtmosphereVisuals.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class ULocalFogVolumeComponent;
class USkyAtmosphereComponent;
class UVolumetricCloudComponent;
class UDirectionalLightComponent;

// Rendering inputs for one planet's atmosphere. This is presentation state, not weather:
// nothing here is simulated, saved or fed back into the physical model. Each field is a
// value an authoritative weather provider can later supply; until then the deterministic
// presets below stand in. Units and ranges: Docs/AtmosphericVisualDevelopment.md.
USTRUCT(BlueprintType)
struct FAtmosphereVisualState
{
    GENERATED_BODY()
    // Fraction of the sky the cloud deck may occupy, 0-1.
    UPROPERTY(EditAnywhere, Category="Clouds", meta=(ClampMin="0", ClampMax="1")) float CloudCoverage = .5f;
    // Extinction coefficient at full cloud density, 1/m.
    UPROPERTY(EditAnywhere, Category="Clouds", meta=(ClampMin="0", ClampMax=".05")) float CloudExtinctionPerM = .0055f;
    // Layer base and top above the planet's reference sphere (datum), km.
    UPROPERTY(EditAnywhere, Category="Clouds", meta=(ClampMin="0", ClampMax="30")) float CloudBaseKm = 3.f;
    UPROPERTY(EditAnywhere, Category="Clouds", meta=(ClampMin="0.5", ClampMax="40")) float CloudTopKm = 7.f;
    // Height over which cloud bases fade in, km.
    UPROPERTY(EditAnywhere, Category="Clouds", meta=(ClampMin="0.05", ClampMax="5")) float CloudBaseSoftnessKm = .7f;
    // 0 sheets low in the layer, 1 heaped cells using the full depth.
    UPROPERTY(EditAnywhere, Category="Clouds", meta=(ClampMin="0", ClampMax="1")) float Cumuliform = .55f;
    // Strength of fine edge erosion, 0-1.
    UPROPERTY(EditAnywhere, Category="Clouds", meta=(ClampMin="0", ClampMax="1")) float EdgeErosion = .75f;
    // Wind at cloud height, m/s, local east and north at the reference point.
    UPROPERTY(EditAnywhere, Category="Motion") FVector2D CloudWindEastNorthMS = FVector2D::ZeroVector;
    // Rate at which regional cloud cells reorganise in place, phase units per hour.
    UPROPERTY(EditAnywhere, Category="Motion", meta=(ClampMin="0", ClampMax="10")) float EvolutionPerHour = .6f;
    // Multiplies the authored aerosol (Mie) extinction of the native sky atmosphere, planet wide.
    UPROPERTY(EditAnywhere, Category="Aerosol", meta=(ClampMin="0.1", ClampMax="8")) float AerosolExtinctionScale = 1.f;
    // Regional low haze: extinction near the ground in 1/m (0 disables), and its e-folding height in km.
    UPROPERTY(EditAnywhere, Category="Aerosol", meta=(ClampMin="0", ClampMax=".002")) float HazeExtinctionPerM = 0.f;
    UPROPERTY(EditAnywhere, Category="Aerosol", meta=(ClampMin="0.1", ClampMax="5")) float HazeScaleHeightKm = 1.f;
    // Single-scattering albedo of the haze particles (mineral dust absorbs blue).
    UPROPERTY(EditAnywhere, Category="Aerosol") FLinearColor HazeAlbedo = FLinearColor(.86f, .74f, .6f);
    // Darkening of sunlit ground under a fully opaque cloud column, 0-1.
    UPROPERTY(EditAnywhere, Category="Shadows", meta=(ClampMin="0", ClampMax="1")) float CloudShadowStrength = .62f;
    // Darkening of the sky's in-scattering in cloud shadow (light shafts), 0-1.
    UPROPERTY(EditAnywhere, Category="Shadows", meta=(ClampMin="0", ClampMax="1")) float CloudShadowOnAtmosphere = .35f;
    // Sky-ambient luminance on clouds as a fraction of the direct stellar illuminance (no SkyLight in the level).
    UPROPERTY(EditAnywhere, Category="Lighting", meta=(ClampMin="0", ClampMax=".5")) float CloudAmbientFraction = .018f;

    // Clamps every field to its documented range and orders base below top.
    FAtmosphereVisualState Sanitized() const;
};

// One region where low haze or dust collects, in the planet's body frame.
USTRUCT(BlueprintType)
struct FAtmosphereHazeSite
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="Haze") FVector Direction = FVector::XAxisVector; // unit, body frame
    UPROPERTY(EditAnywhere, Category="Haze", meta=(ClampMin="1")) float RadiusKm = 60.f;
    UPROPERTY(EditAnywhere, Category="Haze", meta=(ClampMin="0")) float Weight = 1.f; // multiplies HazeExtinctionPerM
    UPROPERTY(EditAnywhere, Category="Haze") float FloorKm = 0.f; // datum height of the haze floor
};

namespace AtmosphereVisuals
{
    // Deterministic development presets. They are rendering states only.
    enum class EPreset : uint8 { Authored, Clear, Haze, Dust, Overcast, Count };
    const TCHAR* PresetName(EPreset Preset);
    bool ParsePreset(const FString& Name, EPreset& Out);
    FAtmosphereVisualState MakePreset(EPreset Preset);
    // Displacement (km, body frame) of the cloud pattern after Seconds of constant wind
    // measured in the tangent frame at Up. Double precision: exact over long sessions.
    FVector3d WindDisplacementKm(const FVector3d& Up, const FVector2D& EastNorthMS, double Seconds);
}

// Drives the planet's cloud material, native aerosol scale, cloud shadows and regional haze
// from an FAtmosphereVisualState. Owned by ASurveyPlanet; reads the existing star for the
// light direction and the shared atmosphere model for planet size and mean wind.
UCLASS(ClassGroup=Rendering, meta=(BlueprintSpawnableComponent))
class UAtmosphereVisualComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UAtmosphereVisualComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    // The current target state. Set it directly (future weather provider) or through a preset.
    UPROPERTY(EditAnywhere, Category="Atmosphere") FAtmosphereVisualState State;
    // When set, cloud-height wind follows SurveyAtmosphere::Sample at the viewer's latitude.
    UPROPERTY(EditAnywhere, Category="Atmosphere") bool bWindFromAtmosphereModel = true;
    UPROPERTY(EditAnywhere, Category="Atmosphere") TArray<FAtmosphereHazeSite> HazeSites;
    // Rendering quality of the cloud shadow map on the star's light (resolution and ray samples).
    // The shadow map evaluates the full cloud material per texel and dominated the cost (Docs §8).
    UPROPERTY(EditAnywhere, Category="Atmosphere", meta=(ClampMin=".1", ClampMax="2")) float CloudShadowMapResolutionScale = .5f;
    UPROPERTY(EditAnywhere, Category="Atmosphere", meta=(ClampMin=".1", ClampMax="2")) float CloudShadowRaySampleScale = .5f;

    void ApplyPreset(AtmosphereVisuals::EPreset Preset);
    AtmosphereVisuals::EPreset GetPreset() const { return Preset; }
    // Pushes State to the renderer immediately (also done every tick).
    void Apply();

    UMaterialInstanceDynamic* GetCloudMaterial() const { return CloudMaterial; }
    const TArray<TObjectPtr<ULocalFogVolumeComponent>>& GetHazeVolumes() const { return HazeVolumes; }
    FVector3d GetWindDisplacementKm() const { return WindKm; }
    double GetCloudLayerBottomAboveDatumKm() const;
    float GetBaseMieScatteringScale() const { return BaseMieScattering; }

    // Advances the pattern clock by Seconds without waiting for frames (tests, captures).
    void Advance(double Seconds);

private:
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> OriginalCloudMaterial;
    UPROPERTY(Transient) TArray<TObjectPtr<ULocalFogVolumeComponent>> HazeVolumes;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> CloudTemplate;
    AtmosphereVisuals::EPreset Preset = AtmosphereVisuals::EPreset::Authored;
    FVector3d WindKm = FVector3d::ZeroVector;
    double EvolutionPhase = 0.;
    float BaseMieScattering = -1.f, BaseMieAbsorption = -1.f;
    float AppliedAerosolScale = -1.f;

    UVolumetricCloudComponent* Clouds() const;
    USkyAtmosphereComponent* Sky() const;
    UDirectionalLightComponent* StarLight() const;
    double PlanetRadiusKm() const;
    double DatumToRendererKm() const;
    void EnsureHazeVolumes();
};
