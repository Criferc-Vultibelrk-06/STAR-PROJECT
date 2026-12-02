#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyPort.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMaterialPass, "StarProject.Visual.MaterialPass",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FMaterialPass::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();
    TActorIterator<ASurveyPort> Ports(W);
    if(!Ports) return false;
    auto* PC=W->GetFirstPlayerController();
    auto* Cam=W->SpawnActor<ACameraActor>();
    auto* Original=PC->GetViewTarget(); const bool Hud=PC->GetHUD()->bShowHUD;
    PC->GetHUD()->bShowHUD=false; PC->SetViewTarget(Cam);
    auto After=[](float Sec,TFunction<void()> Fn){FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Sec));};
    const FTransform Basis=Ports->GetActorTransform();
    for(int Site=0;Site<2;++Site) for(int Frame=0;Frame<5;++Frame)
    {
        const FVector Offset=Site==0?FVector(13300.+Frame*.14,-2450,470):FVector(800.+Frame*.015,-480.,0);
        FVector Eye=Basis.TransformPosition(Offset*100.);
        if(Site==1) Eye=Eye.GetSafeNormal()*(SurveyTerrain::GroundRadius(Eye)+310.);
        const FVector Aim=Site==0?Basis.TransformPosition(FVector(15100,200,110)*100.)-Eye:FVector(-.43,.94,.18);
        After(.12f,[=]{Cam->SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromXZ(Aim,FVector::XAxisVector).Rotator());});
        After(.4f,[=]{FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Material_%d_%d.png"),Site,Frame),false,false);});
    }
    After(.2f,[=]{PC->SetViewTarget(Original);PC->GetHUD()->bShowHUD=Hud;Cam->Destroy();});
    return true;
}
#endif
