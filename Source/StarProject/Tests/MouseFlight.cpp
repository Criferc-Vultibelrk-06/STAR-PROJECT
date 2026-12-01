#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

namespace
{
class FMouseFlightLeg : public IAutomationLatentCommand
{
public:
    FMouseFlightLeg(APlayerController* InController,FVector2D Rate,double Seconds)
        : Controller(InController), CountsPerSecond(Rate), Remaining(Seconds) {}

    bool Update() override
    {
        const float Dt=Controller->GetWorld()->GetDeltaSeconds();
        for(const auto& Axis : {TPair<FKey,double>(EKeys::MouseX,CountsPerSecond.X),
                                TPair<FKey,double>(EKeys::MouseY,CountsPerSecond.Y)})
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Axis.Key,IE_Axis,Axis.Value*Dt,1));
        Remaining-=Dt;
        return Remaining<=0.;
    }
private:
    APlayerController* Controller;
    FVector2D CountsPerSecond;
    double Remaining;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyMouseFlight,"StarProject.Flight.MouseAttitude",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveyMouseFlight::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* PC=World ? World->GetFirstPlayerController() : nullptr;
    auto* Pilot=PC ? Cast<ASurveyPawn>(PC->GetPawn()) : nullptr;
    if(!TestNotNull(TEXT("Survey pilot"),Pilot)) return false;
    AActor* Ship=nullptr;
    for(TActorIterator<AActor> It(World);It;++It)
        if(FindObjectFast<UProceduralMeshComponent>(*It,TEXT("SurveyVesselHull"))){Ship=*It;break;}
    if(!TestNotNull(TEXT("Active vessel"),Ship)) return false;
    auto Key=[PC](FKey K,bool Pressed){
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Pressed?IE_Pressed:IE_Released,Pressed?1.f:0.f));
    };
    auto After=[](float Delay,TFunction<void()> F){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(F),Delay));
    };
    auto Fly=[PC](double X,double Y,double Seconds){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FMouseFlightLeg>(PC,FVector2D(X,Y),Seconds));
    };
    auto Attitude=[Ship]{
        const FVector Up=Ship->GetActorLocation().GetSafeNormal();
        const FQuat Level=FRotationMatrix::MakeFromZX(Up,Ship->GetActorForwardVector()).ToQuat();
        return (Level.Inverse()*Ship->GetActorQuat()).Rotator();
    };
    auto Check=[=,this](bool LeftUp){
        const FRotator A=Attitude();
        AddInfo(FString::Printf(TEXT("Measured hull pitch %.2f and roll %.2f degrees"),A.Pitch,A.Roll));
        TestTrue(TEXT("Mouse Y pitches the nose in the requested direction"),LeftUp ? A.Pitch>4. : A.Pitch< -4.);
        TestTrue(TEXT("Turn lowers the inside wing"),LeftUp ? A.Roll< -2. : A.Roll>2.);
        TestTrue(TEXT("Bank is gentle"),FMath::Abs(A.Roll)<=12.01);
        TestTrue(TEXT("Pilot sees actual hull attitude"),Pilot->FindComponentByClass<UCameraComponent>()->GetComponentQuat().Equals(Ship->GetActorQuat(),.001));
    };
    Pilot->ResetDeveloperPosition();
    Key(EKeys::E,true);
    After(.15f,[=]{Key(EKeys::E,false);Pilot->SetActorLocation(Pilot->ShipPosition()*1.1);});
    Fly(-600,600,.9);
    After(.01f,[=]{Check(true);FScreenshotRequest::RequestScreenshot(TEXT("MouseFlightBank.png"),false,false);});
    auto Course=MakeShared<FVector>();
    auto AimPitch=MakeShared<double>();
    After(.12f,[=]{*AimPitch=Attitude().Pitch;*Course=FVector::VectorPlaneProject(Ship->GetActorForwardVector(),Ship->GetActorLocation().GetSafeNormal()).GetSafeNormal();});
    After(1.6f,[=,this]{
        const FRotator A=Attitude();
        TestTrue(TEXT("Neutral mouse holds nose-up aim and levels bank"),FMath::IsNearlyEqual(A.Pitch,*AimPitch,.05) && FMath::Abs(A.Roll)<.2);
        TestTrue(TEXT("Leveling retains the new heading"),FVector::DotProduct(*Course,FVector::VectorPlaneProject(Ship->GetActorForwardVector(),Ship->GetActorLocation().GetSafeNormal()).GetSafeNormal())>.999);
    });
    Fly(600,-600,1.8);
    After(.01f,[=]{Check(false);});
    After(.12f,[=]{*AimPitch=Attitude().Pitch;});
    After(1.6f,[=,this]{
        TestTrue(TEXT("Neutral mouse holds nose-down aim"),FMath::IsNearlyEqual(Attitude().Pitch,*AimPitch,.05));
    });
    Fly(600,0,.6);
    After(.01f,[=,this]{
        TestTrue(TEXT("Horizontal aim preserves pitch"),FMath::IsNearlyEqual(Attitude().Pitch,*AimPitch,.05));
        Key(EKeys::X,true);
    });
    auto Held=MakeShared<FQuat>();
    After(.18f,[=,this]{Key(EKeys::X,false);*Held=Ship->GetActorQuat();TestTrue(TEXT("Leave seat while banked"),Pilot->InCabin());});
    After(.4f,[=,this]{TestTrue(TEXT("Uncrewed hover holds attitude"),Held->Equals(Ship->GetActorQuat(),.001));Key(EKeys::E,true);});
    After(.2f,[=]{Key(EKeys::E,false);});
    After(1.5f,[=,this]{
        TestTrue(TEXT("Reseating preserves aim and levels bank"),Pilot->IsFlying() && FMath::IsNearlyEqual(Attitude().Pitch,*AimPitch,.05) && FMath::Abs(Attitude().Roll)<.2);
        Pilot->ResetDeveloperPosition();
    });
    return true;
}
#endif
