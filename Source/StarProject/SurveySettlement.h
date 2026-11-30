#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveySettlement.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UTextRenderComponent;

// A street-level service building at Civic Commons or a satellite extraction yard.
UCLASS()
class ASurveySettlement : public AActor
{
    GENERATED_BODY()
public:
    ASurveySettlement();
    static void InstallSites(UWorld* World, const class ASurveyPort& Port);
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    FVector ServicePoint() const;
    bool IsQuarry() const { return bQuarry; }
    void SwitchLockerValve();
    double LockerPressure() const;
    bool IsVenting() const { return bVenting; }

private:
    double InitialPressurePa = 75000.;
    double ReservoirPa = 75000.;
    double ValveChangedAt = 0.;
    bool bVenting = false;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Specimen;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> GaugeNeedle;
    FTimerHandle GaugeTimer;
    void UpdateGauge();
    UPROPERTY(EditAnywhere, Category="Settlement") bool bQuarry = false;
    UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> SiteMeshes;
    UPROPERTY() TObjectPtr<UTextRenderComponent> Fascia;
    double Grade(double EastMetres, double NorthMetres) const;
    FVector StandingPoint(double EastMetres, double NorthMetres, double HeightMetres) const;
};
