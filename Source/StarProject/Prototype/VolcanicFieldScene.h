#pragma once

#include "../SurveyMode.h"
#include "../SurveyWorld.h"
#include "VolcanicFieldScene.generated.h"

class UHierarchicalInstancedStaticMeshComponent;

// Opt-in, origin-centred Meridian. Only this actor replaces a native terrain cell.
UCLASS()
class AVolcanicFieldScene : public ASurveyPlanet
{
    GENERATED_BODY()
public:
    AVolcanicFieldScene();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;

    UFUNCTION(BlueprintCallable, Category="Volcanic field")
    void SetGroupEnabled(bool bEnabled);

    UFUNCTION(BlueprintCallable, Category="Volcanic field")
    void UpdateFieldDetail(FVector Viewer);

    UFUNCTION(BlueprintPure, Category="Volcanic field")
    bool IsNearDetail() const { return bNearDetail; }

    // East and north are metres in the port's tangent plane. SitePosition always
    // evaluates the enabled fixture so paired captures keep identical transforms.
    UFUNCTION(BlueprintPure, Category="Volcanic field")
    static FVector SitePosition(double EastMeters, double NorthMeters, double HeightAboveSurfaceMeters);

    UFUNCTION(BlueprintPure, Category="Volcanic field")
    static double ReliefMeters(double EastMeters, double NorthMeters);

    static double VolcanicCoverage(FVector2D EastNorth);

    static double ProfileCrossing(FVector2D Center, FVector2D Bearing, double Fraction);
    static FVector2D WalkStartEN();
    static FVector2D WalkEndEN();
    UProceduralMeshComponent* MeshForDetail(bool bNear) const;
    // Standalone 36 km benchmark mesh. The playable actor keeps its existing near/far LODs.
    bool BuildStreamingOverview(UProceduralMeshComponent& Target) const;
    UProceduralMeshComponent* SurfaceMesh() const { return MeshForDetail(bNearDetail); }

private:
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> NearField;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> FarField;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> ParentTile;
    UPROPERTY() TArray<uint32> NativeIndices;
    UPROPERTY() int32 NativeCellIndex = INDEX_NONE;
    UPROPERTY() bool bGroupEnabled = true;
    UPROPERTY() bool bNearDetail = true;

    UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> RockBeds;
    void PopulateFieldRocks();
    void PrepareField();
    void SwitchSurface();
};

// Uses the stock flight/walk controls. Only initial placement and local saves
// differ from the normal player, so this scene is independent of a route profile.
UCLASS()
class AVolcanicFieldPilot : public ASurveyPawn
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    // Stage the pilot's physical viewing position on the isolated field.
    void StageView(const FVector& Eye, const FVector& Aim);
};

// Reproducible isolated scene: /Engine/Maps/Entry?game=/Script/StarProject.VolcanicFieldMode
UCLASS()
class AVolcanicFieldMode : public ASurveyMode
{
    GENERATED_BODY()
public:
    AVolcanicFieldMode();
    virtual void StartPlay() override;
};
