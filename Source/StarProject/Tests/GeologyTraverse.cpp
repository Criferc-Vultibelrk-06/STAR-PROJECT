#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyGeology.h"
#include "../SurveyMode.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeologyTraverse,"StarProject.Geology.FieldTraverse",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGeologyTraverse::RunTest(const FString& Parameters)
{
    UWorld* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if(!TestNotNull(TEXT("Survey world"),World)) return false;
    TActorIterator<ASurveyGeology> Geology(World);
    if(!Geology) {AddError(TEXT("No authored geology layer"));return false;}
    const auto& Beds=Geology->GetBeds();
    if(!TestEqual(TEXT("Six distinct rock meshes"),Beds.Num(),6)) return false;
    int Octants=0, Total=0;
    for(const auto& Bed:Beds)
    {
        const int Count=Bed->GetInstanceCount();
        TestTrue(TEXT("Every rock family populated"),Count>20);
        Total+=Count;
        for(int I=0;I<Count;I+=67)
        {
            FTransform T; Bed->GetInstanceTransform(I,T,true);
            const FVector P=T.GetLocation();
            Octants|=1<<((P.X>0?1:0)|(P.Y>0?2:0)|(P.Z>0?4:0));
            if(!FMath::IsNearlyEqual(P.Size(),SurveyTerrain::GroundRadius(P),2.))
                {AddError(TEXT("Rock origin is detached from the terrain"));return false;}
        }
    }
    TestEqual(TEXT("All eight octants dressed"),Octants,255);
    AddInfo(FString::Printf(TEXT("%d surface rock and gravel instances"),Total));
    auto* PC=World->GetFirstPlayerController();
    auto* Pawn=Cast<ASurveyPawn>(PC->GetPawn());
    if(!TestNotNull(TEXT("Playable astronaut"),Pawn) || Pawn->IsFlying()) return false;
    const FVector Original=Pawn->GetActorLocation();
    const FVector Facing=Pawn->GetActorForwardVector();
    FVector Start,Forward; bool Found=false;
    for(int I=0;I<Beds[0]->GetInstanceCount() && !Found;++I)
    {
        FTransform T; Beds[0]->GetInstanceTransform(I,T,true);
        const FVector Center=T.GetLocation(),Up=Center.GetSafeNormal();
        if(Up.X<.97 || T.GetScale3D().Z<.85) continue;
        Forward=FVector::VectorPlaneProject(Facing,Up).GetSafeNormal();
        FHitResult H;
        const FVector Body=Center+Up*108.;
        if(!World->SweepSingleByChannel(H,Body-Forward*420.,Body,FQuat::FindBetweenNormals(FVector::ZAxisVector,Up),
            ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(32.,75.))) continue;
        if(H.bStartPenetrating || FVector::DotProduct(H.Normal,Forward)>-.80) continue;
        const FVector N=(H.Location-Forward*50.).GetSafeNormal();
        Start=N*(SurveyTerrain::GroundRadius(N)+175.);
        Found=true;
    }
    if(!TestTrue(TEXT("Solid exposed boulder available for walking test"),Found)) return false;
    Pawn->SetActorLocation(Start);
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
    auto After=[](float Delay,TFunction<void()> Action){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Delay));
    };
    After(.32f,[=,this]{
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
        const double Travel=FVector::DotProduct(Pawn->GetActorLocation()-Start,Forward);
        AddInfo(FString::Printf(TEXT("Boulder approach distance %.1f cm"),Travel));
        TestTrue(TEXT("Walker advances then stops at a rock face"),Travel>5. && Travel<130.);
        Pawn->SetActorLocation(Original);
    });
    auto* Camera=World->SpawnActor<ACameraActor>();
    AActor* Previous=PC->GetViewTarget();
    const bool Hud=PC->GetHUD()->bShowHUD;
    auto Frame=[=](FVector EyeNormal,double Height,FVector TargetNormal,double Above){
        EyeNormal.Normalize();TargetNormal.Normalize();
        const FVector Eye=EyeNormal*(SurveyTerrain::GroundRadius(EyeNormal)+Height);
        const FVector Aim=TargetNormal*(SurveyTerrain::GroundRadius(TargetNormal)+Above);
        Camera->SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromXZ(Aim-Eye,EyeNormal).Rotator());
        PC->SetViewTarget(Camera); PC->GetHUD()->bShowHUD=false;
    };
    After(.15f,[=]{Frame(FVector(1,.29,-.09),430.,FVector(1,.34,.12),95.);});
    After(.65f,[]{FScreenshotRequest::RequestScreenshot(TEXT("RidgeGeology.png"),false,false);});
    After(.2f,[=]{Frame(FVector(.89,.395,-.20),175.,FVector(.89,.44,-.15),65.);});
    After(.65f,[]{FScreenshotRequest::RequestScreenshot(TEXT("BasinGeology.png"),false,false);});
    After(.2f,[=]{Frame(FVector(1,-.017,.017),175.,FVector(1,.055,.050),80.);});
    After(.65f,[]{FScreenshotRequest::RequestScreenshot(TEXT("LandingGeology.png"),false,false);});
    After(.2f,[=]{PC->SetViewTarget(Previous);PC->GetHUD()->bShowHUD=Hud;Camera->Destroy();});
    return true;
}
#endif
