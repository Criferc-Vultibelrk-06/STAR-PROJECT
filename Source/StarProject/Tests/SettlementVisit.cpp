#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../QuarryBasaltOutcrop.h"
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSettlementVisit, "StarProject.Settlement.FieldExchange",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSettlementVisit::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!TestNotNull(TEXT("Survey scene"), World)) return false;
    ASurveySettlement *Exchange = nullptr, *Quarry = nullptr;
    int SiteCount = 0;
    for (TActorIterator<ASurveySettlement> It(World); It; ++It)
    {
        ++SiteCount;
        if (It->IsQuarry()) Quarry = *It;
        else Exchange = *It;
    }
    if (!TestEqual(TEXT("Two staffed structures"), SiteCount, 2) ||
        !TestNotNull(TEXT("Exchange"), Exchange) || !TestNotNull(TEXT("Quarry"), Quarry)) return false;
    TActorIterator<ASurveyPort> Port(World);
    if (!TestTrue(TEXT("Meridian port preserved"), bool(Port))) return false;
    const int Street = Port->CivicStreetStop();
    if (!TestTrue(TEXT("Express hub has a street exit"), Street != INDEX_NONE)) return false;
    const auto PortFrame=Port->GetActorTransform();
    const FVector Hall=Port->TradeHallLocal();
    const FVector Counter=PortFrame.InverseTransformPosition(Exchange->ServicePoint())*.01;
    TestTrue(TEXT("Exchange counter on occupied floor inside trade dome"),
        FVector::Dist2D(Hall,Counter)<55. && FMath::Abs(Counter.Z-Hall.Z-1.85)<.02);
    const FVector Start(Hall.X,Counter.Y-12.,Hall.Z+1.20);
    const FVector Turn(Counter.X+1.80,Start.Y,Start.Z);
    const FVector End(Turn.X,Counter.Y,Turn.Z);
    auto Aisle=[&](FVector A,FVector B){
        FHitResult H;
        return !World->SweepSingleByChannel(H,PortFrame.TransformPosition(A*100.),PortFrame.TransformPosition(B*100.),
            PortFrame.GetRotation(),ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(33.,75.));
    };
    TestTrue(TEXT("Skywalk approach reaches the exchange counter"),Aisle(Hall+FVector(0,-210.,1.2),Start) && Aisle(Start,Turn) && Aisle(Turn,End));
    TestTrue(TEXT("Extraction site beyond city parcels"),
        FVector::Dist(Exchange->ServicePoint(), Quarry->ServicePoint()) > 550000.);
    TActorIterator<AQuarryBasaltOutcrop> Basalt(World);
    TestTrue(TEXT("Authored basalt mesh loaded beside sample counter"), bool(Basalt) && Basalt->HasGeometry() &&
        FVector::Dist(Basalt->GetActorLocation(), Quarry->GetActorLocation()) < 1600.);
    for (ASurveySettlement* Site : {Exchange, Quarry})
    {
        const auto* Rock = Site->FindComponentByClass<UProceduralMeshComponent>();
        TestTrue(TEXT("Blender counter specimen loaded without query collision"),
            Rock && Rock->GetNumSections() == 1 && Rock->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
        const double Initial = Site->LockerPressure();
        Site->SwitchLockerValve();
        TestTrue(TEXT("Opening valve keeps initial pressure continuous"),
            Site->IsVenting() && FMath::IsNearlyEqual(Site->LockerPressure(), Initial, 1.e-5));
        Site->SwitchLockerValve();
        const FTransform Frame = Site->GetActorTransform();
        FHitResult Hit;
        const auto P = [&Frame](double X,double Y){return Frame.TransformPosition(FVector(X,Y,120.));};
        TestFalse(TEXT("Visitor can enter from street through open bay"),
            World->SweepSingleByChannel(Hit,P(180.,-530.),P(180.,0.),Frame.GetRotation(),
                ECC_GameTraceChannel1, FCollisionShape::MakeCapsule(32.f,75.f)));
        TestTrue(TEXT("Solid counter separates aisle and sealed samples"),
            World->LineTraceSingleByChannel(Hit,Frame.TransformPosition({0., 0., 75.}),
                Frame.TransformPosition({0., 250., 75.}),ECC_GameTraceChannel1) && Hit.GetActor()==Site);
    }

    auto* Controller = World->GetFirstPlayerController();
    auto* Pawn = Controller ? Cast<ASurveyPawn>(Controller->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Playable surveyor"), Pawn)) return false;
    const FTransform Original = Pawn->GetActorTransform();
    const auto Marks = Pawn->Marks;
    const int PreviousTarget = Pawn->Destination;
    const FString PreviousNotice = Pawn->Notice;
    const double PreviousExpiry = Pawn->NoticeUntil;
    Pawn->SetActorLocation(Exchange->ServicePoint());
    TestTrue(TEXT("Dispatch selects new quarry waypoint"), Pawn->UseSurveyDesk() &&
        FVector::Dist(Pawn->TargetPosition(), Quarry->ServicePoint()) < 2.);
    Pawn->SetActorLocation(Quarry->ServicePoint());
    TestTrue(TEXT("Assay logged in existing field journal"), Pawn->UseSurveyDesk() &&
        Pawn->TargetLabel(Pawn->Destination).Contains(TEXT("basalt")));
    const int Count = Pawn->Marks.Num();
    TestTrue(TEXT("Repeating sample selects same record"), Pawn->UseSurveyDesk() && Pawn->Marks.Num()==Count);
    Pawn->Marks = Marks;
    Pawn->Destination = PreviousTarget;
    Pawn->Notice = PreviousNotice;
    Pawn->NoticeUntil = PreviousExpiry;
    Pawn->SetActorTransform(Original);

    auto* Camera = World->SpawnActor<ACameraActor>();
    auto* PreviousCamera = Controller->GetViewTarget();
    const bool Hud = Controller->GetHUD()->bShowHUD;
    Controller->GetHUD()->bShowHUD = false;
    auto Frame = [Camera,Controller](ASurveySettlement* Site, FVector Eye, FVector Aim)
    {
        const FTransform SiteFrame = Site->GetActorTransform();
        const FVector Position = SiteFrame.TransformPosition(Eye*100.);
        const FVector Direction = SiteFrame.TransformPosition(Aim*100.) - Position;
        Camera->SetActorLocationAndRotation(Position,
            FRotationMatrix::MakeFromXZ(Direction,SiteFrame.GetUnitAxis(EAxis::Z)).Rotator());
        Controller->SetViewTarget(Camera);
    };
    auto After = [](float Delay,TFunction<void()> Action)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(
            MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Delay));
    };
    Frame(Exchange, {-12.,-16.,2.4}, {0.,1.,2.7});
    After(.8f, []{ FScreenshotRequest::RequestScreenshot(TEXT("MeridianExchange.png"),false,false); });
    After(.2f, [=]{ Frame(Quarry,{21.,-21.,7.},{-2.,3.,3.}); });
    After(.8f, []{ FScreenshotRequest::RequestScreenshot(TEXT("MeridianQuarry.png"),false,false); });
    After(.2f, [=]{ Controller->SetViewTarget(PreviousCamera); Controller->GetHUD()->bShowHUD=Hud; Camera->Destroy(); });
    return true;
}
#endif
