#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyWorld.generated.h"

class UProceduralMeshComponent;
class UDirectionalLightComponent;
class UStaticMeshComponent;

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
    const TArray<TObjectPtr<UProceduralMeshComponent>>& GetTiles() const { return Tiles; }
private:
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Tiles;
    UPROPERTY() TObjectPtr<UMaterialInterface> Rock;
    void BuildTerrain();
};

UCLASS()
class ASurveyStar : public AActor
{
    GENERATED_BODY()
public:
    ASurveyStar();
    virtual void OnConstruction(const FTransform& Transform) override;
    UPROPERTY(VisibleAnywhere, Category="Star") TObjectPtr<UStaticMeshComponent> Photosphere;
    UPROPERTY(VisibleAnywhere, Category="Star") TObjectPtr<UDirectionalLightComponent> Sunlight;
    UPROPERTY(EditAnywhere, Category="Star", meta=(ClampMin="1", Units="cm")) double Radius = 126000000.;
    UPROPERTY(EditAnywhere, Category="Star", meta=(ClampMin="0", Units="lux")) float Illuminance = 12.f;
    static FVector InitialPosition();
};
