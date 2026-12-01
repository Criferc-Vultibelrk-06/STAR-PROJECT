#include "SurveyRoute.h"
#include "SurveyMode.h"
#include "SurveySettlement.h"
#include "SurveyPort.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"

namespace SurveyRouteLegs
{
// Source string written by ASurveyPawn::UseSurveyDesk at the Exchange counter.
const TCHAR* const DispatchSource = TEXT("Exchange dispatch");
constexpr double CounterReach = 40000.;  // on foot within 400 m of the quarry counter
constexpr double ShipReach = 25000.;     // walk straight to a ship within 250 m...
constexpr double ShipLevel = 3000.;      // ...on roughly the same level
constexpr double PadMatch = 4000.;       // a ship within 40 m of a stand is "at" that hangar
constexpr double LevelBand = 500.;       // eye heights within 5 m share a floor
constexpr double LobbyReach = 30000.;    // the lobby level reaches the express platform
constexpr double StreetReach = 60000.;   // street blocks served by the Civic street lift
constexpr double LiftReach = 30000.;     // spaceport halls served by an airport lift

double GapAcross(const FVector& A, const FVector& B)
{
    return FVector::VectorPlaneProject(A - B, A.GetSafeNormal()).Size();
}
double GapRise(const FVector& A, const FVector& B)
{
    return FMath::Abs((A - B).Dot(A.GetSafeNormal()));
}
int FindStop(const ASurveyPort& Port, const TCHAR* Label)
{
    return Port.Stops().IndexOfByPredicate([Label](const FInteriorStop& S){ return S.Label == Label; });
}
}

bool ASurveyPawn::RouteLeg(FSurveyRouteLeg& Out) const
{
    using namespace SurveyRouteLegs;
    Out = FSurveyRouteLeg();
    if (!Quarry || !IsValid(Ship) || !Marks.IsValidIndex(Destination - 20)
        || Marks[Destination - 20].Source != DispatchSource)
        return false;
    auto Set = [&Out](ESurveyRouteLeg Leg, const FVector& Target, FString Label, FString Hint)
    {
        Out.Leg = Leg; Out.Target = Target; Out.Label = MoveTemp(Label); Out.Hint = MoveTemp(Hint);
        return true;
    };
    const FVector P = GetActorLocation(), ShipAt = ShipPosition();
    if (bFlying)
        return Set(ESurveyRouteLeg::FlyToQuarry,
            Quarry->HasLandingDeck() ? Quarry->LandingDeck().Centre : Quarry->ServicePoint(),
            TEXT("Quarry 04 apron"), FString());
    if (GapAcross(P, Quarry->ServicePoint()) < CounterReach)
        return Set(ESurveyRouteLeg::WalkToCounter, Quarry->ServicePoint(), TEXT("Quarry 04 sample counter"),
            TEXT("Walk to the sample counter  /  F to log the core"));

    int Pad = INDEX_NONE;
    if (Port)
        for (int I = 0; I < ASurveyPort::HangarCount; ++I)
            if (FVector::Dist(ShipAt, Port->PadPosition(I) + Port->PadPosition(I).GetSafeNormal() * SurveyHull::ShipHeight) < PadMatch)
                Pad = I;
    const FString ShipLabel = Pad != INDEX_NONE ? FString::Printf(TEXT("Your ship  /  Hangar %02d"), Pad + 1) : FString(TEXT("Your ship"));
    if (bRiding || TravelTarget != INDEX_NONE)
        return Set(ESurveyRouteLeg::InTransit, ShipAt, ShipLabel, FString());
    const FString Board = TEXT("Walk to your ship  /  E to board");
    if (!Port || (GapAcross(P, ShipAt) < ShipReach && GapRise(P, ShipAt) < ShipLevel))
        return Set(ESurveyRouteLeg::WalkToShip, ShipAt, ShipLabel, Board);

    // The express divides the port: which platform is nearer to the pilot and to the ship?
    const FVector CityGate = Port->StationExit(true), AirGate = Port->StationExit(false);
    const bool PilotCity = FVector::DistSquared(P, CityGate) < FVector::DistSquared(P, AirGate);
    const bool ShipCity = FVector::DistSquared(ShipAt, CityGate) < FVector::DistSquared(ShipAt, AirGate);
    if (PilotCity && !ShipCity)
    {
        const FString Express = TEXT("Meridian Express to the spaceport  /  T on the platform");
        const int Lobby = FindStop(*Port, TEXT("Civic station / lobby")), Street = Port->CivicStreetStop();
        const bool LobbyLevel = Lobby != INDEX_NONE && GapRise(P, Port->StopEye(Lobby)) < LevelBand
            && GapAcross(P, CityGate) < LobbyReach;
        if (!LobbyLevel && Street != INDEX_NONE && GapAcross(P, Port->StopEye(Street)) < StreetReach
            && GapRise(P, Port->StopEye(Street)) < GapRise(P, Port->StopEye(Lobby != INDEX_NONE ? Lobby : Street)))
            return Set(ESurveyRouteLeg::StreetLift, Port->StopEye(Street), TEXT("Lift  /  Civic street entrance"),
                TEXT("Lift to Civic station / lobby  /  F at the terminal"));
        return Set(ESurveyRouteLeg::CityExpress, CityGate, TEXT("Meridian Express  /  Civic Commons platform"), Express);
    }
    if (!PilotCity && ShipCity)
        return Set(ESurveyRouteLeg::AirportExpress, AirGate, TEXT("Meridian Express  /  Spaceport platform"),
            TEXT("Meridian Express to Civic Commons  /  T on the platform"));
    if (!PilotCity && Pad != INDEX_NONE)
    {
        // The airport lifts join the arrivals hall to both hangar wings.
        const TCHAR* WingName = Pad < 6 ? TEXT("West hangars / 01-06") : TEXT("East hangars / 07-12");
        const int Wing = FindStop(*Port, WingName);
        const int Arrivals = FindStop(*Port, TEXT("Airport / arrivals"));
        if (Wing != INDEX_NONE && Arrivals != INDEX_NONE)
        {
            // Already in the ship's wing hall: walk on to the stand.
            if (GapAcross(P, Port->StopEye(Wing)) < LiftReach && GapRise(P, Port->StopEye(Wing)) < ShipLevel)
                return Set(ESurveyRouteLeg::WalkToShip, ShipAt, ShipLabel, Board);
            // Otherwise use the nearest airport lift terminal that is not the ship's own wing.
            int From = Arrivals;
            double Best = GapAcross(P, Port->StopEye(Arrivals));
            for (int I = 0; I < Port->Stops().Num(); ++I)
                if (I != Wing && Port->Stops()[I].Network == Port->Stops()[Arrivals].Network)
                    if (const double D = GapAcross(P, Port->StopEye(I)); D < Best) { Best = D; From = I; }
            return Set(ESurveyRouteLeg::HangarLift, Port->StopEye(From), TEXT("Lift  /  ") + Port->Stops()[From].Label,
                FString::Printf(TEXT("Lift to %s  /  F at the terminal"), WingName));
        }
    }
    return Set(ESurveyRouteLeg::WalkToShip, ShipAt, ShipLabel, Board);
}

FVector ASurveyPawn::GuidanceTarget(FString* Label) const
{
    FSurveyRouteLeg Leg;
    if (RouteLeg(Leg))
    {
        if (Label) *Label = Leg.Label + TEXT("   >   ") + TargetLabel(Destination);
        return Leg.Target;
    }
    if (Label) *Label = TargetLabel(Destination);
    return TargetPosition();
}

bool ASurveyPawn::SiteApproach(FSurveySiteApproach& Out) const
{
    Out = FSurveySiteApproach();
    if (!bFlying) return false;
    const FVector P = GetActorLocation();
    for (const ASurveySettlement* Site : {Exchange.Get(), Quarry.Get()})
    {
        if (!Site || !Site->HasLandingDeck()) continue;
        const FSurveyLandingDeck Deck = Site->LandingDeck();
        // Only while the selected waypoint belongs to this site, such as the dispatch
        // to its sample counter or a core logged there. The destination is only read.
        if (FVector::Dist(TargetPosition(), Deck.Centre) > 15000.) continue;
        const FVector Local = Deck.ToDeck(P);
        const double Lateral = FVector2D(Local.X, Local.Y).Size();
        if (Lateral > Deck.ApproachRadius) continue;
        Out.Site = Site;
        Out.Deck = Deck;
        Out.Lateral = Lateral * .01;
        Out.Height = (Local.Z - SurveyHull::ShipHeight) * .01;
        // Settled on some support within the pawn's own disembark tolerance...
        Out.bResting = SurfaceClearance() <= SurveyHull::ShipHeight + SurveyHull::ContactTolerance
            && FMath::Abs(VerticalSpeed) < .5;
        // ...and that support is this apron under every leg, not rock or terrain beside it.
        Out.bTouchdown = Out.bResting && Site->SupportsShip(GetActorTransform());
        const double Gate = Deck.GateHeight * .01;
        Out.GateHeight = Lateral > Deck.CaptureRadius
            ? FMath::Clamp(Gate + Out.Lateral * .1, Gate, 250.)
            : FMath::Clamp(Out.Height * .5, 2., Gate);
        return true;
    }
    return false;
}

void ASurveyHUD::DrawSiteApproach(const ASurveyPawn& Pilot, const FSurveySiteApproach& Site)
{
    const FLinearColor Cyan(.38f, .91f, .97f), Amber(1.f, .72f, .28f), Shade(.015f, .03f, .05f, .83f);
    const FSurveyLandingDeck& Deck = Site.Deck;
    const double CentreLimit = FMath::Min(Deck.HalfLength, Deck.HalfWidth) * .01 - 3.;
    const FString State =
        Site.bTouchdown ? FString(TEXT("Touchdown  /  E to exit")) :
        Site.bResting ? FString(TEXT("Not on apron  /  Space to lift, then re-centre")) :
        Site.Lateral > Deck.CaptureRadius * .01
            ? FString::Printf(TEXT("Approach above %.0f m  /  follow the gate"), Deck.GateHeight * .01) :
        Site.Lateral > CentreLimit ? FString(TEXT("Centre over the touchdown box")) :
        Pilot.VerticalSpeed < -5. ? FString(TEXT("Hold Alt for precision descent")) :
        FString(TEXT("Aligned  /  Alt + Ctrl to descend"));
    const bool Warning = Site.bResting && !Site.bTouchdown;
    DrawRect(Shade, 20, 126, 640, 40);
    DrawText(FString::Printf(TEXT("%s   |   Offset %.1f m   |   Height %.1f m   |   %s"),
        *Deck.Label, Site.Lateral, Site.Height, *State), Warning ? Amber : Cyan, 32, 134);

    const FVector Eye = Pilot.Camera->GetComponentLocation(), Look = Pilot.Camera->GetForwardVector();
    const float W = Canvas->ClipX, H = Canvas->ClipY;
    auto OnScreen = [&](const FVector& World, FVector& Pixel)
    {
        if ((World - Eye).Dot(Look) <= 0.) return false;
        Pixel = Project(World);
        return true;
    };
    // Outline the deck itself on final approach so the pilot reads its extent, not just a point.
    if (Site.Lateral < 300.)
    {
        const FVector F = Deck.Forward * Deck.HalfLength, R = Deck.Right() * Deck.HalfWidth;
        const FVector Corners[4] = {Deck.Centre + F + R, Deck.Centre + F - R, Deck.Centre - F - R, Deck.Centre - F + R};
        FVector Pixels[4];
        bool Visible = true;
        for (int I = 0; I < 4 && Visible; ++I) Visible = OnScreen(Corners[I], Pixels[I]);
        if (Visible)
            for (int I = 0; I < 4; ++I)
                DrawLine(Pixels[I].X, Pixels[I].Y, Pixels[(I+1)%4].X, Pixels[(I+1)%4].Y,
                    Site.bTouchdown ? Cyan : Amber, 1.5f);
    }
    if (Site.bTouchdown || Site.bResting) return;
    // Same bracket gate as the hangar approach, standing on the deck's own vertical.
    FVector Pixel;
    const FVector Gate = Deck.Centre + Deck.Up * Site.GateHeight * 100.;
    if (OnScreen(Gate, Pixel) && Pixel.X > 45 && Pixel.X < W - 95 && Pixel.Y > 80 && Pixel.Y < H - 85)
    {
        const float X = Pixel.X, Y = Pixel.Y;
        for (int Side : {-1, 1})
        {
            DrawLine(X + Side*19, Y - 11, X + Side*19, Y + 11, Cyan, 2);
            DrawLine(X + Side*19, Y - 11, X + Side*11, Y - 11, Cyan, 2);
            DrawLine(X + Side*19, Y + 11, X + Side*11, Y + 11, Cyan, 2);
        }
        DrawText(FString::Printf(TEXT("APRON / %.0f m"), Site.GateHeight), Cyan, X + 24, Y - 9);
    }
}
