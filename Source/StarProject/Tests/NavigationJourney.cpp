#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveyTerrain.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "InputKeyEventArgs.h"
#include "WalkThroughHall.h"
#include "Kismet/GameplayStatics.h"

namespace
{
void Key(APlayerController* PC,FKey K,bool Down)
{
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
}
void After(float Seconds,TFunction<void()> Action)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Seconds));
}
// Drive the same keyboard controls as the pilot, measuring the selected fix each frame.
class FReturnFlight : public IAutomationLatentCommand
{
public:
    FReturnFlight(ASurveyPawn* InPilot,FAutomationTestBase* InTest,bool AssignedStand=false):Pilot(InPilot),Test(InTest),Assigned(AssignedStand){}
    bool Update() override
    {
        auto* PC=CastChecked<APlayerController>(Pilot->GetController());
        FVector Pos=Pilot->GetActorLocation(), Up=Pos.GetSafeNormal();
        FVector Delta=FVector::VectorPlaneProject(Pilot->TargetPosition()-Pos,Up);
        const double Gap=Delta.Size(), H=Pilot->SurfaceClearance()-220.;
        if(!Assigned && Gap<18000.){
            Test->TestTrue(TEXT("Returned to the named discovery within 180 m"),Pilot->Destination>=20);
            Pilot->Destination=0; Assigned=true;
        }
        if(Assigned && Gap<430.) Descending=true;
        if(Gap>650.) Descending=false;
        bool Done=Descending && Gap<450. && H<1.;
        bool Timeout=FPlatformTime::Seconds()-Started>100.;
        const double F=Delta.Dot(Pilot->GetActorForwardVector()),R=Delta.Dot(Pilot->GetActorRightVector());
        auto Set=[&](FKey K,bool Desired){
            bool On=Desired && !Done && !Timeout;
            if(PC->IsInputKeyDown(K)!=On) Key(PC,K,On);
        };
        Set(EKeys::W,!Descending && F>160.);Set(EKeys::S,!Descending && F< -160.);
        Set(EKeys::D,!Descending && R>160.);Set(EKeys::A,!Descending && R< -160.);
        Set(EKeys::LeftControl,Descending);
        Set(EKeys::LeftShift,Gap>22000. || (Descending && H>4000.));
        Set(EKeys::LeftAlt,Gap<1000. && (!Descending || H<450.));
        if(Timeout) Test->AddError(FString::Printf(TEXT("Return timed out: distance %.1f m, clearance %.1f m"),Gap/100.,H/100.));
        if(Done) Test->AddInfo(TEXT("Aligned with the assigned 01 pad and touched down using flight controls"));
        return Done || Timeout;
    }
private:
    ASurveyPawn* Pilot;
    FAutomationTestBase* Test;
    bool Assigned=false,Descending=false;
    double Started=FPlatformTime::Seconds();
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNavigationJourney,"StarProject.Flight.NavigationJourney",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FNavigationJourney::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();
    auto* PC=W->GetFirstPlayerController();
    auto* P=CastChecked<ASurveyPawn>(PC->GetPawn());
    auto* Port=*TActorIterator<ASurveyPort>(W);
    P->SetActorLocation(P->ShipPosition());
    TestFalse(TEXT("Out-of-range coordinate rejected"),P->EnterCoordinates(TEXT("Invalid"),TEXT("-90.1"),TEXT("0")));
    TestTrue(TEXT("Plot custom geographic fix"),P->EnterCoordinates(TEXT("Arctic"),TEXT("74"),TEXT("-152")));
    TestTrue(TEXT("Latitude round trips"),FMath::IsNearlyEqual(P->TargetPosition().GetSafeNormal().Z,FMath::Sin(FMath::DegreesToRadians(74.)),1.e-8));
    for(int I=0;I<Port->HangarCount;++I){
        P->Destination=I==0?0:I+1;
        TestTrue(TEXT("Selectable stand matches geometry"),P->TargetPosition().Equals(Port->PadPosition(I),.01));
    }
    Key(PC,EKeys::N,true);
    After(.18f,[=,this]{Key(PC,EKeys::N,false);TestTrue(TEXT("Navigation book takes pointer focus"),PC->bShowMouseCursor);P->CloseNavigation();Key(PC,EKeys::R,true);});
    After(.18f,[=,this]{Key(PC,EKeys::R,false);TestTrue(TEXT("On-foot scan selected contact"),P->Marks.Num()>=2);Key(PC,EKeys::E,true);});
    After(.2f,[=,this]{Key(PC,EKeys::E,false);TestTrue(TEXT("Boarded ship"),P->IsFlying());TestTrue(TEXT("Ship scanner acquires airport"),P->Scan());
        Key(PC,EKeys::M,true);});
    After(.2f,[=,this]{Key(PC,EKeys::M,false);
        TestTrue(TEXT("Name the current-position waypoint"),P->RenameSelected(TEXT("Return stand")));
        P->Destination=1;const FVector City=P->TargetPosition();
        P->SetActorLocation(City.GetSafeNormal()*(City.Size()+130000.));
        P->Destination=20+P->Marks.Num()-1;
        TestTrue(TEXT("Start over city at least ten kilometres from recorded fix"),FVector::Dist(P->GetActorLocation(),P->TargetPosition())>1000000.);
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FReturnFlight>(P,this));
    After(.15f,[=]{Key(PC,EKeys::E,true);});
    After(.2f,[=,this]{Key(PC,EKeys::E,false);TestFalse(TEXT("Disembarked on assigned stand"),P->IsFlying());
        TestTrue(TEXT("Ship rests on assigned pad"),FVector::Dist(P->ShipPosition(),Port->PadPosition(0))<600.);});
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHangarArrival,"StarProject.Flight.HangarArrival",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHangarArrival::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();auto* PC=W->GetFirstPlayerController();
    auto* P=CastChecked<ASurveyPawn>(PC->GetPawn());auto* Port=*TActorIterator<ASurveyPort>(W);
    P->SetActorLocation(P->ShipPosition());Key(PC,EKeys::E,true);
    After(.2f,[=,this]{
        Key(PC,EKeys::E,false);TestTrue(TEXT("Pilot boarded for inbound flight"),P->IsFlying());
        P->Destination=0;
        const FVector Outside=Port->GetActorTransform().TransformPosition(FVector(Port->CityStation+6200.,170.,1600.)*100.);
        P->SetActorLocation(Outside);
        TestTrue(TEXT("Hangar 01 assigned from outside city"),P->TargetPosition().Equals(Port->PadPosition(0),1.) &&
            FVector::Dist(Outside,P->TargetPosition())>2000000.);
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FReturnFlight>(P,this,true));
    After(.15f,[=,this]{
        int Pad=0;double Lateral=0.;
        TestTrue(TEXT("Arrival guidance identifies touchdown on 01"),P->PadGuidance(Pad,Lateral) && Pad==1 && Lateral<5. && P->SurfaceClearance()<=222.);
        Key(PC,EKeys::E,true);
    });
    After(.15f,[=,this]{Key(PC,EKeys::E,false);TestFalse(TEXT("Pilot disembarks at 01"),P->IsFlying());});
    const FVector North=Port->GetActorTransform().GetUnitAxis(EAxis::Y);
    const FVector Hall=Port->PadPosition(0)+North*6100.+Port->GetActorUpVector()*175.;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkThroughHall>(P,Hall,North,this));
    After(.15f,[=,this]{
        TestTrue(TEXT("Pilot walks through hangar 01 into passenger hall"),!P->IsFlying() && FVector::Dist(P->GetActorLocation(),Hall)<100.);
        P->SetActorLocation(Port->PadPosition(0)+Port->GetActorUpVector()*175.);
    });
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointRestart,"StarProject.Journal.ProcessRestart",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FCheckpointRestart::RunTest(const FString&)
{
    FString Phase,Site,Profile;
    if(!FParse::Value(FCommandLine::Get(),TEXT("SurveyCheckpointPhase="),Phase)) {AddInfo(TEXT("Cross-process case requires a phase and isolated profile"));return true;}
    if(!FParse::Value(FCommandLine::Get(),TEXT("SurveyCheckpointCase="),Site) || !FParse::Value(FCommandLine::Get(),TEXT("SurveyTestProfile="),Profile)) return false;
    auto* W=GEngine->GameViewport->GetWorld();auto* PC=W->GetFirstPlayerController();
    auto* P=CastChecked<ASurveyPawn>(PC->GetPawn());
    const bool Orbit=Site==TEXT("Orbit"),Airport=Site==TEXT("Port");
    const FVector N=FVector(.87,.45,-.2).GetSafeNormal();
    const FVector Expected=Airport?(*TActorIterator<ASurveyPort>(W))->PadPosition(0):N*(SurveyTerrain::GroundRadius(N)+(Orbit?4200000.:175.));
    const FString Name=TEXT("Survey ")+Site;
    if(Phase==TEXT("Write")){
        if(Orbit){P->SetActorLocation(P->ShipPosition());Key(PC,EKeys::E,true);}
        After(.25f,[=,this]{Key(PC,EKeys::E,false);P->SetActorLocation(Expected+Expected.GetSafeNormal()*(Airport?175.:0.));TestEqual(TEXT("Initial travel mode"),P->IsFlying(),Orbit);});
        After(.25f,[=,this]{TestTrue(TEXT("Mark the site"),P->MarkPosition(Name,P->GetActorLocation(),TEXT("")));
            TestTrue(TEXT("Manual checkpoint"),P->WriteCheckpoint());
            TestTrue(TEXT("Edit journal immediately before exit"),P->RenameSelected(Name+TEXT(" final")));
            // Quit through the same action exposed in the navigation book, after the test report is flushed.
            FTimerHandle QuitTimer;
            P->GetWorld()->GetTimerManager().SetTimer(QuitTimer,[P]{P->SaveAndQuit();},1.f,false);});
    }else{
        TestEqual(TEXT("Restored travel mode"),P->IsFlying(),Orbit);
        TestTrue(TEXT("Restored pilot within four metres"),FVector::Dist(P->GetActorLocation(),Expected)<400.);
        TestTrue(TEXT("Restored pilot above support"),P->SurfaceClearance()>170.);
        TestEqual(TEXT("Restored active waypoint including unsaved pre-exit rename"),P->TargetLabel(P->Destination),Name+TEXT(" final"));
        TestTrue(TEXT("Waypoint still resolves to original site"),FVector::Dist(P->TargetPosition(),Expected)<400.);
        const FVector Vessel=Orbit?Expected:(*TActorIterator<ASurveyPort>(W))->PadPosition(0);
        TestTrue(TEXT("Recovered parked or airborne ship"),FVector::Dist(P->ShipPosition(),Vessel)<1100.);
        if(Site==TEXT("Field")){
            const FString Base=TEXT("SurveyTest_")+Profile;
            int Latest=0;int64 Generation=0;
            for(int I=0;I<2;++I){
                if(auto* S=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromSlot(Base+FString::FromInt(I),0));S && S->Generation>Generation){Latest=I;Generation=S->Generation;}
            }
            auto* Revised=CastChecked<USurveyJournal>(UGameplayStatics::LoadGameFromSlot(Base+FString::FromInt(Latest),0));
            Revised->Pilot.Height=-3000.; // Previous terrain put the pilot below the current surface.
            Revised->Generation=Generation+1;
            TestTrue(TEXT("Prepare buried checkpoint"),UGameplayStatics::SaveGameToSlot(Revised,Base+FString::FromInt(1-Latest),0));
            TestTrue(TEXT("Restore revised terrain"),P->ContinueCheckpoint());
            TestTrue(TEXT("Pilot stands on current terrain"),FMath::IsNearlyEqual(P->SurfaceClearance(),175.,2.));
            Revised->Version=-1;
            UGameplayStatics::SaveGameToSlot(Revised,Base+FString::FromInt(1-Latest),0);
            TestTrue(TEXT("Recover previous valid generation"),P->ContinueCheckpoint());
            TestEqual(TEXT("Recovered waypoint"),P->TargetLabel(P->Destination),Name+TEXT(" final"));
        }
    }
    return true;
}
#endif
