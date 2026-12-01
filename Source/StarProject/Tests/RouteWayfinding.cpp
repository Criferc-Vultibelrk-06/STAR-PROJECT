#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"
#include "RouteDrivers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRouteWayfinding, "StarProject.Route.Wayfinding",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRouteWayfinding::RunTest(const FString&)
{
    using namespace QuarryRouteTest;
    UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!TestNotNull(TEXT("Survey scene"), World)) return false;
    auto* PC = World->GetFirstPlayerController();
    auto* Pilot = PC ? Cast<ASurveyPawn>(PC->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Playable surveyor"), Pilot)) return false;
    ASurveyPort* Port = Pilot->Port;
    ASurveySettlement* Exchange = Pilot->Exchange;
    ASurveySettlement* Quarry = Pilot->Quarry;
    if (!TestNotNull(TEXT("Port"), Port) || !TestNotNull(TEXT("Exchange"), Exchange) || !TestNotNull(TEXT("Quarry"), Quarry))
        return false;
    const int Street = Port->CivicStreetStop();
    const TArray<FVector> Guide = Exchange->StreetGuide();
    FVector StairHead, StairFoot;
    if (!TestTrue(TEXT("Street guide line from the lift bridge to the counter"), Street != INDEX_NONE && Guide.Num() == 5)
        || !TestTrue(TEXT("Apron steps present"), Quarry->ApronStairs(StairHead, StairFoot)))
        return false;
    const FSurveyLandingDeck Deck = Quarry->LandingDeck();
    const FTransform ExchangeFrame = Exchange->GetActorTransform(), QuarryFrame = Quarry->GetActorTransform();

    // --- Static checks ----------------------------------------------------------------------
    {
        const FVector Exit = Guide[0], Pylon = Exchange->StreetPylon();
        const FVector Face = Pylon - ExchangeFrame.GetUnitAxis(EAxis::Y) * 35.; // just in front of the south face
        FHitResult Hit;
        TestFalse(TEXT("Pylon face in clear view from the bridge landing"),
            World->LineTraceSingleByChannel(Hit, Exit, Face, ECC_Visibility));
        const FVector Up = Exit.GetSafeNormal();
        const FVector Ahead = FVector::VectorPlaneProject(ExchangeFrame.GetUnitAxis(EAxis::Y), Up).GetSafeNormal();
        const FVector ToPylon = FVector::VectorPlaneProject(Pylon - Exit, Up);
        const double Off = FMath::RadiansToDegrees(FMath::Acos(Ahead.Dot(ToPylon.GetSafeNormal())));
        AddInfo(FString::Printf(TEXT("Pylon %.1f m from the bridge landing, %.0f deg off the walking line"), ToPylon.Size() * .01, Off));
        TestTrue(TEXT("Pylon within 45 deg of the way off the bridge and within 10 m"), Off < 45. && ToPylon.Size() < 1000.);
        const double Rise = (StairHead - StairFoot).Dot(StairHead.GetSafeNormal());
        AddInfo(FString::Printf(TEXT("Apron steps climb %.2f m from the yard to the deck"), Rise * .01));
        TestTrue(TEXT("Steps lead up to the deck"), Rise > 0.);
    }

    // --- Preserve the session ----------------------------------------------------------------
    const FTransform PilotStart = Pilot->GetActorTransform(), ShipStart = Pilot->Ship->GetActorTransform();
    const FVector HeadingStart = Pilot->Heading;
    const double PitchStart = Pilot->Pitch;
    const bool FlyingStart = Pilot->bFlying;
    const TArray<FSurveyMark> MarksStart = Pilot->Marks;
    const int DestinationStart = Pilot->Destination;
    QuarryRouteTest::ReleaseAll(PC);
    Pilot->bFlying = false;
    Pilot->Ship->SetActorHiddenInGame(false);
    Pilot->Pitch = 0.;
    auto FaceToward = [Pilot](const FVector& From, const FVector& To)
    {
        Pilot->Heading = FVector::VectorPlaneProject(To - From, From.GetSafeNormal()).GetSafeNormal();
    };

    // --- View 1: stepping off the lift bridge onto Civic street ------------------------------------
    QuarryRouteTest::After(.1f, [=]{
        Pilot->SetActorLocation(Guide[0]);
        FaceToward(Guide[0], (Exchange->StreetPylon() + Exchange->ServicePoint()) * .5);
    });
    QuarryRouteTest::After(.7f, []{ FScreenshotRequest::RequestScreenshot(TEXT("RouteStreetExit.png"), false, false); });

    // --- First-time walk: lift terminal -> bridge -> pylon -> guide marks -> counter ----------------
    QuarryRouteTest::After(.3f, [=]{ Pilot->SetActorLocation(Port->StopEye(Street)); });
    TArray<FVector> Street1 = {Port->GetActorTransform().TransformPosition((Port->Stops()[Street].Local + FVector(0., 7., 1.75)) * 100.)};
    Street1.Append(Guide);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkRoute>(Pilot, Street1, this));
    QuarryRouteTest::After(.1f, [=, this]{
        TestTrue(TEXT("Walked from the street lift to the Exchange counter along the guide"),
            FVector::Dist(Pilot->GetActorLocation(), Exchange->ServicePoint()) < 220.);
        TestTrue(TEXT("Counter prompt reached on foot"), Pilot->TransitHint().StartsWith(TEXT("F  Chart quarry route")));
    });

    // --- Quarry: counter -> steps -> apron, then back ------------------------------------------------
    const FVector Bay = QuarryFrame.TransformPosition(FVector(-2.4, -1.2, 1.85) * 100.);
    const FVector Yard = QuarryFrame.TransformPosition(FVector(-2.4, -5.5, 1.85) * 100.);
    const FVector OnDeck = Deck.Centre + Deck.Up * 175. + Deck.Right() * 250.;
    QuarryRouteTest::After(.1f, [=]{ Pilot->SetActorLocation(Quarry->ServicePoint()); });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkRoute>(Pilot,
        TArray<FVector>{Bay, Yard, StairFoot, StairHead, OnDeck}, this));
    QuarryRouteTest::After(.1f, [=, this]{
        FHitResult Floor;
        const FVector P = Pilot->GetActorLocation(), Up = P.GetSafeNormal();
        const bool OnApron = World->LineTraceSingleByChannel(Floor, P, P - Up * 300., ECC_GameTraceChannel1)
            && Floor.GetComponent() == Quarry->ApronSurface();
        TestTrue(TEXT("Climbed the steps from the counter onto the apron"), OnApron
            && FMath::Abs((P - Deck.Centre).Dot(Deck.Up) - 175.) < 5.);
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkRoute>(Pilot,
        TArray<FVector>{StairHead, StairFoot, Yard, Bay, Quarry->ServicePoint()}, this));
    QuarryRouteTest::After(.1f, [=, this]{
        TestTrue(TEXT("Walked from the apron back to the counter"),
            FVector::Dist(Pilot->GetActorLocation(), Quarry->ServicePoint()) < 220.
            && Pilot->TransitHint().StartsWith(TEXT("F  Log basalt core")));
    });

    // --- View 2: counter aisle, without the HUD -------------------------------------------------------
    QuarryRouteTest::After(.1f, [=]{
        auto* Camera = World->SpawnActor<ACameraActor>();
        Camera->Tags.Add(TEXT("RouteWayfindingView"));
        const FVector Eye = QuarryFrame.TransformPosition(FVector(-.6, -3.4, 1.65) * 100.);
        const FVector Aim = QuarryFrame.TransformPosition(FVector(.2, 2., 1.15) * 100.);
        Camera->SetActorLocationAndRotation(Eye, FRotationMatrix::MakeFromXZ(Aim - Eye, QuarryFrame.GetUnitAxis(EAxis::Z)).Rotator());
        PC->SetViewTarget(Camera);
        PC->GetHUD()->bShowHUD = false;
    });
    QuarryRouteTest::After(.7f, []{ FScreenshotRequest::RequestScreenshot(TEXT("RouteCounterAisle.png"), false, false); });

    // --- View 3: final approach with the dispatch selected and the HUD guiding ------------------------
    QuarryRouteTest::After(.2f, [=]{
        for (TActorIterator<ACameraActor> It(World); It; ++It)
            if (It->Tags.Contains(TEXT("RouteWayfindingView"))) It->Destroy();
        PC->SetViewTarget(Pilot);
        PC->GetHUD()->bShowHUD = true;
        // Same record and source the Exchange counter writes.
        Pilot->MarkPosition(TEXT("Quarry 04 / sample counter"), Quarry->ServicePoint(), TEXT("Exchange dispatch"));
        Pilot->SetActorLocation(Pilot->ShipPosition());
        QuarryRouteTest::Key(PC, EKeys::E, true);
    });
    QuarryRouteTest::After(.2f, [=, this]{
        QuarryRouteTest::Key(PC, EKeys::E, false);
        TestTrue(TEXT("Boarded for the approach view"), Pilot->IsFlying());
        Pilot->SetActorLocation(Deck.Centre - Deck.Forward * 7500. - Deck.Right() * 1500. + Deck.Up * (3500. + SurveyHull::ShipHeight));
        FaceToward(Pilot->GetActorLocation(), Deck.Centre + Deck.Forward * 600.);
        Pilot->Pitch = -22.;
    });
    QuarryRouteTest::After(.7f, []{ FScreenshotRequest::RequestScreenshot(TEXT("RouteFinalApproach.png"), false, false); });

    // --- Restore the session ----------------------------------------------------------------------------
    QuarryRouteTest::After(.3f, [=]{
        QuarryRouteTest::ReleaseAll(PC);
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
