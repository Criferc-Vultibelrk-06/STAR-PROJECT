#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyWorld.generated.h"

class UProceduralMeshComponent;
class UDirectionalLightComponent;
class USkyAtmosphereComponent;
class UVolumetricCloudComponent;
class UStaticMeshComponent;
class UAtmosphereVisualComponent;

// Fixed fine boundaries on both LODs keep neighbouring tiles watertight.
UCLASS()
class ASurveyPlanet : public AActor
{
    GENERATED_BODY()
public:
    ASurveyPlanet();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    void SelectDetail(const FVector& Viewer);
    int32 FineCount() const;
    UPROPERTY(VisibleAnywhere, Category="Atmosphere") TObjectPtr<USkyAtmosphereComponent> Atmosphere;
    UPROPERTY(VisibleAnywhere, Category="Atmosphere") TObjectPtr<UVolumetricCloudComponent> Clouds;
    // Cloud material, aerosol, cloud-shadow and regional haze presentation (AtmosphereVisuals.h).
    UPROPERTY(VisibleAnywhere, Category="Atmosphere") TObjectPtr<UAtmosphereVisualComponent> Visuals;
    // Vertical extinction optical depth of suspended dust at the reference surface.
    UPROPERTY(EditAnywhere, Category="Atmosphere", meta=(ClampMin="0", UIMax="1"))
    float DustOpticalDepth = .075f;
    const TArray<TObjectPtr<UProceduralMeshComponent>>& GetTiles() const { return Tiles; }
private:
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Tiles;
    UPROPERTY() TObjectPtr<UMaterialInterface> Rock;
    void BuildTerrain();
    void ConfigureAtmosphere();
};

UCLASS()
class ASurveyStar : public AActor
{
    GENERATED_BODY()
public:
    ASurveyStar();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    UPROPERTY(VisibleAnywhere, Category="Star") TObjectPtr<UStaticMeshComponent> Photosphere;
    UPROPERTY(VisibleAnywhere, Category="Star") TObjectPtr<UDirectionalLightComponent> Sunlight;
    UPROPERTY(EditAnywhere, Category="Star", meta=(ClampMin="1", Units="cm")) double Radius = 126000000.;
    UPROPERTY(EditAnywhere, Category="Star", meta=(ClampMin="0", Units="lux")) float Illuminance = 12.f;
    static FVector InitialPosition();
private:
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> DistantStars;
    UPROPERTY() TObjectPtr<UMaterialInterface> LegacySkyMaterial;
};
