// Local QA instrumentation: reads public state and operates the player's keyboard
// and actual Slate lift buttons. No production source, checkpoint writer, clock,
// pawn transform, ship transform, destination or station state is changed here.
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace FreshRouteQA
{
struct FAction
{
    FString Name;
    TFunction<bool(double)> Tick;
    double Timeout;
    FString Screenshot;
};

TSharedPtr<SWidget> FindText(const TSharedRef<SWidget>& Node, const FString& Label)
{
    if (Node->GetType() == "STextBlock" && StaticCastSharedRef<STextBlock>(Node)->GetText().ToString() == Label)
        return Node;
    FChildren* Children = Node->GetChildren();
    for (int32 I = 0; I < Children->Num(); ++I)
        if (auto Found = FindText(Children->GetChildAt(I), Label))
            return Found;
    return nullptr;
}

class FJourney final : public IAutomationLatentCommand
{
public:
    FJourney(FAutomationTestBase* InTest, UWorld* InWorld)
        : Test(InTest), World(InWorld), PC(World->GetFirstPlayerController()),
          Pilot(CastChecked<ASurveyPawn>(PC->GetPawn())), Port(*TActorIterator<ASurveyPort>(World))
    {
        for (TActorIterator<ASurveySettlement> It(World); It; ++It)
            (It->IsQuarry() ? Quarry : Exchange) = *It;
    }
    void Key(FKey K, bool On)
    {
        if (Held.Contains(K) == On) return;
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, On ? IE_Pressed : IE_Released, On ? 1.f : 0.f));
        if (On) Held.Add(K); else Held.Remove(K);
    }
    void Release()
    {
        for (FKey K : Held.Array()) Key(K, false);
    }
    bool Update() override
    {
        if (Index >= Steps.Num()) return true;
        const double Now = World->GetTimeSeconds();
        auto& Step = Steps[Index];
        if (Started < 0.)
        {
            Test->AddInfo(TEXT("Begin: ") + Step.Name);
            UE_LOG(LogTemp, Display, TEXT("FreshRouteQA BEGIN %d %s"), Index, *Step.Name);
            Started = Now;
        }
        const double Elapsed = Now - Started;
        if (Step.Tick(Elapsed))
        {
            Release();
            const FVector Local = Port->GetActorTransform().InverseTransformPosition(Pilot->GetActorLocation()) / 100.;
            FString LegText = TEXT("no active dispatch");
            FSurveyRouteLeg Leg;
            if (Pilot->RouteLeg(Leg)) LegText = Leg.Label;
            const FString Report = FString::Printf(TEXT("%s at %.1f s; port-local metres %s; flight=%d, marks=%d, selected=%s, guidance=%s"),
                *Step.Name, Now, *Local.ToCompactString(), Pilot->IsFlying(), Pilot->Marks.Num(),
                *Pilot->TargetLabel(Pilot->Destination), *LegText);
            UE_LOG(LogTemp, Display, TEXT("FreshRouteQA PASS %d %s"), Index, *Report);
            Test->AddInfo(Report);
            if (!Step.Screenshot.IsEmpty())
                FScreenshotRequest::RequestScreenshot(Step.Screenshot + TEXT(".png"), false, false);
            ++Index;
            Started = -1.;
        }
        else if (Elapsed > Step.Timeout)
        {
            Release();
            const FVector P = Pilot->GetActorLocation(), Up = P.GetSafeNormal();
            FHitResult Hit, Floor;
            World->LineTraceSingleByChannel(Floor,P,P-Up*320.,ECC_GameTraceChannel1);
            const FVector Delta = FVector::VectorPlaneProject(LastGoal-P,Up).GetClampedToMaxSize(140.);
            World->SweepSingleByChannel(Hit,P-Up*66.,P-Up*66.+Delta,FQuat::FindBetweenNormals(FVector::ZAxisVector,Up),
                ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(32.,75.));
            Test->AddError(FString::Printf(TEXT("FreshRouteQA stalled at %s after %.1f game seconds. Port metres=%s remaining horizontal %.1f m, obstruction=%s, floor=%s, notice=%s"),
                *Step.Name, Elapsed, *(Port->GetActorTransform().InverseTransformPosition(P)/100.).ToCompactString(),
                .01*FVector::VectorPlaneProject(LastGoal-P,Up).Size(), *GetNameSafe(Hit.GetComponent()), *GetNameSafe(Floor.GetComponent()), *Pilot->Notice));
            FScreenshotRequest::RequestScreenshot(TEXT("FreshRouteStall.png"), false, false);
            return true;
        }
        return false;
    }
    void Add(FString Name, TFunction<bool(double)> Fn, double Deadline = 5., FString Screenshot = {})
    {
        Steps.Add({MoveTemp(Name),MoveTemp(Fn),Deadline,MoveTemp(Screenshot)});
    }
    void Tap(FKey K, FString Name)
    {
        Add(Name, [this,K](double T){Key(K,T < .25); return T >= .35;});
    }
    void Walk(FString Name, FVector Goal, double Tol = 70., FString Pic = {})
    {
        Add(MoveTemp(Name), [this,Goal,Tol](double)
        {
            LastGoal = Goal;
            const FVector P = Pilot->GetActorLocation();
            const FVector D = FVector::VectorPlaneProject(Goal-P,P.GetSafeNormal());
            if (D.Size() < Tol) return true;
            Steer(D, FMath::Min(Tol * .4, 25.));
            return false;
        }, 170., MoveTemp(Pic));
    }
    void Steer(const FVector& D, double Deadband)
    {
        const double F = D.Dot(Pilot->GetActorForwardVector()), R = D.Dot(Pilot->GetActorRightVector());
        Key(EKeys::W,F>Deadband); Key(EKeys::S,F < -Deadband);
        Key(EKeys::D,R>Deadband); Key(EKeys::A,R < -Deadband);
    }
    int Stop(const TCHAR* Name) const
    {
        return Port->Stops().IndexOfByPredicate([&](const FInteriorStop& S){return S.Label==Name;});
    }
    void Lift(int From, int To)
    {
        Add(TEXT("Reached lift kiosk: ") + Port->Stops()[From].Label, [this,From](double){
            return Port->NearbyInteriorStop(Pilot->GetActorLocation()) == From;});
        Tap(EKeys::F,TEXT("Open lift panel with F"));
        Add(TEXT("Choose lift button: ") + Port->Stops()[To].Label, [this,To](double){
            if (!PC->bShowMouseCursor || !GEngine->GameViewport->GetWindow()) return false;
            auto Child = FindText(GEngine->GameViewport->GetWindow().ToSharedRef(),ASurveyPort::StopTitle(Port->Stops()[To]));
            for (auto Node = Child; Node; Node=Node->GetParentWidget())
                if (Node->GetType()=="SButton") {StaticCastSharedPtr<SButton>(Node)->SimulateClick(); return true;}
            return false;
        });
        Add(TEXT("Arrive by lift: ") + Port->Stops()[To].Label, [this,To](double){
            return FVector::Dist(Pilot->GetActorLocation(),Port->StopEye(To)) < 160.;},8.);
    }
    void Ride(bool ToCity)
    {
        // On process restart the train starts at its home station. Calling from
        // the city legitimately sends an empty train first; press T again on arrival.
        Add(ToCity?TEXT("Board live express at spaceport"):TEXT("Call and board live express at Civic Commons"),
            [this,ToCity](double T){
                if (Pilot->IsOnExpress()) return true;
                if (Port->IsMoving()) {Key(EKeys::T,false); return false;}
                if (Port->NearbyStation(Pilot->GetActorLocation()) != (ToCity?0:1)) return false;
                Key(EKeys::T,FMath::Fmod(T,1.) < .30);
                return false;
            },140.,ToCity?TEXT("Fresh03Outbound"):TEXT("Fresh08ReturnExpress"));
        Add(ToCity?TEXT("Express arrives at Civic Commons"):TEXT("Express arrives at spaceport"),
            [this,ToCity](double){return !Pilot->IsOnExpress() && Port->NearbyStation(Pilot->GetActorLocation())==(ToCity?1:0);},
            135.);
    }
    bool Selected(const TCHAR* Source) const
    {
        return Pilot->Marks.IsValidIndex(Pilot->Destination-20) && Pilot->Marks[Pilot->Destination-20].Source==Source;
    }
    void Checkpoint()
    {
        Tap(EKeys::F5,TEXT("Save via F5"));
        Add(TEXT("Checkpoint saved notice"),[this](double){return Pilot->Notice.Contains(TEXT("Checkpoint saved"));});
    }
    void MustLeg(ESurveyRouteLeg Expected, const TCHAR* Name, const TCHAR* Pic)
    {
        Add(Name,[this,Expected](double){FSurveyRouteLeg L;return Selected(TEXT("Exchange dispatch")) && Pilot->RouteLeg(L) && L.Leg==Expected;},4.,Pic);
    }
    bool Setup(const FString& Phase)
    {
        const int West = Stop(TEXT("West hangars / 01-06")), Air = Stop(TEXT("Airport / arrivals"));
        const int Lobby = Stop(TEXT("Civic station / lobby")), Street = Port->CivicStreetStop();
        if (!Exchange || !Quarry || West<0 || Air<0 || Lobby<0 || Street<0) return false;
        const FTransform PF = Port->GetActorTransform(), EF = Exchange->GetActorTransform(), QF = Quarry->GetActorTransform();
        const FVector Pad = Port->PadPosition(0), North = PF.GetUnitAxis(EAxis::Y), East = PF.GetUnitAxis(EAxis::X);
        const FVector Hall = Pad+6100.*North, XStreet = Port->StopEye(Street)+North*1800.;
        const FVector LobbyAxis = Port->StopEye(Lobby)-East*700.;
        const FVector Door = EF.TransformPosition(FVector(-240.,-560.,185.));
        const FVector Aisle = EF.TransformPosition(FVector(-240.,-120.,185.));
        const FSurveyLandingDeck Deck = Quarry->LandingDeck();
        if (Phase==TEXT("dispatch"))
        {
            Add(TEXT("Fresh on-foot start at Hangar 01 with empty journal"),[this,Pad](double){
                return !Pilot->IsFlying() && Pilot->Marks.IsEmpty() && Pilot->Destination==0 &&
                    FVector::Dist(Pilot->GetActorLocation(),Pad)<850. && FVector::Dist(Pilot->ShipPosition(),Pad)<300.;
            },5.,TEXT("Fresh01Hangar"));
            Walk(TEXT("Align with Hangar 01 pedestrian exit"), Pad);
            Walk(TEXT("Pass through hangar doorway into the passenger hall"),Hall);
            Walk(TEXT("Walk west-wing passenger hall to the lift"),Port->StopEye(West));
            Lift(West,Air);
            Walk(TEXT("Walk arrivals and station passage to platform"),Port->StationExit(false));
            Ride(true);
            Walk(TEXT("Walk Civic platform and covered hall"),LobbyAxis);
            Walk(TEXT("Walk to Civic lobby lift"),Port->StopEye(Lobby));
            Lift(Lobby,Street);
            Walk(TEXT("Exit the street lift through its north doorway"),XStreet);
            Walk(TEXT("Enter Geological Exchange from the street"),Door);
            Walk(TEXT("Walk through the Exchange west bay"),Aisle);
            Walk(TEXT("Reach the Geological Exchange counter"),Exchange->ServicePoint());
            Tap(EKeys::F,TEXT("Receive dispatch using F at counter"));
            MustLeg(ESurveyRouteLeg::StreetLift,TEXT("Dispatch selected at Exchange; street lift is next"),TEXT("Fresh05Dispatch"));
            Checkpoint();
            return true;
        }
        if (Phase==TEXT("flight"))
        {
            Add(TEXT("Relaunch restores pilot at Exchange and ship at Hangar 01"),[this,Pad](double){
                return !Pilot->IsFlying() && Pilot->Marks.Num()==1 && Selected(TEXT("Exchange dispatch"))
                    && FVector::Dist(Pilot->GetActorLocation(),Exchange->ServicePoint())<260.
                    && FVector::Dist(Pilot->ShipPosition(),Pad)<300.;
            },5.,TEXT("Fresh06DispatchReload"));
            MustLeg(ESurveyRouteLeg::StreetLift,TEXT("Restored dispatch directs pilot to street lift"),TEXT(""));
            Walk(TEXT("Leave Exchange aisle"),Aisle);
            Walk(TEXT("Leave Exchange west bay"),Door);
            Walk(TEXT("Walk from Exchange to street-lift bridge"),XStreet);
            Walk(TEXT("Enter street-lift lobby"),Port->StopEye(Street));
            Lift(Street,Lobby);
            MustLeg(ESurveyRouteLeg::CityExpress,TEXT("Civic lobby guidance points to the express"),TEXT(""));
            Walk(TEXT("Reach Civic hall centreline"),LobbyAxis);
            Walk(TEXT("Walk to Civic express platform"),Port->StationExit(true));
            Ride(false);
            MustLeg(ESurveyRouteLeg::HangarLift,TEXT("Spaceport guidance selects the arrivals lift"),TEXT(""));
            Walk(TEXT("Walk station passage to arrivals lift"),Port->StopEye(Air));
            Lift(Air,West);
            MustLeg(ESurveyRouteLeg::WalkToShip,TEXT("West-wing guidance selects parked ship"),TEXT(""));
            Walk(TEXT("Walk passenger hall to the Hangar 01 doorway"),Hall);
            Walk(TEXT("Return to original parked ship"),Pad,310.);
            Tap(EKeys::E,TEXT("Board ship using E"));
            MustLeg(ESurveyRouteLeg::FlyToQuarry,TEXT("In cockpit; guidance points to Quarry 04"),TEXT("Fresh09Boarded"));
            Add(TEXT("Climb through open hangar well to 1.7 km"),[this,Pad](double){
                const double H=(Pilot->GetActorLocation()-Pad).Dot(Pad.GetSafeNormal());
                if (H>170000.) return true;
                Key(EKeys::SpaceBar,true);Key(EKeys::LeftShift,true);return false;
            },60.);
            auto Lateral=[this,Deck](){const FVector P=Pilot->GetActorLocation();return FVector::VectorPlaneProject(Deck.Centre-P,P.GetSafeNormal());};
            Add(TEXT("Cruise from spaceport into Quarry approach"),[this,Lateral](double){
                const FVector D=Lateral();
                if (D.Size()<130000.) return true;
                Steer(D,400.);Key(EKeys::LeftShift,D.Size()>155000.);return false;
            },180.);
            Add(TEXT("Quarry-specific approach guidance acquired"),[this](double){
                FSurveySiteApproach Site;return Pilot->SiteApproach(Site) && Site.Site==Quarry && !Site.bTouchdown;
            },5.,TEXT("Fresh10Approach"));
            Add(TEXT("Align with apron using cruise and precision controls"),[this,Lateral](double){
                const FVector D=Lateral();
                if (D.Size()<65.) return true;
                const bool Fine = D.Size()<900.;
                Steer(D,Fine?20.:130.);Key(EKeys::LeftShift,D.Size()>25000.);Key(EKeys::LeftAlt,Fine);return false;
            },115.);
            Add(TEXT("Descend; all four skids contact Quarry 04 apron"),[this,Deck](double){
                FSurveySiteApproach Site;
                if (Pilot->SiteApproach(Site) && Site.bTouchdown && Quarry->SupportsShip(Pilot->GetActorTransform())) return true;
                const FVector P=Pilot->GetActorLocation();
                const FVector D = FVector::VectorPlaneProject(Deck.Centre-P,P.GetSafeNormal());
                const double H=(P-Deck.Centre).Dot(Deck.Up)-SurveyHull::ShipHeight;
                if(H<1500.) Steer(D,35.);
                Key(EKeys::LeftControl,true);Key(EKeys::LeftShift,H>7000.);
                Key(EKeys::LeftAlt,H<650.);return false;
            },85.,TEXT("Fresh11Touchdown"));
            Tap(EKeys::E,TEXT("Disembark with E"));
            MustLeg(ESurveyRouteLeg::WalkToCounter,TEXT("On-foot guidance directs pilot to quarry sample counter"),TEXT(""));
            Walk(TEXT("Cross from apron to sample yard"),QF.TransformPosition(FVector(-600.,-900.,185.)));
            Walk(TEXT("Reach sample-bay entrance"),QF.TransformPosition(FVector(-240.,-550.,185.)));
            Walk(TEXT("Pass sample-bay columns"),QF.TransformPosition(FVector(-240.,-120.,185.)));
            Walk(TEXT("Walk to Quarry 04 counter"),Quarry->ServicePoint());
            Tap(EKeys::F,TEXT("Record quarry basalt sample with F"));
            Add(TEXT("Both dispatch and selected basalt-core record present"),[this](double){
                return Pilot->Marks.Num()==2 && Selected(TEXT("Quarry core record")) && Pilot->TargetLabel(Pilot->Destination).Contains(TEXT("basalt"));
            },5.,TEXT("Fresh12Core"));
            Checkpoint();
            return true;
        }
        if (Phase==TEXT("restore"))
        {
            Add(TEXT("Second relaunch restores core selection, dispatch, player and parked vessel"),[this,Deck](double){
                return Pilot->Marks.Num()==2 && Selected(TEXT("Quarry core record")) &&
                    Pilot->Marks.ContainsByPredicate([](const FSurveyMark& M){return M.Source==TEXT("Exchange dispatch");}) &&
                    !Pilot->IsFlying() && FVector::Dist(Pilot->GetActorLocation(),Quarry->ServicePoint())<260. &&
                    FVector::Dist(Pilot->ShipPosition(),Deck.Centre)<650.;
            },5.,TEXT("Fresh13CoreReload"));
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase* Test; UWorld* World; APlayerController* PC; ASurveyPawn* Pilot; ASurveyPort* Port;
    ASurveySettlement* Exchange=nullptr; ASurveySettlement* Quarry=nullptr;
    TArray<FAction> Steps; TSet<FKey> Held;
    int32 Index=0;
    double Started=-1.;
    FVector LastGoal = FVector::ZeroVector;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreshRouteAcceptanceQA, "LocalQA.Route.FreshPlayerJourney",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FFreshRouteAcceptanceQA::RunTest(const FString&)
{
    FString Phase, Profile;
    if(!FParse::Value(FCommandLine::Get(),TEXT("FreshRoutePhase="),Phase) ||
       !FParse::Value(FCommandLine::Get(),TEXT("SurveyTestProfile="),Profile) || Profile.IsEmpty()) return false;
    UWorld* W=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!W || !W->GetFirstPlayerController() || !Cast<ASurveyPawn>(W->GetFirstPlayerController()->GetPawn()) || !TActorIterator<ASurveyPort>(W)) return false;
    auto Driver=MakeShared<FreshRouteQA::FJourney>(this,W);
    if (!TestTrue(TEXT("Route fixtures and requested phase available"),Driver->Setup(Phase))) return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(Driver);
    return true;
}
#endif
