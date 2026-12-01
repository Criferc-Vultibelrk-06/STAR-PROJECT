#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "SurveyJournal.generated.h"

USTRUCT()
struct FSurveyFix
{
    GENERATED_BODY()
    UPROPERTY() FVector Direction=FVector::XAxisVector;
    UPROPERTY() double Height=0.; // cm above the current terrain mesh
    FVector Resolve() const;
    static FSurveyFix At(const FVector& Position);
    bool Valid() const;
};
USTRUCT()
struct FSurveyMark
{
    GENERATED_BODY()
    UPROPERTY() FString Name;
    UPROPERTY() FSurveyFix Fix;
    UPROPERTY() FString Source;
};
UCLASS()
class USurveyJournal : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() int32 Version=1;
    UPROPERTY() FString Planet=TEXT("Survey-01");
    UPROPERTY() int64 Generation=0;
    UPROPERTY() FSurveyFix Pilot;
    UPROPERTY() FSurveyFix Vessel;
    UPROPERTY() FVector Forward=FVector::YAxisVector;
    UPROPERTY() FVector ShipForward=FVector::YAxisVector;
    UPROPERTY() double Pitch=0.;
    UPROPERTY() FRotator VesselTilt=FRotator::ZeroRotator;
    UPROPERTY() bool Flying=false;
    UPROPERTY() bool InCabin=false;
    UPROPERTY() FVector CabinEye=FVector::ZeroVector;
    UPROPERTY() double CabinYaw=0.;
    UPROPERTY() bool PilotLanded=true;
    UPROPERTY() bool VesselLanded=true;
    UPROPERTY() TArray<FSurveyMark> Marks;
    UPROPERTY() int32 Destination=0;
    bool Valid() const;
};
