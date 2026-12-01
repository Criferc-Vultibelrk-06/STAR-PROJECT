#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyRoute.h"
#include "SurveySettlement.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UInstancedStaticMeshComponent;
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
    // Field sites carry a level landing apron beside the core yard.
    bool HasLandingDeck() const { return bQuarry; }
    FSurveyLandingDeck LandingDeck() const;
    // True only when every landing leg of the hull rests on this site's apron.
    bool SupportsShip(const FTransform& Hull, double Tolerance = SurveyHull::ContactTolerance) const;
    const class UStaticMeshComponent* ApronSurface() const { return Apron; }
    // Street wayfinding (Exchange only): eye-height points from the Civic street exit,
    // past the pylon and along the floor guide marks, to the counter aisle.
    TArray<FVector> StreetGuide() const;
    FVector StreetPylon() const;
    // Apron steps (quarry only): eye-height points at the top and the foot of the flight.
    bool ApronStairs(FVector& Head, FVector& Foot) const;

private:
    // Site metres: where the Civic street lift's bridge meets the street. Set at spawn.
    UPROPERTY() FVector StreetExit = FVector::ZeroVector;
    UPROPERTY() TObjectPtr<UTextRenderComponent> WayfindingFront;
    UPROPERTY() TObjectPtr<UTextRenderComponent> WayfindingBack;
    UPROPERTY() TObjectPtr<UTextRenderComponent> ApronNumber;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ApronSteps;
    UPROPERTY() TObjectPtr<class USpotLightComponent> AisleLight;
    FVector StairHeadLocal = FVector::ZeroVector, StairFootLocal = FVector::ZeroVector; // deck metres
    void BuildStreetWayfinding(TArray<FTransform>* Parts);
    UPROPERTY() TObjectPtr<USceneComponent> ApronFrame;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Apron;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ApronMarkings;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ApronLights;
    void BuildApron();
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
