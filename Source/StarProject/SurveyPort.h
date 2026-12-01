#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyPort.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

USTRUCT()
struct FInteriorStop
{
    GENERATED_BODY()
    UPROPERTY() FString Label;
    UPROPERTY() FName Network;
    UPROPERTY() FVector Local=FVector::ZeroVector; // floor, metres in the port frame
};
UCLASS()
class ASurveyPort : public AActor
{
    GENERATED_BODY()
public:
    ASurveyPort();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    static constexpr double AirportStation=42., CityStation=15000.;
    static constexpr double HubRoof=820.,SpireHeight=64.,PodiumRise=90.;
    static constexpr int Spans=200;
    static constexpr int HangarCount=12;
    FVector LegacyPadPosition(int Index) const;
    FVector PadPosition(int Index) const;
    static FVector RailPoint(int Index);
    FVector StationExit(bool City) const;
    const TArray<FInteriorStop>& Stops() const{return InteriorStops;}
    int NearbyInteriorStop(FVector World) const;
    int ClosestTerminal(FVector World,double& Metres) const;
    FVector StopEye(int Index) const;
    TArray<FVector> PromenadeRoute() const;
    FVector TradeHallLocal() const;
    FTransform ExchangeFrame() const;
    int CivicStreetStop() const {
        return InteriorStops.IndexOfByPredicate([](const FInteriorStop& Stop){
            return Stop.Network == TEXT("HubLift") && Stop.Label == TEXT("Civic street entrance");
        });
    }
    TArray<FVector> MetroPath(int From,int To) const;
    int RequestMetro(int Stop);
    static const TCHAR* LineTitle(int Index);
    static FString StopTitle(const FInteriorStop& Stop);
    FString MetroBoard(int Stop,bool Passenger=false) const;
    bool MetroAt(int Stop) const;
    bool MetroMoving(int Stop) const;
    FVector MetroPassengerEye(int Stop) const;
    void AdvanceMetroServices(double Dt);
    double NetHousingArea() const{return HousingArea;}
    FVector PassengerEye() const;
    int NearbyStation(const FVector& WorldPosition) const;
    bool RequestTrip(int Station);
    bool IsMoving() const { return Progress<1.; }
    bool CityBound() const { return bCityBound; }
private:
    struct FMetroService {
        int Origin=INDEX_NONE,Destination=INDEX_NONE;
        double Elapsed=0.,Duration=0.,Length=0.;
        TArray<FVector> Path;
        USceneComponent* Vehicle=nullptr;
    };
    TMap<FName,FMetroService> Services;
    void CreateMetroServices();
    void PositionMetro(FMetroService& Line,double Distance);
    void PositionCar();
    void BuildDistricts();
    void BuildInteriors();
    static bool InteriorParcel(double East,double North);
    static double MetroRoofLimit(double East,double North);
    void LabelInteriorStops();
    void RefreshPlatformBoards();
    struct FBoardFace {int Stop;UTextRenderComponent* Text;};
    TArray<FBoardFace> PlatformBoards;
    double BoardClock=0.;
    UPROPERTY() TArray<FInteriorStop> InteriorStops;
    UPROPERTY() double HousingArea=0.;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Glazing;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> GlazedFloor;

    UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> DistrictGeometry;

    UPROPERTY() TObjectPtr<USceneComponent> Car;
    bool bCityBound=false;
    double Progress=1.;
};
