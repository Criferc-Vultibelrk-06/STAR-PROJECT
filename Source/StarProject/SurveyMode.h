#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "SurveyJournal.h"
#include "SurveyRoute.h"
#include "SurveyMode.generated.h"

class UCameraComponent;
class ASurveyPort;
class ASurveySettlement;
namespace QuarryRouteTest { class FWalkRoute; }

UCLASS()
class ASurveyPawn : public APawn
{
    GENERATED_BODY()
public:
    ASurveyPawn();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    int Destination=0; // pad 01, city, remaining pads, then journal entries
    TArray<FSurveyMark> Marks;
    FVector TargetPosition() const;
    FString TargetLabel(int Index) const;
    bool PadGuidance(int& Pad,double& Lateral) const;
    double VerticalSpeed=0.;
    bool Scan();
    bool MarkPosition(FString Name,const FVector& Position,const FString& Source);
    bool EnterCoordinates(const FString& Name,const FString& Lat,const FString& Lon);
    bool RenameSelected(const FString& Name);
    bool WriteCheckpoint();
    bool ContinueCheckpoint(bool Previous=false);
    void OpenDeveloperMenu();
    void ResetDeveloperPosition();
    void TeleportDeveloper(FVector Eye);
    void CancelTransit();
    bool SaveAndQuit();
    void OpenNavigation();
    void CloseNavigation();
    FString Notice;
    double NoticeUntil=0.;
    bool IsFlying() const { return bFlying; }
    bool IsOnExpress() const { return bRiding; }
    bool StartInteriorTrip(int Index);
    void OpenTransitPanel(int Origin);
    void AdvanceInteriorTrip(float Dt);
    FString TransitHint() const;
    bool UseSurveyDesk();
    double Altitude() const;
    double SurfaceClearance() const;
    FVector ShipPosition() const { return Ship->GetActorLocation(); }

    // --- Field route (SurveyRoute.cpp) ---------------------------------------
    // Landing guidance for the authored site that holds the selected waypoint.
    // Reads the current destination; never changes it or the journal.
    bool SiteApproach(FSurveySiteApproach& Out) const;
    // Current leg of a selected Exchange dispatch; false when no dispatch is selected.
    bool RouteLeg(FSurveyRouteLeg& Out) const;
    // HUD target: the route leg while one is active, otherwise the journal destination.
    FVector GuidanceTarget(FString* Label = nullptr) const;
    friend class FExchangeToQuarryRoute;
    friend class FDispatchRouteLegs;
    friend class FRouteWayfinding;
    friend class QuarryRouteTest::FWalkRoute; // turns the view like mouse-look
    // --- end field route -----------------------------------------------------
private:
    friend class ASurveyHUD;
    friend class FDeveloperMenuActions;
    friend class FVolcanicFieldTraversal;
    friend class FVolcanicPilotCapture;
    friend class AVolcanicFieldPilot;
    void Report(const FString& Text);
    FString Profile;
    int64 SaveGeneration=0;
    double NextSave=0.;
    bool bFirstTick=true;
    bool bCheckpointEnabled=true;
    TSharedPtr<class SWidget> NavigationPanel;
    int TravelTarget=INDEX_NONE;

    double TravelTime=0.;

    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<AActor> Ship;
    FVector Heading = FVector::YAxisVector;
    double Pitch = 0;
    double JumpSpeed = 0;
    bool bFlying = false;
    bool bRiding = false;
    UPROPERTY() TObjectPtr<ASurveyPort> Port;
    UPROPERTY() TObjectPtr<ASurveySettlement> Exchange;
    UPROPERTY() TObjectPtr<ASurveySettlement> Quarry;
    ASurveySettlement* NearbyDesk() const;
};

UCLASS()
class ASurveyHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
    void DrawAtmosphereInstruments(const ASurveyPawn& Pilot);
    void DrawSiteApproach(const ASurveyPawn& Pilot, const FSurveySiteApproach& Site); // SurveyRoute.cpp
};

UCLASS()
class ASurveyMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ASurveyMode();
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
    virtual void StartPlay() override;
};
