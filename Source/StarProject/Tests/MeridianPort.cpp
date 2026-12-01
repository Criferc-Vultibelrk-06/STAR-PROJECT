#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/HUD.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeridianPort,"StarProject.Settlement.MeridianPort",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FMeridianPort::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    TActorIterator<ASurveyPort> It(World);
    if(!TestTrue(TEXT("Port saved in the default map"),bool(It))) return false;
    auto* Port=*It;
    const auto Local=[Port](double X,double Y,double Z){return Port->GetActorTransform().TransformPosition(FVector(X,Y,Z)*100.);};
    auto Trace=[&](double X,double Y,double Top,double Bottom,FHitResult& H){
        return World->LineTraceSingleByChannel(H,Local(X,Y,Top),Local(X,Y,Bottom),ECC_GameTraceChannel1) && H.GetActor()==Port;
    };
    auto Ground=[&](double X,double Y){
        const FVector N=Local(X,Y,0.).GetSafeNormal();
        return (N.X*SurveyTerrain::GroundRadius(N)-SurveyTerrain::MeanRadius)/100.;
    };
    for(int I=0;I<Port->HangarCount;++I){
        FVector P=Port->GetActorTransform().InverseTransformPosition(Port->PadPosition(I))/100.;
        FHitResult H;
        if(!TestTrue(TEXT("Open sky to hangar floor"),Trace(P.X,P.Y,P.Z+300.,P.Z-1.,H) &&
           FVector::Dist(H.ImpactPoint,Port->PadPosition(I))<2.)) return false;
    }
    // Count real, disjoint paved parcels only when they contain roof geometry.
    TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Layers(Port);
    UHierarchicalInstancedStaticMeshComponent* Decks=nullptr;
    TSet<FIntPoint> Built;
    for(auto* L:Layers)
    {
        if(L->GetFName()==FName(TEXT("BlockDeck"))) Decks=L;
        if(L->GetFName()!=FName(TEXT("Glass")) && L->GetFName()!=FName(TEXT("Drum"))) continue;
        for(int I=0;I<L->GetInstanceCount();++I)
        {
            FTransform T; L->GetInstanceTransform(I,T);
            const FVector P=T.GetLocation()/100.;
            Built.Add(FIntPoint(FMath::RoundToInt((P.X-Port->CityStation)/200.),FMath::RoundToInt(P.Y/200.)));
        }
    }
    auto* Caps=CastChecked<UHierarchicalInstancedStaticMeshComponent>(Port->GetDefaultSubobjectByName("Dome"));
    auto* Drums=CastChecked<UHierarchicalInstancedStaticMeshComponent>(Port->GetDefaultSubobjectByName("Drum"));
    TMap<FIntPoint,FTransform> Supports;
    auto CentreKey=[](const FTransform& T){return FIntPoint(FMath::RoundToInt(T.GetLocation().X),FMath::RoundToInt(T.GetLocation().Y));};
    for(int I=0;I<Drums->GetInstanceCount();++I){
        FTransform T;Drums->GetInstanceTransform(I,T);Supports.Add(CentreKey(T),T);
    }
    for(int I=0;I<Caps->GetInstanceCount();++I){
        FTransform T;Caps->GetInstanceTransform(I,T);
        const auto* Drum=Supports.Find(CentreKey(T));
        if(!Drum || FMath::Abs(Drum->GetLocation().Z+Drum->GetScale3D().Z*50.-T.GetLocation().Z)>2. ||
            Drum->GetScale3D().X+.02<T.GetScale3D().X || Drum->GetScale3D().Y+.02<T.GetScale3D().Y){
            AddError(FString::Printf(TEXT("Unseated background dome %d"),I));return false;
        }
    }
    AddInfo(FString::Printf(TEXT("Verified %d background dome bearings"),Caps->GetInstanceCount()));
    if(!TestNotNull(TEXT("Authored developed parcels"),Decks)) return false;
    double Area=0.,First=1.e9;
    TSet<FIntPoint> Seen;
    for(int I=0;I<Decks->GetInstanceCount();++I)
    {
        FTransform T; Decks->GetInstanceTransform(I,T);
        const FVector P=T.GetLocation()/100., Size=T.GetScale3D();
        const FIntPoint Cell(FMath::RoundToInt((P.X-Port->CityStation)/200.),FMath::RoundToInt(P.Y/200.));
        if(!Built.Contains(Cell)||Seen.Contains(Cell)||Size.X>200.||Size.Y>200.){AddError(TEXT("Empty or overlapping parcel"));return false;}
        Seen.Add(Cell);
        Area+=Size.X*Size.Y*FMath::Abs(T.GetRotation().GetUpVector().Z)/1.e6;
        First=FMath::Min(First,P.X-Size.X*.5);
    }
    AddInfo(FString::Printf(TEXT("%d individually developed city parcels, %.3f km2, terminal-to-western-edge %.3f km"),Seen.Num(),Area,(First-101.)/1000.));
    TestTrue(TEXT("Developed city alone exceeds 45 square kilometres"),Area>45.);
    TestTrue(TEXT("Airport is approximately 10 km outside city"),First-101.>9000. && First-101.<11000.);
    FHitResult Crown;
    const double Civic=Ground(Port->CityStation,78.);
    TestTrue(TEXT("Headquarters crowns the civic commons"),Trace(Port->CityStation,78.,Civic+950.,Civic,Crown)
        && FVector::Dist(Crown.ImpactPoint,Local(Port->CityStation,78.,Civic+Port->HubRoof+Port->SpireHeight))<4.);
    double HighestOther=-1.e9;
    for(auto* L:Layers){
        const FBox Mesh=L->GetStaticMesh()->GetBoundingBox();
        for(int I=0;I<L->GetInstanceCount();++I){
            FTransform T;L->GetInstanceTransform(I,T);
            const FVector P=T.GetLocation()/100.;
            // Exclude the tower footprint, including its own beacon and stepped crown.
            if(FMath::Abs(P.X-Port->CityStation)<=62. && FMath::Abs(P.Y-78.)<=74.)continue;
            HighestOther=FMath::Max(HighestOther,Mesh.TransformBy(T).Max.Z*.01);
        }
    }
    TestTrue(TEXT("Landmark roof above every other city building"),Civic+Port->HubRoof>HighestOther);
    const FVector RailEnd=Port->RailPoint(Port->Spans);
    const double StationHeight=RailEnd.Z-.30-Ground(RailEnd.X,RailEnd.Y);
    TestTrue(TEXT("Civic platform is elevated above the district"),StationHeight>=80.);
    AddInfo(FString::Printf(TEXT("Surveyed crown %.1fm above grade, roof %.1fm above highest other structure, platform %.1fm above grade"),
        Port->HubRoof+Port->SpireHeight,Civic+Port->HubRoof-HighestOther,StationHeight));
    double RouteLength=0.;
    for(int I=0;I<Port->Spans;++I)
    {
        const FVector A=Port->RailPoint(I),B=Port->RailPoint(I+1);
        RouteLength+=(B-A).Size();
        for(double T:{.01,.5,.99})
        {
            const FVector P=FMath::Lerp(A,B,T);
            FHitResult Rail;
            if(!Trace(P.X,P.Y,P.Z+5.,P.Z-4.,Rail) || Rail.GetComponent()->GetFName()!=FName(TEXT("Alloy")) ||
                FVector::Dist(Rail.ImpactPoint,Local(P.X,P.Y,P.Z))>12.)
            { AddError(FString::Printf(TEXT("Missing, buried or obstructed guideway at span %d fraction %.2f, hit %s, error %.2f cm"),I,T,*GetNameSafe(Rail.GetComponent()),FVector::Dist(Rail.ImpactPoint,Local(P.X,P.Y,P.Z))));return false; }
        }
    }
    AddInfo(FString::Printf(TEXT("Verified continuous guideway %.3f km"),RouteLength/1000.));
    auto* PC=World->GetFirstPlayerController();
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    const FVector Original=Pawn->GetActorLocation();
    auto Key=[=](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
    auto After=[](float Time,TFunction<void()> Action){FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Time));};
    Pawn->SetActorLocation(Pawn->ShipPosition());
    Key(EKeys::E,true);
    After(.18,[=,this]{Key(EKeys::E,false);TestTrue(TEXT("Board for port approach"),Pawn->IsFlying()); Pawn->SetActorLocation(Port->PadPosition(2)+FVector::XAxisVector*1800.);Key(EKeys::LeftControl,true);});
    After(.95,[=,this]{Key(EKeys::LeftControl,false);TestTrue(TEXT("Touch down on north pad"),FMath::IsNearlyEqual(Pawn->SurfaceClearance(),220.,2.)); Key(EKeys::E,true);});
    After(.18,[=,this]{Key(EKeys::E,false);TestFalse(TEXT("Step out onto north pad"),Pawn->IsFlying());});
    After(.12,[=]{Key(EKeys::E,true);});
    After(.18,[=]{Key(EKeys::E,false);Key(EKeys::SpaceBar,true);});
    After(.6,[=,this]{Key(EKeys::SpaceBar,false);TestTrue(TEXT("Lift off from the port"),Pawn->IsFlying() && Pawn->SurfaceClearance()>500.);Pawn->SetActorLocation(Port->PadPosition(0)+FVector::XAxisVector*220.);});
    After(.2,[=]{Key(EKeys::E,true);});
    After(.2,[=]{Key(EKeys::E,false);Pawn->SetActorLocation(Original);});
    // Run the production train clock faster; inputs, movement, arrival and unloading use the normal path.
    After(.2f,[=]{Port->CustomTimeDilation=40.f;Pawn->SetActorLocation(Port->StationExit(false));Key(EKeys::T,true);});
    After(.20f,[=,this]{Key(EKeys::T,false);TestTrue(TEXT("Board express at airport"),Pawn->IsOnExpress());});
    After(.9f,[=,this]{
        TestTrue(TEXT("Passenger travels along guideway"),Pawn->IsOnExpress() && FVector::Dist(Pawn->GetActorLocation(),Port->StationExit(false))>100000.);
        TestTrue(TEXT("Passenger follows carriage"),FVector::Dist(Pawn->GetActorLocation(),Port->PassengerEye())<10.);
    });
    After(2.2f,[=,this]{
        TestTrue(TEXT("Disembark at Civic Commons"),!Pawn->IsOnExpress() && FVector::Dist(Pawn->GetActorLocation(),Port->StationExit(true))<80.);
        Key(EKeys::T,true);
    });
    After(.2f,[=,this]{Key(EKeys::T,false);TestTrue(TEXT("Board return service"),Pawn->IsOnExpress());});
    After(3.2f,[=,this]{
        TestTrue(TEXT("Return safely to airport platform"),!Pawn->IsOnExpress() && FVector::Dist(Pawn->GetActorLocation(),Port->StationExit(false))<80.);
        Port->CustomTimeDilation=1.f; Pawn->SetActorLocation(Original);
    });
    auto* Camera=World->SpawnActor<ACameraActor>();
    auto Frame=[=](FVector Eye,FVector Aim){
        Camera->SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromXZ(Aim-Eye,FVector::XAxisVector).Rotator());
        PC->SetViewTarget(Camera);PC->GetHUD()->bShowHUD=false;
    };
    AActor* Previous=PC->GetViewTarget();
    const bool HUD=PC->GetHUD()->bShowHUD;
    After(.2,[=]{Frame(Local(10400,-4400,3080),Local(15100,0,40));});
    After(.8,[]{FScreenshotRequest::RequestScreenshot(TEXT("MeridianOverview.png"),false,false);});
    After(.2,[=]{Frame(Local(14600,-800,170),Local(15000,80,155));});
    After(.8,[]{FScreenshotRequest::RequestScreenshot(TEXT("MeridianOutskirts.png"),false,false);});
    After(.2,[=]{Frame(Local(540,-610,425),Local(-230,0,0));});
    After(.8,[]{FScreenshotRequest::RequestScreenshot(TEXT("MeridianArrivals.png"),false,false);});
    After(.2,[=]{Frame(Local(1200,-290,112),Local(5200,-650,35));});
    After(.8,[]{FScreenshotRequest::RequestScreenshot(TEXT("MeridianBoulevard.png"),false,false);});
    After(.2,[=]{PC->SetViewTarget(Previous);PC->GetHUD()->bShowHUD=HUD;Camera->Destroy();});
    return true;
}
#endif
