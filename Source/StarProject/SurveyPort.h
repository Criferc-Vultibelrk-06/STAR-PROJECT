#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyPort.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UStaticMeshComponent;

UCLASS()
class ASurveyPort : public AActor
{
    GENERATED_BODY()
public:
    ASurveyPort();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    static constexpr double AirportStation=74., CityStation=15000.;
    static constexpr int Spans=200;
    FVector PadPosition(int Index) const;
    static FVector RailPoint(int Index);
    FVector StationExit(bool City) const;
    FVector PassengerEye() const;
    int NearbyStation(const FVector& WorldPosition) const;
    bool RequestTrip(int Station);
    bool IsMoving() const { return Progress<1.; }
    bool CityBound() const { return bCityBound; }
private:
    void PositionCar();
    void BuildDistricts();
    UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> DistrictGeometry;

    UPROPERTY() TObjectPtr<USceneComponent> Car;
    bool bCityBound=false;
    double Progress=1.;
};
