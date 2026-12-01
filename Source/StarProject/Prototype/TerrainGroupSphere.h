#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerrainGroupSphere.generated.h"

class UProceduralMeshComponent;

// Opt-in terrain prototype. Place in a scratch level to inspect either demo planet.
UCLASS()
class ATerrainGroupSphere : public AActor
{
    GENERATED_BODY()

public:
    ATerrainGroupSphere();
    virtual void OnConstruction(const FTransform& Transform) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain prototype", meta=(ClampMin="0", ClampMax="1"))
    int32 PlanetIndex = 0;

    UFUNCTION(BlueprintCallable, CallInEditor, Category="Terrain prototype")
    void RebuildSurface();

    static constexpr int32 CellsPerFace = 48;

private:
    UPROPERTY()
    TArray<TObjectPtr<UProceduralMeshComponent>> Faces;
};
