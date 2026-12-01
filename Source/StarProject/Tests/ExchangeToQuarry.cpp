#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../QuarryBasaltOutcrop.h"
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"

// Named namespace: test files share unity translation units with other tests.
namespace QuarryRouteTest
{
void Key(APlayerController* PC, FKey K, bool Down)
{
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f));
}
void After(float Seconds, TFunction<void()> Action)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action), Seconds));
}
void Hold(APlayerController* PC, FKey K, bool Wanted)
{
    if (PC->IsInputKeyDown(K) != Wanted) Key(PC, K, Wanted);
}
void ReleaseAll(APlayerController* PC)
{
    for (FKey K : {EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::SpaceBar, EKeys::LeftControl,
                   EKeys::LeftAlt, EKeys::LeftShift})
        Hold(PC, K, false);
}

// Flies with the pilot's keys to a point over Goal, then descends until the hull is
// supported. Lateral keys work relative to the current heading, as a player's would.
class FFlyAndSettle final : public IAutomationLatentCommand
{
public:
    FFlyAndSettle(ASurveyPawn* InPilot, FVector InGoal, double InCruise, FAutomationTestBase* InTest, FString InLeg)
        : Pilot(InPilot), Goal(InGoal), Cruise(InCruise), Test(InTest), Leg(MoveTemp(InLeg)) {}
    bool Update() override
    {
        // Latent commands are built when the test starts; time each leg from its first update.
        if (Started == 0.) Started = FPlatformTime::Seconds();
        auto* PC = CastChecked<APlayerController>(Pilot->GetController());
        const FVector P = Pilot->GetActorLocation(), Up = P.GetSafeNormal();
        const FVector Delta = FVector::VectorPlaneProject(Goal - P, Up);
        const double Gap = Delta.Size();
        const double Above = (P - Goal).Dot(Up) - SurveyHull::ShipHeight; // leg bases above the goal
        if (Gap < 90.) Descending = true;
        if (Gap > 260.) Descending = false;
        // With Ctrl held near the goal, a hull that stops sinking is resting on something:
        // the deck, or rock that the hull sweep will not pass. Count settled frames.
        Settled = Descending && Above < 300. && FMath::Abs(Pilot->VerticalSpeed) < .2 ? Settled + 1 : 0;
        const bool Done = Settled >= 6;
        const bool Timeout = FPlatformTime::Seconds() - Started > 90.;
        const bool Fine = Gap < 1200.;
        const bool Precise = Fine && (!Descending || Above < 800.);
        const double Threshold = Fine ? 35. : 160.;
        const double F = Delta.Dot(Pilot->GetActorForwardVector()), R = Delta.Dot(Pilot->GetActorRightVector());
        const bool Active = !Done && !Timeout;
        // No lateral input during a full-speed descent; it would overshoot the deck.
        const bool Steer = Active && (!Descending || Precise);
        Hold(PC, EKeys::W, Steer && F > Threshold);
        Hold(PC, EKeys::S, Steer && F < -Threshold);
        Hold(PC, EKeys::D, Steer && R > Threshold);
        Hold(PC, EKeys::A, Steer && R < -Threshold);
        Hold(PC, EKeys::SpaceBar, Active && !Descending && Above < Cruise - 500.);
        Hold(PC, EKeys::LeftControl, Active && Descending);
        Hold(PC, EKeys::LeftAlt, Active && Precise);
        if (Timeout)
            Test->AddError(FString::Printf(TEXT("%s timed out: %.1f m from the goal, %.1f m above it"),
                *Leg, Gap * .01, Above * .01));
        return Done || Timeout;
    }
private:
    ASurveyPawn* Pilot;
    FVector Goal;
    double Cruise;
    FAutomationTestBase* Test;
    FString Leg;
    bool Descending = false;
    int Settled = 0;
    double Started = 0.;
};

// Walks through waypoints with WASD relative to the inherited heading.
class FWalkRoute final : public IAutomationLatentCommand
{
public:
    FWalkRoute(ASurveyPawn* InPilot, TArray<FVector> InPoints, FAutomationTestBase* InTest)
        : Pilot(InPilot), Points(MoveTemp(InPoints)), Test(InTest) {}
    bool Update() override
    {
        if (LegStart == 0.) LegStart = FPlatformTime::Seconds();
        auto* PC = CastChecked<APlayerController>(Pilot->GetController());
        const FVector P = Pilot->GetActorLocation();
        FVector Delta = FVector::VectorPlaneProject(Points[Index] - P, P.GetSafeNormal());
        while (Delta.Size() < 70. && Index + 1 < Points.Num())
        {
            ++Index;
            LegStart = FPlatformTime::Seconds();
            Delta = FVector::VectorPlaneProject(Points[Index] - P, P.GetSafeNormal());
        }
        const bool Done = Delta.Size() < 70.;
        const bool Timeout = FPlatformTime::Seconds() - LegStart > 25.;
        const double F = Delta.Dot(Pilot->GetActorForwardVector()), R = Delta.Dot(Pilot->GetActorRightVector());
        const bool Active = !Done && !Timeout;
        Hold(PC, EKeys::W, Active && F > 25.);
        Hold(PC, EKeys::S, Active && F < -25.);
        Hold(PC, EKeys::D, Active && R > 25.);
        Hold(PC, EKeys::A, Active && R < -25.);
        if (Timeout)
        {
            // Name whatever the walking capsule meets on the way to the waypoint.
            const FVector Up = P.GetSafeNormal();
            FHitResult Block, Floor;
            const FQuat Rot = FQuat::FindBetweenNormals(FVector::ZAxisVector, Up);
            const bool Blocked = Pilot->GetWorld()->SweepSingleByChannel(Block, P - Up * 66., P - Up * 66. + Delta.GetClampedToMaxSize(100.),
                Rot, ECC_GameTraceChannel1, FCollisionShape::MakeCapsule(32.f, 75.f));
            Pilot->GetWorld()->LineTraceSingleByChannel(Floor, P, P - Up * 400., ECC_GameTraceChannel1);
            Test->AddError(FString::Printf(TEXT("Walk stalled %.1f m short of waypoint %d; blocked by %s (start inside %d); standing %.2f m above %s"),
                Delta.Size() * .01, Index, Blocked ? *GetNameSafe(Block.GetComponent()) : TEXT("nothing"), Blocked && Block.bStartPenetrating,
                (P - Floor.ImpactPoint).Dot(Up) * .01, *GetNameSafe(Floor.GetComponent())));
        }
        return Done || Timeout;
    }
private:
    ASurveyPawn* Pilot;
    TArray<FVector> Points;
    FAutomationTestBase* Test;
    int Index = 0;
    double LegStart = 0.;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FExchangeToQuarryRoute, "StarProject.Route.ExchangeToQuarry",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FExchangeToQuarryRoute::RunTest(const FString&)
{
    using namespace QuarryRouteTest;
    UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!TestNotNull(TEXT("Survey scene"), World)) return false;
    auto* PC = World->GetFirstPlayerController();
    auto* Pilot = PC ? Cast<ASurveyPawn>(PC->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Playable surveyor"), Pilot)) return false;
    ASurveyPort* Port = TActorIterator<ASurveyPort>(World) ? *TActorIterator<ASurveyPort>(World) : nullptr;
    ASurveySettlement* Exchange = Pilot->Exchange;
    ASurveySettlement* Quarry = Pilot->Quarry;
    AQuarryBasaltOutcrop* Outcrop = TActorIterator<AQuarryBasaltOutcrop>(World) ? *TActorIterator<AQuarryBasaltOutcrop>(World) : nullptr;
    if (!TestNotNull(TEXT("Port"), Port) || !TestNotNull(TEXT("Exchange"), Exchange) || !TestNotNull(TEXT("Quarry"), Quarry)
        || !TestNotNull(TEXT("Basalt outcrop"), Outcrop)) return false;
    if (!TestTrue(TEXT("Quarry has a landing apron"), Quarry->HasLandingDeck() && !Exchange->HasLandingDeck())) return false;
    const FSurveyLandingDeck Deck = Quarry->LandingDeck();

    // --- Static checks on the apron ----------------------------------------------------
    {
        TArray<FVector> Legs;
        for (UActorComponent* C : Pilot->Ship->GetComponents())
            if (auto* Mesh = Cast<UStaticMeshComponent>(C); Mesh && FMath::IsNearlyEqual(Mesh->GetRelativeLocation().Z, -130., 1.))
                Legs.Add(Mesh->GetRelativeLocation() - FVector(0., 0., Mesh->GetRelativeScale3D().Z * 50.));
        int Matched = 0;
        for (const FVector& Foot : SurveyHull::SkidFeet)
            Matched += Legs.ContainsByPredicate([&](const FVector& L){ return L.Equals(Foot, 1.); });
        TestEqual(TEXT("Contact probes match the hull's four landing legs"), Matched, 4);
        TestTrue(TEXT("Apron is levelled on the local vertical"), Deck.Up.Dot(Deck.Centre.GetSafeNormal()) > .99999);
        TestTrue(TEXT("Apron sits beside the sample counter"),
            FVector::Dist(Deck.Centre, Quarry->ServicePoint()) > 1500. && FVector::Dist(Deck.Centre, Quarry->ServicePoint()) < 3000.);
        TestTrue(TEXT("Basalt outcrop stays off the apron"), !Deck.Covers(Outcrop->GetActorLocation(), -600.));
        TArray<FOverlapResult> Overlaps;
        const FQuat Rotation = FRotationMatrix::MakeFromXZ(Deck.Forward, Deck.Up).ToQuat();
        World->OverlapMultiByChannel(Overlaps, Deck.Centre + Deck.Up * 400., Rotation, ECC_GameTraceChannel1,
            FCollisionShape::MakeBox(FVector(Deck.HalfLength - 10., Deck.HalfWidth - 10., 390.)));
        int Blocking = 0;
        for (const FOverlapResult& O : Overlaps)
            if (O.GetComponent() != Quarry->ApronSurface() && O.bBlockingHit)
            {
                ++Blocking;
                AddError(TEXT("Obstruction over the apron: ") + GetNameSafe(O.GetComponent()));
            }
        TestEqual(TEXT("Hull volume over the apron is clear"), Blocking, 0);
        FHitResult Hit;
        TestTrue(TEXT("Apron deck takes skid traces"), World->LineTraceSingleByChannel(Hit,
            Deck.Centre + Deck.Up * 100., Deck.Centre - Deck.Up * 100., ECC_GameTraceChannel1)
            && Hit.GetComponent() == Quarry->ApronSurface());
    }

    // --- Preserve the session around the route --------------------------------------------
    const FTransform PilotStart = Pilot->GetActorTransform(), ShipStart = Pilot->Ship->GetActorTransform();
    const FVector HeadingStart = Pilot->Heading;
    const double PitchStart = Pilot->Pitch;
    const bool FlyingStart = Pilot->bFlying;
    const TArray<FSurveyMark> MarksStart = Pilot->Marks;
    const int DestinationStart = Pilot->Destination;
    const FString ProfileStart = Pilot->Profile;
    const bool CheckpointStart = Pilot->bCheckpointEnabled;
    const int64 GenerationStart = Pilot->SaveGeneration;
    const FString Slot = TEXT("SurveyTest_RouteQuarry");
    auto ClearSlots = [Slot]{ for (int I = 0; I < 2; ++I) UGameplayStatics::DeleteGameInSlot(Slot + FString::FromInt(I), 0); };
    ReleaseAll(PC);
    if (Pilot->bFlying)
    {
        Pilot->bFlying = false;
        Pilot->Ship->SetActorHiddenInGame(false);
    }
    Pilot->Pitch = 0.; // level the view, as a pilot would before a long approach

    // --- Dispatch at the Exchange counter ----------------------------------------------------
    Pilot->SetActorLocation(Exchange->ServicePoint());
    Key(PC, EKeys::F, true);
    After(.2f, [=, this]{
        Key(PC, EKeys::F, false);
        const bool Dispatched = Pilot->Marks.IsValidIndex(Pilot->Destination - 20)
            && Pilot->Marks[Pilot->Destination - 20].Source == TEXT("Exchange dispatch");
        TestTrue(TEXT("Exchange counter dispatches the quarry waypoint"), Dispatched);
        TestTrue(TEXT("Dispatch resolves to the quarry sample counter"),
            FVector::Dist(Pilot->TargetPosition(), Quarry->ServicePoint()) < 300.);
        // Board the parked ship, then start on approach about 400 m west of the yard.
        Pilot->SetActorLocation(Pilot->ShipPosition());
        Key(PC, EKeys::E, true);
    });
    After(.2f, [=, this]{
        Key(PC, EKeys::E, false);
        TestTrue(TEXT("Boarded for the quarry flight"), Pilot->IsFlying());
        const FVector Start = Deck.Centre - Deck.Forward * 40000. + Deck.Up * (12000. + SurveyHull::ShipHeight);
        Pilot->SetActorLocation(Start);
        Pilot->Heading = Deck.Forward;
        FSurveySiteApproach Site;
        TestTrue(TEXT("Quarry approach guidance active within 2 km"), Pilot->SiteApproach(Site) && Site.Site == Quarry);
        TestTrue(TEXT("Approach gate held above the headframe"), Site.GateHeight >= 40.);
        TestFalse(TEXT("No touchdown in the air"), Site.bTouchdown || Site.bResting);
        int Pad = 0; double Lateral = 0.;
        TestFalse(TEXT("Hangar guidance stays with numbered pads"), Pilot->PadGuidance(Pad, Lateral));
    });

    // --- Settle on the basalt outcrop beside the apron: support, but no apron touchdown ----------
    FHitResult RockTop;
    const FVector OutcropUp = Outcrop->GetActorLocation().GetSafeNormal();
    const bool FoundRock = World->LineTraceSingleByChannel(RockTop, Outcrop->GetActorLocation() + OutcropUp * 1000.,
        Outcrop->GetActorLocation() - OutcropUp * 100., ECC_GameTraceChannel1) && RockTop.GetActor() == Outcrop;
    if (!TestTrue(TEXT("Outcrop top found for the rock landing"), FoundRock)) return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFlyAndSettle>(
        Pilot, RockTop.ImpactPoint, 2500., this, TEXT("Rock landing")));
    After(.15f, [=, this]{
        FSurveySiteApproach Site;
        const bool Guided = Pilot->SiteApproach(Site);
        const double LegsAboveRock = (Pilot->GetActorLocation().Size() - SurveyHull::ShipHeight) - RockTop.ImpactPoint.Size();
        AddInfo(FString::Printf(TEXT("Rock landing: legs %.2f m above the outcrop top, resting=%d"),
            LegsAboveRock * .01, Site.bResting));
        TestTrue(TEXT("Hull came down on the outcrop"), Guided && FMath::Abs(LegsAboveRock) < 150.);
        TestFalse(TEXT("Touchdown rejected on rock beside the apron"), Site.bTouchdown);
        TestFalse(TEXT("Rock does not count as apron contact"), Quarry->SupportsShip(Pilot->GetActorTransform()));
        Key(PC, EKeys::SpaceBar, true);
    });
    After(1.2f, [=, this]{
        Key(PC, EKeys::SpaceBar, false);
        // Hover just above the deck centre: over the apron but beyond the leg tolerance.
        Pilot->SetActorLocation(Deck.Centre + Deck.Up * (SurveyHull::ShipHeight + 150.));
        FSurveySiteApproach Site;
        TestTrue(TEXT("Hovering 1.5 m over the apron is not a touchdown"),
            Pilot->SiteApproach(Site) && !Site.bTouchdown && !Quarry->SupportsShip(Pilot->GetActorTransform()));
        Pilot->SetActorLocation(Deck.Centre - Deck.Forward * 6000. - Deck.Right() * 2500. + Deck.Up * 6000.);
        // Look down toward the yard for a reference frame of the approach guidance.
        Pilot->Pitch = -18.;
        Pilot->Heading = (Deck.Forward * 6000. + Deck.Right() * 2500.).GetSafeNormal();
    });
    After(.6f, []{ FScreenshotRequest::RequestScreenshot(TEXT("QuarryApronApproach.png"), false, false); });
    After(.3f, [=]{ Pilot->Pitch = 0.; Pilot->Heading = Deck.Forward; });

    // --- Fly onto the apron with the normal controls --------------------------------------------
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFlyAndSettle>(
        Pilot, Deck.Centre, 4500., this, TEXT("Apron landing")));
    After(.4f, []{ FScreenshotRequest::RequestScreenshot(TEXT("QuarryApronTouchdown.png"), false, false); });
    After(.3f, [=, this]{
        FSurveySiteApproach Site;
        TestTrue(TEXT("Touchdown confirmed on the quarry apron"), Pilot->SiteApproach(Site) && Site.bTouchdown);
        TestTrue(TEXT("All four legs rest on the apron"), Quarry->SupportsShip(Pilot->GetActorTransform()));
        Key(PC, EKeys::E, true);
    });
    After(.2f, [=, this]{
        Key(PC, EKeys::E, false);
        TestFalse(TEXT("Pilot disembarks on the apron"), Pilot->IsFlying());
        FHitResult Floor;
        const FVector P = Pilot->GetActorLocation(), Up = P.GetSafeNormal();
        TestTrue(TEXT("Exit places the pilot on the apron deck"),
            World->LineTraceSingleByChannel(Floor, P, P - Up * 300., ECC_GameTraceChannel1)
            && Floor.GetComponent() == Quarry->ApronSurface());
        TestTrue(TEXT("Parked ship rests on the apron"), Quarry->SupportsShip(Pilot->Ship->GetActorTransform()));
    });

    // --- Walk from the apron through the open bay to the sample counter ---------------------------
    const FTransform SiteFrame = Quarry->GetActorTransform();
    // Enter through the middle of the west bay, between the columns at x = -4.8 and 0.
    TArray<FVector> Walk = {
        SiteFrame.TransformPosition(FVector(-6., -9., 1.85) * 100.),
        SiteFrame.TransformPosition(FVector(-2.4, -5.5, 1.85) * 100.),
        SiteFrame.TransformPosition(FVector(-2.4, -1.2, 1.85) * 100.),
        Quarry->ServicePoint()};
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkRoute>(Pilot, Walk, this));
    After(.1f, [=, this]{
        TestTrue(TEXT("Walked to the sample counter"),
            FVector::DistSquared(Pilot->GetActorLocation(), Quarry->ServicePoint()) <= FMath::Square(220.));
        Key(PC, EKeys::F, true);
    });
    After(.2f, [=, this]{
        Key(PC, EKeys::F, false);
        const bool Logged = Pilot->Marks.IsValidIndex(Pilot->Destination - 20)
            && Pilot->Marks[Pilot->Destination - 20].Source == TEXT("Quarry core record");
        TestTrue(TEXT("Basalt core recorded at the counter"), Logged
            && Pilot->TargetLabel(Pilot->Destination).Contains(TEXT("basalt")));
    });

    // --- Checkpoint the quarry state in an isolated slot and restore it --------------------------
    After(.1f, [=, this]{
        ClearSlots();
        Pilot->Profile = Slot;
        Pilot->bCheckpointEnabled = true;
        Pilot->SaveGeneration = 0;
        const TArray<FSurveyMark> Saved = Pilot->Marks;
        const int SavedDestination = Pilot->Destination;
        const FVector SavedPilot = Pilot->GetActorLocation();
        TestTrue(TEXT("Quarry checkpoint written"), Pilot->WriteCheckpoint());
        // Lose the in-memory state, as a restart would.
        Pilot->Marks.Reset();
        Pilot->Destination = 0;
        Pilot->SetActorLocation(Port->PadPosition(0) + Port->PadPosition(0).GetSafeNormal() * 175.);
        Pilot->Ship->SetActorLocation(Port->PadPosition(0) + Port->PadPosition(0).GetSafeNormal() * SurveyHull::ShipHeight);
        TestTrue(TEXT("Quarry checkpoint restored"), Pilot->ContinueCheckpoint());
        TestEqual(TEXT("Both route marks restored"), Pilot->Marks.Num(), Saved.Num());
        for (const TCHAR* Source : {TEXT("Exchange dispatch"), TEXT("Quarry core record")})
            TestTrue(FString::Printf(TEXT("Restored mark from %s"), Source),
                Pilot->Marks.ContainsByPredicate([&](const FSurveyMark& M){ return M.Source == Source; }));
        TestEqual(TEXT("Selected record restored"), Pilot->Destination, SavedDestination);
        TestEqual(TEXT("Selected record label restored"), Pilot->TargetLabel(Pilot->Destination),
            Saved.IsValidIndex(SavedDestination - 20) ? Saved[SavedDestination - 20].Name : FString());
        TestTrue(TEXT("Pilot restored at the counter"), FVector::Dist(Pilot->GetActorLocation(), SavedPilot) < 400.);
        TestTrue(TEXT("Ship restored on the apron"), Quarry->SupportsShip(Pilot->Ship->GetActorTransform()));
        ClearSlots();
        Pilot->Profile = ProfileStart;
        Pilot->bCheckpointEnabled = CheckpointStart;
        Pilot->SaveGeneration = GenerationStart;
    });

    // --- Reference frame of the apron for review, then restore the session -----------------------
    After(.1f, [=]{
        auto* Camera = World->SpawnActor<ACameraActor>();
        const FVector Eye = Deck.Centre - Deck.Forward * 3200. - Deck.Right() * 2600. + Deck.Up * 1400.;
        const FVector Aim = Quarry->ServicePoint() - Deck.Forward * 400.;
        Camera->SetActorLocationAndRotation(Eye, FRotationMatrix::MakeFromXZ(Aim - Eye, Deck.Up).Rotator());
        PC->SetViewTarget(Camera);
        Camera->Tags.Add(TEXT("QuarryRouteReview"));
    });
    After(.8f, []{ FScreenshotRequest::RequestScreenshot(TEXT("QuarryApron.png"), false, false); });
    After(.3f, [=]{
        for (TActorIterator<ACameraActor> It(World); It; ++It)
            if (It->Tags.Contains(TEXT("QuarryRouteReview"))) It->Destroy();
        PC->SetViewTarget(Pilot);
        ReleaseAll(PC);
        Pilot->Marks = MarksStart;
        Pilot->Destination = DestinationStart;
        Pilot->bFlying = FlyingStart;
        Pilot->Heading = HeadingStart;
        Pilot->Pitch = PitchStart;
        Pilot->Ship->SetActorTransform(ShipStart);
        Pilot->Ship->SetActorHiddenInGame(FlyingStart);
        Pilot->SetActorTransform(PilotStart);
    });
    return true;
}
#endif
