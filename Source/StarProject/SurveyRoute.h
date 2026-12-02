#pragma once

#include "CoreMinimal.h"

class ASurveySettlement;

// A level landing surface described in its owner's frame, independent of the
// numbered spaceport hangars. Positions are world centimetres at query time.
struct FSurveyLandingDeck
{
    FString Label;
    FVector Centre = FVector::ZeroVector;   // top of the deck
    FVector Up = FVector::ZAxisVector;      // deck normal, radial at the centre
    FVector Forward = FVector::XAxisVector; // site east projected onto the deck
    double HalfLength = 0.;                 // along Forward
    double HalfWidth = 0.;                  // along Right
    double GateHeight = 0.;                 // minimum height while outside the capture ring
    double CaptureRadius = 0.;              // inside this the gate follows the descent
    double ApproachRadius = 0.;             // guidance shown within this horizontal range

    FVector Right() const { return FVector::CrossProduct(Up, Forward); }
    // Along, across and height above the deck top, all in centimetres.
    FVector ToDeck(const FVector& World) const
    {
        const FVector D = World - Centre;
        return FVector(D.Dot(Forward), D.Dot(Right()), D.Dot(Up));
    }
    bool Covers(const FVector& World, double Inset = 0.) const
    {
        const FVector L = ToDeck(World);
        return FMath::Abs(L.X) <= HalfLength - Inset && FMath::Abs(L.Y) <= HalfWidth - Inset;
    }
};

namespace SurveyHull
{
// Ship origin to the base of each landing leg, matching the hull model built in
// ASurveyPawn::BeginPlay (legs at X -145/165, Y +-86, 180 cm tall centred at Z -130).
constexpr double ShipHeight = 220.;
const FVector SkidFeet[4] = {
    FVector(-145., -86., -ShipHeight), FVector(-145., 86., -ShipHeight),
    FVector(165., -86., -ShipHeight), FVector(165., 86., -ShipHeight)};
// Matches the pawn's existing disembark tolerance above support.
constexpr double ContactTolerance = 35.;
}

// The current step of a field dispatch, derived each frame from the selected
// journal record and the pilot, ship and transit state. It is only a HUD target:
// the saved destination stays the journal record.
enum class ESurveyRouteLeg : uint8
{
    None,
    StreetLift,     // Civic street -> lift to the station lobby
    CityExpress,    // lobby level -> express platform at Civic Commons
    AirportExpress, // spaceport side -> express to Civic Commons (ship parked in the city)
    InTransit,      // riding the express or a lift: existing transit prompts lead
    HangarLift,     // spaceport -> lift to the wing that holds the ship
    WalkToShip,
    FlyToQuarry,
    WalkToCounter,
};

struct FSurveyRouteLeg
{
    ESurveyRouteLeg Leg = ESurveyRouteLeg::None;
    FVector Target = FVector::ZeroVector;
    FString Label;  // HUD title for the leg target
    FString Hint;   // bottom-line instruction; empty while other prompts lead
};

// Landing guidance for an authored field site, read alongside PadGuidance.
struct FSurveySiteApproach
{
    const ASurveySettlement* Site = nullptr;
    FSurveyLandingDeck Deck;
    double Lateral = 0.;    // metres from the deck centre, in the deck plane
    double Height = 0.;     // metres from the hull's leg bases to the deck top
    double GateHeight = 0.; // metres above the deck for the current approach marker
    bool bResting = false;  // the hull is supported, on the apron or not
    bool bTouchdown = false;// all four legs on the apron and settled
};
