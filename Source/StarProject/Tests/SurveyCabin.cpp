#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyVessel.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyCabinTest,"StarProject.Flight.PressurizedCabin",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveyCabinTest::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    auto* Pilot=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Survey pilot"),Pilot)) return false;
    UProceduralMeshComponent* Hull=nullptr;
    for(TActorIterator<AActor> It(World);It;++It)
        if((Hull=FindObjectFast<UProceduralMeshComponent>(*It,TEXT("SurveyVesselHull")))) break;
    if(!TestNotNull(TEXT("Flight hull"),Hull)) return false;
    const FVector HullSize=Hull->CalcBounds(FTransform::Identity).BoxExtent*2.;
    AddInfo(FString::Printf(TEXT("Hull envelope (cm) %s"),*HullSize.ToString()));
    TestTrue(TEXT("19 x 8.75 x 4.5 metre hull"),HullSize.Equals(FVector(1900,875,450),.05));
    TestTrue(TEXT("See-through cockpit laminate"),Hull->GetMaterial(2) && IsTranslucentBlendMode(Hull->GetMaterial(2)->GetBlendMode()));
    auto Input=[PC](FKey Key,bool Down){
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
    };
    auto After=[](float Time,TFunction<void()> Action){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Time));
    };
    Pilot->ResetDeveloperPosition();
    auto* Ship=Hull->GetOwner();
    auto* View=World->SpawnActor<ACameraActor>();
    auto Frame=[=](FVector Eye){
        const FTransform T=Ship->GetActorTransform();
        View->SetActorLocationAndRotation(T.TransformPosition(Eye),FRotationMatrix::MakeFromXZ(T.TransformVector(-Eye),Ship->GetActorUpVector()).Rotator());
        PC->SetViewTarget(View);
    };
    auto Capture=[](const TCHAR* File){FScreenshotRequest::RequestScreenshot(FString(File),false,false);};
    PC->GetHUD()->bShowHUD=false;
    Frame({1030,-980,640});
    After(1.f,[=]{Capture(TEXT("VesselAtHangar.png"));});
    After(.2f,[=]{PC->SetViewTarget(Pilot);Input(EKeys::E,true);});
    After(.25f,[=,this]{
        Input(EKeys::E,false);TestTrue(TEXT("Board from launch pad"),Pilot->IsFlying());
        Pilot->SetActorLocation(FVector(1,.45,.2).GetSafeNormal()*(SurveyTerrain::MeanRadius+24000000.));
    });
    After(.3f,[=]{Frame({1030,-980,640});});
    After(1.f,[=]{Capture(TEXT("VesselExterior.png"));});
    After(.25f,[=]{Frame({-1160,-990,600});});
    After(1.f,[=]{Capture(TEXT("VesselStern.png"));});
    After(.25f,[=]{PC->SetViewTarget(Pilot);Input(EKeys::X,true);});
    auto Held=MakeShared<FTransform>();
    After(.3f,[=,this]{
        Input(EKeys::X,false);*Held=Ship->GetActorTransform();
        TestTrue(TEXT("Standing in orbit"),Pilot->InCabin() && !Pilot->IsFlying());
        TestTrue(TEXT("Standing eye 175 cm above deck"),Held->InverseTransformPosition(Pilot->GetActorLocation()).Equals(SurveyVessel::AisleEye,.1));
        Input(EKeys::S,true);Input(EKeys::D,true);
    });
    After(1.1f,[=,this]{
        Input(EKeys::S,false);Input(EKeys::D,false);
        const FVector Eye=Held->InverseTransformPosition(Pilot->GetActorLocation());
        TestTrue(TEXT("Walk along and across deck"),Eye.X<300 && Eye.Y>60. && FMath::IsNearlyEqual(Eye.Z,79.,.1));
        TestTrue(TEXT("Ship holds position and attitude"),Held->Equals(Ship->GetActorTransform(),.001));
        Input(EKeys::E,true);
    });
    After(.2f,[=,this]{
        Input(EKeys::E,false);TestTrue(TEXT("Airborne hatch retains pilot"),Pilot->InCabin());
        Capture(TEXT("VesselCabin.png"));
        if(FParse::Param(FCommandLine::Get(),TEXT("VerifyCabinCheckpoint")))
        {
            const FVector Eye=Pilot->GetActorLocation();
            TestTrue(TEXT("Save airborne cabin"),Pilot->WriteCheckpoint());
            Pilot->ResetDeveloperPosition();
            TestTrue(TEXT("Restore airborne cabin"),Pilot->ContinueCheckpoint() && Pilot->InCabin());
            TestTrue(TEXT("Restored standing position"),Eye.Equals(Pilot->GetActorLocation(),.1));
        }
        Input(EKeys::W,true);Input(EKeys::A,true);
    });
    After(.42f,[=]{Input(EKeys::A,false);});
    After(1.3f,[=]{Input(EKeys::W,false);Input(EKeys::E,true);});
    After(.3f,[=,this]{
        Input(EKeys::E,false);TestTrue(TEXT("Return to flight station"),Pilot->IsFlying());
        TestTrue(TEXT("Seating preserves hovering hull"),Held->Equals(Ship->GetActorTransform(),.01));
        Capture(TEXT("VesselPilot.png"));Input(EKeys::SpaceBar,true);
    });
    After(.4f,[=,this]{
        Input(EKeys::SpaceBar,false);
        TestTrue(TEXT("Flight controls resume"),FVector::Dist(Held->GetLocation(),Pilot->ShipPosition())>10.);
        Pilot->ResetDeveloperPosition();Input(EKeys::X,true);
    });
    After(.2f,[=,this]{
        Input(EKeys::X,false);TestTrue(TEXT("Board front cabin at side hatch"),Pilot->InCabin());
        Input(EKeys::E,true);
    });
    After(.2f,[=,this]{
        Input(EKeys::E,false);TestTrue(TEXT("Exit at landed hatch"),!Pilot->InCabin() && !Pilot->IsFlying());
        PC->GetHUD()->bShowHUD=true;View->Destroy();
    });
    return true;
}
#endif
