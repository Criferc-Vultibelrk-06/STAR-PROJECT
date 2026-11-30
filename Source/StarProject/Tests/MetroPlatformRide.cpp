#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "InputKeyEventArgs.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMetroPlatformRide,"StarProject.Settlement.MetroPlatformRide",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FMetroPlatformRide::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    auto* Port=*TActorIterator<ASurveyPort>(World);
    auto* PC=World->GetFirstPlayerController();
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    auto* Camera=Pawn->FindComponentByClass<UCameraComponent>();
    const FVector Original=Pawn->GetActorLocation();
    auto After=[](float Sec,TFunction<void()> Fn){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Sec));
    };
    auto Key=[PC](bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::T,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
    for(int Line=0;Line<5;++Line){
        const FName Net(*FString::Printf(TEXT("Metro%d"),Line));
        const int A=Port->Stops().IndexOfByPredicate([&](const auto& S){return S.Network==Net;});
        const int B=Port->Stops().IndexOfByPredicate([&](const auto& S){return S.Network==Net && S.Label!=TEXT("Civic Central");});
        if(A<0 || B<0)return false;
        const int Board=Port->MetroAt(A)?B:A,Other=Board==A?B:A;
        After(.08f,[=]{Pawn->SetActorLocation(Port->StopEye(Board));Key(true);});
        After(.12f,[=,this]{
            Key(false);
            TestTrue(TEXT("Waiting board identifies inbound service"),Pawn->TransitHint().Contains(TEXT("Approaching")));
            TestTrue(TEXT("T calls an empty train while the passenger waits"),Port->MetroMoving(Board) &&
                FVector::Dist(Pawn->GetActorLocation(),Port->StopEye(Board))<100.);
            Port->AdvanceMetroServices(180.);
        });
        After(.12f,[=,this]{TestTrue(TEXT("Train docks at caller platform"),Port->MetroAt(Board) && Pawn->TransitHint().Contains(TEXT("[T] Board")));Key(true);});
        auto View=MakeShared<FQuat>();
        auto Pitch=MakeShared<double>();
        After(.18f,[=,this]{
            Key(false);
            TestTrue(TEXT("T boards the train"),Port->MetroMoving(Other) &&
                FVector::Dist(Pawn->GetActorLocation(),Port->MetroPassengerEye(Other))<12.);
            TestTrue(TEXT("Onboard next stop matches route"),Pawn->TransitHint().Contains(TEXT("Next: ")+Port->Stops()[Other].Label));
            *View=Pawn->GetActorQuat();*Pitch=Camera->GetRelativeRotation().Pitch;
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX,IE_Axis,420.f,1));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseY,IE_Axis,*Pitch>0?-350.f:350.f,1));
        });
        After(.16f,[=,this]{
            TestTrue(TEXT("Passenger can turn horizontally in transit"),View->AngularDistance(Pawn->GetActorQuat())>.01);
            TestTrue(TEXT("Passenger can look vertically in transit"),FMath::Abs(Camera->GetRelativeRotation().Pitch-*Pitch)>.5);
            TestTrue(TEXT("Passenger follows the moving cabin while looking"),FVector::Dist(Pawn->GetActorLocation(),Port->MetroPassengerEye(Other))<12.);
            Port->AdvanceMetroServices(180.);
        });
        After(.14f,[=,this]{TestTrue(TEXT("Passenger exits onto opposite platform"),Port->MetroAt(Other) &&
            FVector::Dist(Pawn->GetActorLocation(),Port->StopEye(Other))<100.);});
    }
    After(.1f,[=]{Pawn->SetActorLocation(Original);});
    return true;
}
#endif
