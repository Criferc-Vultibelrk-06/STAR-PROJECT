#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VolcanicMaterialPreview.generated.h"

class UMaterialInterface;
class UProceduralMeshComponent;

// Material preview only, not terrain. A flat, real-scale rectangular mesa whose scarp follows the
// cliff, bench, talus and apron section of the PR #6 tableland art pass (matched mesa, site 0).
// Mesh lines are placed on the section's breakpoints so cliffs are exact, and vertex colour carries
// the terrain material weights the volcanic surface material reads: R exposed rock, G surface
// cover, B ejecta.
UCLASS()
class AVolcanicMaterialPreview : public AActor
{
    GENERATED_BODY()

public:
    AVolcanicMaterialPreview();
    virtual void OnConstruction(const FTransform& Transform) override;

    // 0 Meridian, 1 Cinder.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volcanic material preview", meta=(ClampMin="0", ClampMax="1"))
    int32 Body = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volcanic material preview")
    TObjectPtr<UMaterialInterface> Material;

    UFUNCTION(BlueprintCallable, CallInEditor, Category="Volcanic material preview")
    void Rebuild();

    // Section measurements for placing cameras, in metres from the crown rim.
    UFUNCTION(BlueprintPure, Category="Volcanic material preview")
    double ReliefMeters() const;
    UFUNCTION(BlueprintPure, Category="Volcanic material preview")
    double CliffFootMeters() const;
    // Height above the plain at a point, in centimetres (actor space).
    UFUNCTION(BlueprintPure, Category="Volcanic material preview")
    double SurfaceHeight(double X, double Y) const;

    // Crown half-sizes, metres.
    static constexpr double HalfLength = 800., HalfWidth = 400.;

private:
    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> Surface;
};
