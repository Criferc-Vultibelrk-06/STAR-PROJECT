#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "RouteDrivers.h"

namespace DispatchLegsTest
{
// Press the transit panel button with this caption, as a mouse click would.
bool ClickPanelButton(TSharedPtr<SWidget> Root, const FString& Caption)
{
    if (!Root) return false;
    if (Root->GetType() == FName("STextBlock") && StaticCastSharedPtr<STextBlock>(Root)->GetText().ToString() == Caption)
    {
        for (TSharedPtr<SWidget> Node = Root; Node; Node = Node->GetParentWidget())
            if (Node->GetType() == FName("SButton"))
            {
                StaticCastSharedPtr<SButton>(Node)->SimulateClick();
                return true;
            }
        return false;
    }
    FChildren* Children = Root->GetChildren();
    for (int I = 0; Children && I < Children->Num(); ++I)
        if (ClickPanelButton(Children->GetChildAt(I), Caption)) return true;
    return false;
}

// Waits for a condition with a timeout, optionally tapping a key between checks.
class FWaitFor final : public IAutomationLatentCommand
{
public:
    FWaitFor(TFunction<bool()> InDone, double InLimit, FAutomationTestBase* InTest, FString InWhat,
             APlayerController* InPC = nullptr, FKey InTap = EKeys::Invalid, TFunction<bool()> InMayTap = nullptr)
        : Done(MoveTemp(InDone)), Limit(InLimit), Test(InTest), What(MoveTemp(InWhat)), PC(InPC), Tap(InTap), MayTap(MoveTemp(InMayTap)) {}
    bool Update() override
    {
        if (Started == 0.) Started = FPlatformTime::Seconds();
        if (PC && Tap.IsValid())
        {
            // Release on the frame after each press so the pawn sees a fresh key-down.
            if (PC->IsInputKeyDown(Tap)) QuarryRouteTest::Key(PC, Tap, false);
            else if (!Done() && (!MayTap || MayTap())) QuarryRouteTest::Key(PC, Tap, true);
        }
        if (Done())
        {
            if (PC && Tap.IsValid() && PC->IsInputKeyDown(Tap)) QuarryRouteTest::Key(PC, Tap, false);
            return true;
        }
        if (FPlatformTime::Seconds() - Started > Limit)
        {
            Test->AddError(TEXT("Timed out waiting for ") + What);
            if (PC && Tap.IsValid()) QuarryRouteTest::Key(PC, Tap, false);
            return true;
        }
        return false;
    }
private:
    TFunction<bool()> Done;
    double Limit;
    FAutomationTestBase* Test;
    FString What;
    APlayerController* PC;
    FKey Tap;
    TFunction<bool()> MayTap;
    double Started = 0.;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDispatchRouteLegs, "StarProject.Route.DispatchLegs",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FDispatchRouteLegs::RunTest(const FString&)
{
    using namespace QuarryRouteTest;
    using DispatchLegsTest::FWaitFor;
    // Pre-existing: OpenTransitPanel asks Slate to focus its SScrollBox, which cannot take
    // focus, and logs an error each time the lift panel opens. Not part of this route patch.
    AddExpectedError(TEXT("Attempting to focus Non-Focusable widget SScrollBox"), EAutomationExpectedErrorFlags::Contains, 0);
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
    auto Find = [Port](const TCHAR* Label){ return Port->Stops().IndexOfByPredicate([Label](const FInteriorStop& S){ return S.Label == Label; }); };
    const int Street = Port->CivicStreetStop(), Lobby = Find(TEXT("Civic station / lobby"));
    const int Arrivals = Find(TEXT("Airport / arrivals")), EastWing = Find(TEXT("East hangars / 07-12"));
    if (!TestTrue(TEXT("Route stops present"), Street != INDEX_NONE && Lobby != INDEX_NONE && Arrivals != INDEX_NONE && EastWing != INDEX_NONE))
        return false;
    const FSurveyLandingDeck Deck = Quarry->LandingDeck();
    const FTransform PortFrame = Port->GetActorTransform();
    auto PortPoint = [PortFrame](double E, double N, double Z){ return PortFrame.TransformPosition(FVector(E, N, Z) * 100.); };
    constexpr int ParkedPad = 8; // Hangar 09, east wing: away from Hangar 01
    const FVector Stand = Port->PadPosition(ParkedPad);
    const FVector ParkedShip = Stand + Stand.GetSafeNormal() * SurveyHull::ShipHeight;
    auto Leg = [Pilot]{ FSurveyRouteLeg L; Pilot->RouteLeg(L); return L; };

    // --- Preserve the session ------------------------------------------------------------------
    const FTransform PilotStart = Pilot->GetActorTransform(), ShipStart = Pilot->Ship->GetActorTransform();
    const FVector HeadingStart = Pilot->Heading;
    const double PitchStart = Pilot->Pitch;
    const bool FlyingStart = Pilot->bFlying;
    const TArray<FSurveyMark> MarksStart = Pilot->Marks;
    const int DestinationStart = Pilot->Destination;
    const FString ProfileStart = Pilot->Profile;
    const bool CheckpointStart = Pilot->bCheckpointEnabled;
    const int64 GenerationStart = Pilot->SaveGeneration;
    const float DilationStart = Port->CustomTimeDilation;
    const FString Slot = TEXT("SurveyTest_RouteLegs");
    auto ClearSlots = [Slot]{ for (int I = 0; I < 2; ++I) UGameplayStatics::DeleteGameInSlot(Slot + FString::FromInt(I), 0); };

    // --- Setup: ship parked on Hangar 09, pilot at the Exchange counter ------------------------------
    QuarryRouteTest::ReleaseAll(PC);
    Pilot->bFlying = false;
    Pilot->Ship->SetActorLocationAndRotation(ParkedShip,
        FRotationMatrix::MakeFromZX(ParkedShip.GetSafeNormal(), PortFrame.GetUnitAxis(EAxis::X)).Rotator());
    Pilot->Ship->SetActorHiddenInGame(false);
    Pilot->Pitch = 0.;
    Pilot->Heading = FVector::VectorPlaneProject(PortFrame.GetUnitAxis(EAxis::X), Exchange->ServicePoint().GetSafeNormal()).GetSafeNormal();
    Pilot->SetActorLocation(Exchange->ServicePoint());
    Pilot->Destination = 0; // Hangar 01 selected, as on a fresh profile
    FSurveyRouteLeg Before;
    TestFalse(TEXT("No route leg before a dispatch is selected"), Pilot->RouteLeg(Before));

    // --- Accept the dispatch at the counter (F) ----------------------------------------------------
    QuarryRouteTest::Key(PC, EKeys::F, true);
    QuarryRouteTest::After(.2f, [=, this]{
        QuarryRouteTest::Key(PC, EKeys::F, false);
        const FSurveyRouteLeg L = Leg();
        TestTrue(TEXT("Dispatch accepted"), Pilot->Marks.IsValidIndex(Pilot->Destination - 20)
            && Pilot->Marks[Pilot->Destination - 20].Source == TEXT("Exchange dispatch"));
        TestTrue(TEXT("Journal destination stays the quarry counter"),
            FVector::Dist(Pilot->TargetPosition(), Quarry->ServicePoint()) < 300.);
        TestEqual(TEXT("First leg: street lift toward the express"), (int)L.Leg, (int)ESurveyRouteLeg::StreetLift);
        TestTrue(TEXT("Street leg targets the Civic street lift"), L.Target.Equals(Port->StopEye(Street), 1.));
        FString Title;
        TestTrue(TEXT("HUD target follows the leg"), Pilot->GuidanceTarget(&Title).Equals(L.Target, 1.)
            && Title.Contains(TEXT("Civic street")) && Title.Contains(TEXT("Quarry 04")));
        TestTrue(TEXT("Desk prompt still leads at the counter"), Pilot->TransitHint().StartsWith(TEXT("F  Chart quarry route")));
        AddInfo(FString::Printf(TEXT("Street eye %.2f m below the lobby eye"),
            (Port->StopEye(Lobby).Size() - Port->StopEye(Street).Size()) * .01));
    });

    // --- Checkpoint before boarding: the leg is re-derived from the restored state -------------------
    QuarryRouteTest::After(.1f, [=, this]{
        ClearSlots();
        Pilot->Profile = Slot;
        Pilot->bCheckpointEnabled = true;
        Pilot->SaveGeneration = 0;
        const int Selected = Pilot->Destination;
        const int Count = Pilot->Marks.Num();
        TestTrue(TEXT("Pre-boarding checkpoint written"), Pilot->WriteCheckpoint());
        Pilot->Marks.Reset();
        Pilot->Destination = 0;
        Pilot->Ship->SetActorLocation(Port->PadPosition(0) + Port->PadPosition(0).GetSafeNormal() * SurveyHull::ShipHeight);
        FSurveyRouteLeg Cleared;
        TestFalse(TEXT("No leg without the dispatch"), Pilot->RouteLeg(Cleared));
        TestTrue(TEXT("Pre-boarding checkpoint restored"), Pilot->ContinueCheckpoint());
        TestEqual(TEXT("Dispatch record restored as the selection"), Pilot->Destination, Selected);
        TestEqual(TEXT("Journal restored"), Pilot->Marks.Num(), Count);
        TestTrue(TEXT("Ship restored on Hangar 09, not Hangar 01"), FVector::Dist(Pilot->ShipPosition(), ParkedShip) < 300.);
        TestEqual(TEXT("Restored state resumes the street-lift leg"), (int)Leg().Leg, (int)ESurveyRouteLeg::StreetLift);
        ClearSlots();
        Pilot->Profile = ProfileStart;
        Pilot->bCheckpointEnabled = CheckpointStart;
        Pilot->SaveGeneration = GenerationStart;
        Pilot->Heading = FVector::VectorPlaneProject(PortFrame.GetUnitAxis(EAxis::X), Pilot->GetActorLocation().GetSafeNormal()).GetSafeNormal();
        Pilot->Pitch = 0.;
    });

    // --- Walk out of the Exchange to the street lift (WASD) --------------------------------------------
    const FTransform Site = Exchange->GetActorTransform();
    const FVector StreetLocal = Port->Stops()[Street].Local;
    const double C = StreetLocal.X, Z = StreetLocal.Z + 1.75;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkRoute>(Pilot, TArray<FVector>{
        Site.TransformPosition(FVector(-2.1, -1., 1.85) * 100.),   // west of the centre bollard
        Site.TransformPosition(FVector(-2.1, -9., 1.85) * 100.)}, this));
    QuarryRouteTest::After(.1f, [=, this]{
        TestTrue(TEXT("Leg hint shown once out on the street"),
            Pilot->TransitHint().StartsWith(TEXT("Lift to Civic station / lobby")));
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkRoute>(Pilot, TArray<FVector>{
        PortPoint(C, StreetLocal.Y + 23., Z), PortPoint(C, StreetLocal.Y + 16., Z),
        PortPoint(C, StreetLocal.Y + 7., Z), Port->StopEye(Street)}, this));
    QuarryRouteTest::After(.1f, [=, this]{
        TestEqual(TEXT("Reached the street lift terminal"), Port->NearbyInteriorStop(Pilot->GetActorLocation()), Street);
        TestTrue(TEXT("Existing lift prompt leads at the terminal"), Pilot->TransitHint().Contains(TEXT("F  Destinations")));
        QuarryRouteTest::Key(PC, EKeys::F, true);
    });
    QuarryRouteTest::After(.2f, [=, this]{
        QuarryRouteTest::Key(PC, EKeys::F, false);
        TestTrue(TEXT("Lift destinations open"), Pilot->NavigationPanel.IsValid());
        TestTrue(TEXT("Choose Civic station / lobby"),
            DispatchLegsTest::ClickPanelButton(Pilot->NavigationPanel, Port->StopTitle(Port->Stops()[Lobby])));
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWaitFor>(
        [=]{ return Pilot->TravelTarget == INDEX_NONE && FVector::Dist(Pilot->GetActorLocation(), Port->StopEye(Lobby)) < 100.; },
        10., this, TEXT("the lift to the lobby")));
    QuarryRouteTest::After(.1f, [=, this]{
        const FSurveyRouteLeg L = Leg();
        TestEqual(TEXT("Lobby leg: walk to the express platform"), (int)L.Leg, (int)ESurveyRouteLeg::CityExpress);
        TestTrue(TEXT("Express leg targets the Civic Commons platform"), L.Target.Equals(Port->StationExit(true), 1.));
    });

    // --- Lobby to the platform (WASD), then call and board the express (T) ------------------------------
    const FVector Gate = PortFrame.InverseTransformPosition(Port->StationExit(true)) * .01;
    const FVector LobbyLocal = Port->Stops()[Lobby].Local;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkRoute>(Pilot, TArray<FVector>{
        PortPoint(Gate.X, LobbyLocal.Y, Gate.Z), Port->StationExit(true)}, this));
    QuarryRouteTest::After(.1f, [=, this]{
        TestTrue(TEXT("Existing express prompt leads on the platform"), Pilot->TransitHint().StartsWith(TEXT("MERIDIAN EXPRESS")));
        // Run the production train clock faster; calling, boarding and arrival use the normal path.
        Port->CustomTimeDilation = 40.f;
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWaitFor>(
        [=]{ return Pilot->IsOnExpress(); }, 30., this, TEXT("boarding the express"), PC, EKeys::T,
        [=]{ return !Port->IsMoving(); }));
    QuarryRouteTest::After(.3f, [=, this]{
        const FSurveyRouteLeg L = Leg();
        TestEqual(TEXT("Riding: transit leg"), (int)L.Leg, (int)ESurveyRouteLeg::InTransit);
        TestTrue(TEXT("Riding: no route hint over the express prompt"), L.Hint.IsEmpty()
            && Pilot->TransitHint().StartsWith(TEXT("MERIDIAN EXPRESS  >  Spaceport")));
        TestTrue(TEXT("Riding: HUD still points at the parked ship"), Pilot->GuidanceTarget().Equals(Pilot->ShipPosition(), 1.));
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWaitFor>(
        [=]{ return !Pilot->IsOnExpress(); }, 30., this, TEXT("arrival at the spaceport")));
    QuarryRouteTest::After(.2f, [=, this]{
        Port->CustomTimeDilation = DilationStart;
        const FSurveyRouteLeg L = Leg();
        TestTrue(TEXT("Arrived at the spaceport platform"), FVector::Dist(Pilot->GetActorLocation(), Port->StationExit(false)) < 200.);
        TestEqual(TEXT("Spaceport leg: lift to the ship's wing"), (int)L.Leg, (int)ESurveyRouteLeg::HangarLift);
        TestTrue(TEXT("Lift leg names the east wing for Hangar 09"), L.Hint.Contains(TEXT("East hangars / 07-12")));
        TestTrue(TEXT("Lift leg starts at arrivals"), L.Target.Equals(Port->StopEye(Arrivals), 1.));
    });

    // --- Platform to arrivals (WASD), lift to the east wing (F + panel) --------------------------------
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkRoute>(Pilot, TArray<FVector>{Port->StopEye(Arrivals)}, this));
    QuarryRouteTest::After(.1f, [=, this]{
        TestEqual(TEXT("Reached the arrivals lift"), Port->NearbyInteriorStop(Pilot->GetActorLocation()), Arrivals);
        QuarryRouteTest::Key(PC, EKeys::F, true);
    });
    QuarryRouteTest::After(.2f, [=, this]{
        QuarryRouteTest::Key(PC, EKeys::F, false);
        TestTrue(TEXT("Choose East hangars / 07-12"),
            DispatchLegsTest::ClickPanelButton(Pilot->NavigationPanel, Port->StopTitle(Port->Stops()[EastWing])));
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWaitFor>(
        [=]{ return Pilot->TravelTarget == INDEX_NONE && FVector::Dist(Pilot->GetActorLocation(), Port->StopEye(EastWing)) < 100.; },
        10., this, TEXT("the lift to the east wing")));
    QuarryRouteTest::After(.1f, [=, this]{
        const FSurveyRouteLeg L = Leg();
        TestEqual(TEXT("Wing hall leg: walk to the parked ship"), (int)L.Leg, (int)ESurveyRouteLeg::WalkToShip);
        TestTrue(TEXT("Ship leg targets the actual ship on Hangar 09"), L.Target.Equals(Pilot->ShipPosition(), 1.)
            && L.Label.Contains(TEXT("Hangar 09")));
    });

    // --- Wing hall to the stand (WASD), board (E) --------------------------------------------------------
    const FVector WingLocal = Port->Stops()[EastWing].Local;
    const FVector StandLocal = PortFrame.InverseTransformPosition(Stand) * .01;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkRoute>(Pilot, TArray<FVector>{
        PortPoint(StandLocal.X, WingLocal.Y, WingLocal.Z + 1.75),
        PortPoint(StandLocal.X, StandLocal.Y + 4., StandLocal.Z + 1.75)}, this));
    QuarryRouteTest::After(.1f, [=, this]{ QuarryRouteTest::Key(PC, EKeys::E, true); });
    QuarryRouteTest::After(.2f, [=, this]{
        QuarryRouteTest::Key(PC, EKeys::E, false);
        TestTrue(TEXT("Boarded the parked ship"), Pilot->IsFlying());
        const FSurveyRouteLeg L = Leg();
        TestEqual(TEXT("After boarding: quarry approach leg"), (int)L.Leg, (int)ESurveyRouteLeg::FlyToQuarry);
        TestTrue(TEXT("Approach leg targets the quarry apron"), L.Target.Equals(Deck.Centre, 1.));
        FString Title;
        Pilot->GuidanceTarget(&Title);
        TestTrue(TEXT("HUD names the apron and keeps the journal record"),
            Title.StartsWith(TEXT("Quarry 04 apron")) && Title.Contains(TEXT("Quarry 04 / sample counter")));
        int Pad = 0; double Lateral = 0.;
        TestFalse(TEXT("Hangar guidance stays off for the dispatch"), Pilot->PadGuidance(Pad, Lateral));
        // Setup: skip the 21 km cruise and start the final approach 120 m above the yard.
        Pilot->SetActorLocation(Deck.Centre - Deck.Forward * 40000. + Deck.Up * (12000. + SurveyHull::ShipHeight));
        Pilot->Heading = Deck.Forward;
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFlyAndSettle>(Pilot, Deck.Centre, 4500., this, TEXT("Apron landing")));
    QuarryRouteTest::After(.15f, [=, this]{
        FSurveySiteApproach Approach;
        TestTrue(TEXT("Touchdown on the apron"), Pilot->SiteApproach(Approach) && Approach.bTouchdown);
        QuarryRouteTest::Key(PC, EKeys::E, true);
    });
    QuarryRouteTest::After(.2f, [=, this]{
        QuarryRouteTest::Key(PC, EKeys::E, false);
        TestFalse(TEXT("Disembarked at the quarry"), Pilot->IsFlying());
        const FSurveyRouteLeg L = Leg();
        TestEqual(TEXT("After landing: walk to the sample counter"), (int)L.Leg, (int)ESurveyRouteLeg::WalkToCounter);
        TestTrue(TEXT("Counter leg targets the sample counter"), L.Target.Equals(Quarry->ServicePoint(), 1.));
        TestTrue(TEXT("Counter hint shown"), Pilot->TransitHint().StartsWith(TEXT("Walk to the sample counter")));
    });

    // --- Restore the session ----------------------------------------------------------------------------
    QuarryRouteTest::After(.1f, [=]{
        QuarryRouteTest::ReleaseAll(PC);
        Port->CustomTimeDilation = DilationStart;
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
