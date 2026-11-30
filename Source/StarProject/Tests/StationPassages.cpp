#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"

#include "WalkThroughHall.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationPassages,"StarProject.Settlement.StationPassages",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FStationPassages::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    auto* Port=*TActorIterator<ASurveyPort>(World);
    auto* PC=World->GetFirstPlayerController();
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    auto* Camera=World->SpawnActor<ACameraActor>();
    const auto Basis=Port->GetActorTransform();
    const auto Initial=Pawn->GetActorLocation();
    auto* View=PC->GetViewTarget();
    const bool HUD=PC->GetHUD()->bShowHUD;
    auto After=[](float Sec,TFunction<void()> Fn){FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Sec));};
    for(bool City:{false,true}){
        FVector Rail=Port->RailPoint(City?Port->Spans:0);
        auto Local=[=](double E,double N,double H){
            return Basis.TransformPosition((Rail+FVector(E,N,H-.30))*100.);
        };
        const double End=City?72.:93.;
        for(double E:{-2.4,0.,2.4}){
            FHitResult H;
            const FQuat Rot=Basis.GetRotation();
            const bool Obstruction=
                World->SweepSingleByChannel(H,Local(E,5.2,1.05),Local(E,End+1.,1.05),Rot,ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(34,94));
            if(Obstruction)AddError(FString::Printf(TEXT("Blocked %s passage E=%.1f at %s / %s"),City?TEXT("city"):TEXT("airport"),E,*Basis.InverseTransformPosition(H.Location).ToString(),*GetNameSafe(H.GetComponent())));
            for(double N=5.2;N<End;N+=.75){
                const FVector Deck=Local(E,N,0);
                if(Deck.Size()<SurveyTerrain::GroundRadius(Deck)+4.){
                    AddError(FString::Printf(TEXT("Surface protrudes through floor at %.1f %.1f"),E,N));break;
                }
                if(!World->LineTraceSingleByChannel(H,Local(E,N,.16),Local(E,N,-.2),ECC_GameTraceChannel1) ||
                    H.GetComponent()->GetFName()!=FName(TEXT("Terrazzo"))){
                    AddError(FString::Printf(TEXT("Walkable floor gap at %s %.2f %.2f"),City?TEXT("city"):TEXT("airport"),E,N));
                    break;
                }
            }
        }
        FHitResult Roof,Side;
        TestTrue(TEXT("Passenger platform has protective canopy"),World->LineTraceSingleByChannel(Roof,Local(1,5.2,2.),Local(1,5.2,9.),ECC_GameTraceChannel1));
        TestFalse(TEXT("Platform is open toward the track"),World->LineTraceSingleByChannel(Side,Local(1,5.2,2.15),Local(1,-3.6,2.15),ECC_GameTraceChannel1));
        auto Frame=[=](FVector Eye,FVector Aim){
            Camera->SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromXZ(Aim-Eye,Basis.GetUnitAxis(EAxis::Z)).Rotator());
            PC->SetViewTarget(Camera);PC->GetHUD()->bShowHUD=false;
        };
        After(.15f,[=]{Frame(Local(-19,4.,1.72),Local(2,12.,3.5));});
        After(.8f,[=]{FScreenshotRequest::RequestScreenshot(City?TEXT("CivicPlatform.png"):TEXT("TerminalPlatform.png"),false,false);});
        After(.15f,[=]{Frame(Local(-1,End-4.,1.7),Local(0,13.,4.2));});
        After(.8f,[=]{FScreenshotRequest::RequestScreenshot(City?TEXT("CivicLobby.png"):TEXT("TerminalLobby.png"),false,false);});
        After(.15f,[=]{Frame(Local(-59,-39,28),Local(0,30,5));});
        After(.8f,[=]{FScreenshotRequest::RequestScreenshot(City?TEXT("CivicConnection.png"):TEXT("TerminalConnection.png"),false,false);});
        After(.12f,[=]{PC->SetViewTarget(View);Pawn->SetActorLocation(Port->StationExit(City));});
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkThroughHall>(Pawn,Local(0,End+2.,1.75),Basis.GetUnitAxis(EAxis::Y),this));
    }
    After(.2f,[=]{Pawn->SetActorLocation(Initial);PC->SetViewTarget(View);PC->GetHUD()->bShowHUD=HUD;Camera->Destroy();});
    return true;
}
#endif
