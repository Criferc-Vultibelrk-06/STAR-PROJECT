#include "SurveyRoute.h"
#include "SurveyMode.h"
#include "SurveySettlement.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"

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
