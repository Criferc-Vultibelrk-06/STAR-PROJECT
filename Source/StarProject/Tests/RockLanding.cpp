#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyTerrain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "InputKeyEventArgs.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRockLanding,"StarProject.Interaction.RockLanding",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRockLanding::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    auto* PC=World->GetFirstPlayerController();
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    const FVector Previous=Pawn->GetActorLocation();
    // Park a broad instance of the production slab in an isolated patch of terrain.
    const FVector Up=FVector(1,-.32,.1).GetSafeNormal();
    const FVector Base=Up*SurveyTerrain::GroundRadius(Up);
    auto* Rock=World->SpawnActor<AStaticMeshActor>();
    auto* Mesh=Rock->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Survey/Geology/BrokenSlab")));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
    Rock->SetActorTransform(FTransform(FRotationMatrix::MakeFromZ(Up).ToQuat(),Base,FVector(16,16,8)));
    FHitResult Top;
    if(!World->LineTraceSingleByChannel(Top,Base+Up*1500.,Base, ECC_GameTraceChannel1) || Top.GetActor()!=Rock)
        {Rock->Destroy();AddError(TEXT("Cannot find the test slab"));return false;}
    const FVector Surface=Top.ImpactPoint;
    auto Key=[=](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
    auto After=[](float Time,TFunction<void()> F){FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(F),Time));};
    // Reproduce an overlapping contact at a rock lip, then use normal player input.
    Pawn->SetActorLocation(Surface+Up*115.);
    After(.25,[=,this]{
        TestTrue(TEXT("Recover eye height after intersecting a slab"),Pawn->GetActorLocation().Size()>Surface.Size()+165.);
        Key(EKeys::SpaceBar,true);
    });
    After(.2,[=,this]{Key(EKeys::SpaceBar,false);TestTrue(TEXT("Jump from a slab"),Pawn->GetActorLocation().Size()>Surface.Size()+200.);});
    // The 4.5 m/s launch takes about 4.25 s to return under Meridian's 2.12 m/s² gravity.
    After(4.5,[=,this]{TestTrue(TEXT("Landed back on the slab"), Pawn->SurfaceClearance()<185.); Key(EKeys::W,true);});
    After(.45,[=,this]{Key(EKeys::W,false);TestTrue(TEXT("Walk on the slab"),FVector::VectorPlaneProject(Pawn->GetActorLocation()-Surface,Up).Size()>90.);});
    After(.1,[=]{Pawn->SetActorLocation(Pawn->ShipPosition());Key(EKeys::E,true);});
    After(.15,[=,this]{Key(EKeys::E,false);TestTrue(TEXT("Board for slab approach"),Pawn->IsFlying());Pawn->SetActorLocation(Surface+Up*700.);Key(EKeys::LeftControl,true);});
    After(.65,[=]{Key(EKeys::LeftControl,false);Key(EKeys::E,true);});
    After(.2,[=,this]{Key(EKeys::E,false);TestFalse(TEXT("Exit a ship landed on a raised rock"),Pawn->IsFlying());TestTrue(TEXT("Exit places feet on raised rock"),Pawn->GetActorLocation().Size()>Base.Size()+240.);});
    After(.1,[=]{Key(EKeys::E,true);});
    After(.15,[=,this]{Key(EKeys::E,false);TestTrue(TEXT("Reboard from rock"),Pawn->IsFlying());Pawn->SetActorLocation(Previous.GetSafeNormal()*(SurveyTerrain::GroundRadius(Previous)+220.));});
    After(.15,[=]{Key(EKeys::E,true);});
    After(.15,[=]{Key(EKeys::E,false);Rock->Destroy();Pawn->SetActorLocation(Previous);});
    return true;
}
#endif
