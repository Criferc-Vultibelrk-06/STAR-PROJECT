#pragma once
#include "Misc/AutomationTest.h"
#include "../SurveyMode.h"
#include "InputKeyEventArgs.h"

// Walk the centreline with normal movement input, independent of the heading
// inherited from a previous flight or the machine's rendering frame rate.
class FWalkThroughHall final : public IAutomationLatentCommand
{
public:
    FWalkThroughHall(ASurveyPawn* InPawn,FVector InGoal,FVector InNorth,FAutomationTestBase* InTest)
        : Pawn(InPawn),Goal(InGoal),North(InNorth),Test(InTest){}
    bool Update() override
    {
        if(Start==0.) Start=FPlatformTime::Seconds();
        auto* PC=CastChecked<APlayerController>(Pawn->GetController());
        const FVector P=Pawn->GetActorLocation();
        const FVector Delta=FVector::VectorPlaneProject(Goal-P,P.GetSafeNormal());
        const double Remaining=Delta.Dot(North);
        const FVector Aim=Delta-North*FMath::Max(0.,Remaining-250.);
        const double R=Aim.Dot(Pawn->GetActorRightVector()),F=Aim.Dot(Pawn->GetActorForwardVector());
        const bool Expired=FPlatformTime::Seconds()-Start>40.;
        const bool Done=Delta.Size()<80. || Expired;
        auto Hold=[&](FKey K,bool Wanted){
            Wanted=Wanted && !Done;
            if(PC->IsInputKeyDown(K)!=Wanted)
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Wanted?IE_Pressed:IE_Released,Wanted?1.f:0.f));
        };
        Hold(EKeys::D,R>25.);Hold(EKeys::A,R< -25.);
        Hold(EKeys::W,F>25.);Hold(EKeys::S,F< -25.);
        if(Expired)Test->AddError(FString::Printf(TEXT("Could not walk through hall, remaining %.2f metres"),Delta.Size()/100.));
        return Done;
    }
private:
    ASurveyPawn* Pawn;
    FVector Goal;
    FVector North;
    FAutomationTestBase* Test;
    double Start=0.;
};

