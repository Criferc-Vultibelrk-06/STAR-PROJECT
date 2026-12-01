#pragma once
// Keyboard-driven flight and walking for the field-route tests. A named namespace,
// since test files share unity translation units with other tests.
#include "Misc/AutomationTest.h"
#include "../SurveyMode.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

namespace QuarryRouteTest
{
inline void Key(APlayerController* PC, FKey K, bool Down)
{
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f));
}
inline void After(float Seconds, TFunction<void()> Action)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action), Seconds));
}
inline void Hold(APlayerController* PC, FKey K, bool Wanted)
{
    if (PC->IsInputKeyDown(K) != Wanted) Key(PC, K, Wanted);
}
inline void ReleaseAll(APlayerController* PC)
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

// Walks through waypoints: turns the view toward each one, then holds W.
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
        const bool Timeout = FPlatformTime::Seconds() - LegStart > 60.;
        const bool Active = !Done && !Timeout;
        // Turn toward the waypoint as mouse-look would (at most 240 deg/s), then walk
        // forward, so each leg follows the straight corridor between waypoints.
        const FVector Up = P.GetSafeNormal();
        const FVector Want = Delta.GetSafeNormal();
        const FVector Have = FVector::VectorPlaneProject(Pilot->Heading, Up).GetSafeNormal();
        const double Error = FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(Have, Want).Dot(Up), Have.Dot(Want)));
        const double Step = FMath::Clamp(Error, -240. * Pilot->GetWorld()->GetDeltaSeconds(), 240. * Pilot->GetWorld()->GetDeltaSeconds());
        if (Active && !Want.IsNearlyZero()) Pilot->Heading = Have.RotateAngleAxis(Step, Up);
        Hold(PC, EKeys::W, Active && FMath::Abs(Error) < 12.);
        Hold(PC, EKeys::S, false);
        Hold(PC, EKeys::D, false);
        Hold(PC, EKeys::A, false);
        if (Timeout)
        {
            // Name whatever the walking capsule meets on the way to the waypoint.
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
