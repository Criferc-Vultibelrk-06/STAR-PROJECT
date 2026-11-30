#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveyTerrain.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "Camera/CameraActor.h"
#include "Components/TextRenderComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/HUD.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIndoorCity,"StarProject.Settlement.IndoorCity",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FIndoorCity::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();
    auto* Port=*TActorIterator<ASurveyPort>(W);
    auto* PC=W->GetFirstPlayerController();auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    const FTransform Basis=Port->GetActorTransform();
    const FVector Original=Pawn->GetActorLocation();
    auto World=[&](FVector L){return Basis.TransformPosition(L*100.);};
    auto Find=[&](const FString& Label){return Port->Stops().IndexOfByPredicate([&](auto& S){return S.Label==Label;});};
    auto Reach=[&](int Target){
        if(!Pawn->StartInteriorTrip(Target)){AddError(FString::Printf(TEXT("Invalid boarding at destination %d from %d"),Target,Port->NearbyInteriorStop(Pawn->GetActorLocation())));return false;}
        for(int I=0;I<180 && FVector::Dist(Pawn->GetActorLocation(),Port->StopEye(Target))>4.;++I){Port->AdvanceMetroServices(1.);Pawn->AdvanceInteriorTrip(1.f);}
        return TestTrue(TEXT("Transit delivers to station"),Pawn->GetActorLocation().Equals(Port->StopEye(Target),4.));
    };
    auto Walk=[&](FVector A,FVector B){
        FHitResult Hit;
        const auto Shape=FCollisionShape::MakeCapsule(33.,78.);
        bool Blocked=W->SweepSingleByChannel(Hit,World(A+FVector(0,0,1.2)),World(B+FVector(0,0,1.2)),Basis.GetRotation(),ECC_GameTraceChannel1,Shape);
        if(Blocked){AddError(FString::Printf(TEXT("Blocked concourse %s at %s"),*GetNameSafe(Hit.GetComponent()),*Basis.InverseTransformPosition(Hit.Location).ToString()));}
        const int Samples=FMath::Max(1,FMath::CeilToInt(FVector::Dist(A,B)/2.));
        for(int I=0;I<=Samples;++I){
            FVector P=FMath::Lerp(A,B,double(I)/Samples);FHitResult Floor;
            if(!W->LineTraceSingleByChannel(Floor,World(P+FVector(0,0,.15)),World(P-FVector(0,0,.28)),ECC_GameTraceChannel1)){
                AddError(FString::Printf(TEXT("Unsupported walkway at %s"),*P.ToString()));return false;
            }
        }
        return !Blocked;
    };
    if(!TestTrue(TEXT("Map contains populated stops"),Port->Stops().Num()>150))return false;
    const int Lobby=Find(TEXT("Civic station / lobby")),Trade=Find(TEXT("Trade skywalk")),West=Find(TEXT("West district / neighbourhood station"));
    if(Lobby<0||Trade<0||West<0)return false;
    const FVector Gate=Basis.InverseTransformPosition(Port->StationExit(true))/100.-FVector(0,0,1.75);
    const FVector Lift=Port->Stops()[Lobby].Local;
    Walk(Gate,{Gate.X,Lift.Y,Lift.Z});Walk({Gate.X,Lift.Y,Lift.Z},Lift);
    Pawn->SetActorLocation(Port->StopEye(Lobby));if(!Reach(Trade))return false;
    const FVector H=Port->Stops()[Trade].Local;
    TestTrue(TEXT("West campus lies to port of the approach"),Port->Stops()[West].Local.Y<H.Y);
    // Survey the actual three decks and the continuous supporting plinths below their edges.
    for(FVector Centre:{H+FVector(0,580.,0),H+FVector(-405.,475.,0),H+FVector(-405.,685.,0)}){
        FHitResult Stone;
        const FVector N=World(Centre).GetSafeNormal();
        const double Above=(World(Centre).Size()-SurveyTerrain::GroundRadius(N))*.01;
        TestTrue(TEXT("Occupied dome deck clears terrain by the added podium height"),Above>=Port->PodiumRise);
        const double Radius=Centre.X==H.X?210.:(Centre.Y<H.Y+580.?91.:96.);
        const bool Found=W->LineTraceSingleByChannel(Stone,World(Centre+FVector(Radius+3.,0,-7.)),World(Centre+FVector(Radius-3.,0,-7.)),ECC_GameTraceChannel1);
        TestTrue(TEXT("Podium directly supports the dome deck"),Found && Stone.GetComponent()->GetFName()=="Concrete");
    }
    Walk(H+FVector(0,3,0),H+FVector(0,580,0));
    for(int S:{-1,1}){
        FVector Lane=H+FVector(0,580.+S*105.,0);
        Walk(H+FVector(0,580,0),Lane);
        Walk(Lane,Lane-FVector(405.,0,0));
    }
    auto Ramp=[&](FVector Door,FVector Direction,double Length){
        FVector End=Door+Direction*Length;
        const FVector Normal=FVector(SurveyTerrain::MeanRadius,End.X*100.,End.Y*100.).GetSafeNormal();
        End.Z=(Normal.X*SurveyTerrain::GroundRadius(Normal)-SurveyTerrain::MeanRadius)*.01+.05;
        Walk(Door-Direction*2.,Door);
        Walk(Door,End);
        // The clear apron beyond the ramp must not run into a background facade.
        FVector Outside=End+Direction*18.;
        FHitResult Hit;
        if(W->SweepSingleByChannel(Hit,World(End+FVector(0,0,2.)),World(Outside+FVector(0,0,2.)),
           Basis.GetRotation(),ECC_GameTraceChannel1,FCollisionShape::MakeSphere(35.)))
            AddError(FString::Printf(TEXT("Blocked outdoor apron %s"),*GetNameSafe(Hit.GetComponent())));
    };
    TestTrue(TEXT("Exchange is starboard of the airport approach"),(H+FVector(0,580.,0)).Y>Port->RailPoint(Port->Spans).Y);
    Ramp(H+FVector(-496.,475.,0),{-1,0,0},720.);
    Ramp(H+FVector(-405.,781.,0),{0,1,0},720.);
    int UnderRail=0;
    for(int Line=0;Line<5;++Line){
        const FName Net(*FString::Printf(TEXT("Metro%d"),Line));
        int A=INDEX_NONE,B=INDEX_NONE;
        for(int I=0;I<Port->Stops().Num();++I)if(Port->Stops()[I].Network==Net){if(A<0)A=I;else B=I;}
        if(A<0||B<0)return false;
        const int Transfer=Find(FString::Printf(TEXT("City rail interchange / %d"),Line+1));
        if(!Reach(Transfer))return false;
        Walk(Port->Stops()[Transfer].Local,Port->Stops()[A].Local);
        Pawn->SetActorLocation(Port->StopEye(A));if(!Reach(B))return false;
        if(Line>0){
            const FVector Out(0,Line<=2?-1.:1.,0);
            Ramp(Port->Stops()[B].Local-FVector(4,0,0)+Out*36.,Out,26.);
        }
        auto Path=Port->MetroPath(A,B);
        for(int J=1;J<Path.Num();++J){
            FHitResult Body;
            const FQuat TrackRotation=(Path[J]-Path[J-1]).Rotation().Quaternion();
            const FVector Up=TrackRotation.RotateVector(FVector(0,0,1.9));
            if(W->SweepSingleByChannel(Body,World(Path[J-1]+Up),World(Path[J]+Up),Basis.GetRotation()*TrackRotation,
                ECC_GameTraceChannel1,FCollisionShape::MakeBox(FVector(455.,163.,155.)))){
                AddError(FString::Printf(TEXT("Train clearance on line %d span %d at %s hit %s"),Line,J,*Basis.InverseTransformPosition(Body.Location).ToString(),*GetNameSafe(Body.GetComponent())));
                break;
            }
        }
        for(int I=2;I<Path.Num()-2;++I){
            FVector Mid=(Path[I]+Path[I+1])*.5;
            FHitResult Below;
            if(W->LineTraceSingleByChannel(Below,World(Mid-FVector(0,0,1.)),World(Mid-FVector(0,0,650.)),ECC_GameTraceChannel1)){
                const FName Layer=Below.GetComponent()->GetFName();
                if(Layer=="Shell" || Layer=="Dome" || Layer=="Alloy")UnderRail++;
            }
            FHitResult Roof;
            if(!W->LineTraceSingleByChannel(Roof,World(Mid+FVector(0,0,1.5)),World(Mid+FVector(0,0,7)),ECC_GameTraceChannel1) ||
                Roof.GetComponent()->GetFName()!=FName("ContinuousGlazing")){AddError(FString::Printf(TEXT("Line %d: missing or obstructed cover at %d (%s)"),Line,I,*GetNameSafe(Roof.GetComponent())));break;}
        }
        if(!Reach(A))return false;
        Pawn->SetActorLocation(Port->StopEye(Transfer));
    }
    TestTrue(TEXT("Elevated routes pass over city rooftops"),UnderRail>0);
    const int Shop=Find(TEXT("Life services / shopping gallery"));
    const FVector WestP=Port->Stops()[West].Local;
    for(FVector Floor:{WestP,Port->Stops()[Shop].Local,WestP-FVector(214,0,0)}){
        const double Height=(World(Floor).Size()-SurveyTerrain::GroundRadius(World(Floor).GetSafeNormal()))*.01;
        TestTrue(TEXT("West station, shopping and clinic occupy raised decks"),Height>65.);
    }
    FHitResult Occlusion;
    const FVector ExitEye=WestP+FVector(-35.,0,1.72);
    const FVector Cross=WestP+FVector(-158.51,0,10.2);
    FCollisionQueryParams Sight;
    Sight.bTraceComplex=true; // Trace visible triangles, including the distant sky shell.
    if(auto* Glass=Cast<UPrimitiveComponent>(Port->GetDefaultSubobjectByName(TEXT("ContinuousGlazing"))))Sight.AddIgnoredComponent(Glass);
    if(W->LineTraceSingleByChannel(Occlusion,World(ExitEye),World(Cross+FVector(.25,0,0)),ECC_Visibility,Sight)){
        AddError(FString::Printf(TEXT("Medical cross sightline hits %s (%s) at %s relative to west platform"),
            *GetPathNameSafe(Occlusion.GetComponent()),*GetNameSafe(Cast<UStaticMeshComponent>(Occlusion.GetComponent())?Cast<UStaticMeshComponent>(Occlusion.GetComponent())->GetStaticMesh():nullptr),*(Basis.InverseTransformPosition(Occlusion.ImpactPoint)*.01-WestP).ToString()));
    }
    TInlineComponentArray<UTextRenderComponent*> Signs(Port);
    int Faces=0;
    for(auto* Sign:Signs)if(Sign->Text.ToString()==TEXT("W1  WEST / MARKET + MEDICAL"))Faces++;
    TestEqual(TEXT("West line named for both axes at each terminus"),Faces,8);
    Walk(WestP,Port->Stops()[Shop].Local);Walk(WestP,WestP-FVector(214,0,0));
    Pawn->SetActorLocation(Port->StopEye(Shop));
    int Levels=0;
    for(int I=0;I<Port->Stops().Num();++I){
        const auto& Stop=Port->Stops()[I];if(!Stop.Label.StartsWith(TEXT("Residence ")))continue;
        if(!Reach(I))return false;
        Levels++;
        // Sample actual support and capsule clearance across every serviced floor.
        for(double X:{-76.,0.,76.})for(double Y:{-249.,-125.,22.,125.,249.}){
            FVector P=Stop.Local+FVector(Y,X,0);
            FHitResult Hit;
            if(!W->LineTraceSingleByChannel(Hit,World(P+FVector(0,0,.12)),World(P-FVector(0,0,.12)),ECC_GameTraceChannel1) ||
                Hit.GetComponent()->GetFName()!=FName("Terrazzo") || World(P).Size()<SurveyTerrain::GroundRadius(World(P))){
                AddError(FString::Printf(TEXT("Missing indoor floor %s"),*Stop.Label));return false;
            }
        }
        Walk(Stop.Local,Stop.Local+FVector(249.,0,0));
        Walk(Stop.Local+FVector(22,0,0),Stop.Local+FVector(22,77,0));
    }
    TestEqual(TEXT("Every housing floor reached"),Levels,144);
    TestTrue(TEXT("Net occupied floors exceed 20% of original city land"),Port->NetHousingArea()>55534000.*.20);
    AddInfo(FString::Printf(TEXT("%d residential decks visited. Conservative net %.3f km2 / original 55.534 km2 = %.2f percent"),Levels,Port->NetHousingArea()/1.e6,Port->NetHousingArea()/555340.));
    const int Air=Find(TEXT("Airport / arrivals"));
    const FVector AirGate=Basis.InverseTransformPosition(Port->StationExit(false))/100.-FVector(0,0,1.75);
    Walk(AirGate,Port->Stops()[Air].Local);
    for(int I=1;I<Port->Spans-1;++I){
        FVector Mid=(Port->RailPoint(I)+Port->RailPoint(I+1))*.5;
        FHitResult Hit;
        if(!W->LineTraceSingleByChannel(Hit,World(Mid+FVector(0,0,2)),World(Mid+FVector(0,0,8)),ECC_GameTraceChannel1)
            || Hit.GetComponent()->GetFName()!=FName("ContinuousGlazing")){
            AddError(FString::Printf(TEXT("Missing express canopy at span %d"),I));break;
        }
    }
    Pawn->SetActorLocation(Port->StopEye(Air));
    for(int Wing=0;Wing<2;++Wing){
        int Hall=Find(Wing?TEXT("East hangars / 07-12"):TEXT("West hangars / 01-06"));
        if(!Reach(Hall))return false;
        for(int I=Wing*6;I<Wing*6+6;++I){
            FVector P=Basis.InverseTransformPosition(Port->PadPosition(I))/100.;
            Walk(Port->Stops()[Hall].Local,{P.X,196.,P.Z});Walk({P.X,196.,P.Z},P);
        }
        if(!Reach(Air))return false;
    }
    Pawn->SetActorLocation(Original);
    auto* Cam=W->SpawnActor<ACameraActor>();auto* Old=PC->GetViewTarget();
    const bool Show=PC->GetHUD()->bShowHUD;
    PC->GetHUD()->bShowHUD=false;PC->SetViewTarget(Cam);
    auto After=[](float Sec,TFunction<void()> Fn){FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Sec));};
    auto Shot=[&](FString Name,FVector Eye,FVector At){
        FVector P=World(Eye),Aim=World(At);
        After(.1f,[=]{Cam->SetActorLocationAndRotation(P,FRotationMatrix::MakeFromXZ(Aim-P,Basis.GetUnitAxis(EAxis::Z)).Rotator());});
        After(.75f,[=]{FScreenshotRequest::RequestScreenshot(Name+TEXT(".png"),false,false);});
    };
    Shot(TEXT("InteriorDistrict"),H+FVector(-1750,-1250,1050),H+FVector(260,-170,85));
    Shot(TEXT("InteriorTrade"),H+FVector(-51,498,2),H+FVector(37,591,48));
    Shot(TEXT("InteriorHousing"),Port->Stops()[Find(TEXT("Residence A / floor 40"))].Local+FVector(16,18,1.7),Port->Stops()[Find(TEXT("Residence A / floor 40"))].Local+FVector(9,55,1.8));
    Shot(TEXT("ElevatedConcourse"),Lift+FVector(-125,-165,48),Lift+FVector(0,-54,4));
    Shot(TEXT("PodiumStreet"),H+FVector(-720.,840.,-74.),H+FVector(-100.,575.,42.));
    const FVector Platform=Port->Stops()[Find(TEXT("Civic Central"))].Local;
    Shot(TEXT("MetroConcourse"),Platform+FVector(1.,-13.,2.),Platform+FVector(-3.,1.,1.8));
    Shot(TEXT("WestCampus"),WestP+FVector(-650.,-350.,320.),WestP+FVector(140.,0,80.));
    Shot(TEXT("InterchangeMap"),Lift+FVector(-10.,-5.,2.1),Lift+FVector(-14.,3.,2.7));
    Shot(TEXT("ClinicFromWestExit"),WestP+FVector(-33.,0,1.72),WestP+FVector(-159.,0,8.2));
    Shot(TEXT("MedicalLobby"),WestP+FVector(-172.,2.,1.72),WestP+FVector(-145.,0,3.1));
    Shot(TEXT("CivicTower"),H+FVector(-850,-610,730),H+FVector(0,0,310));
    Shot(TEXT("CityApproach"),H+FVector(-3200,0,1500),H+FVector(0,0,110));
    Shot(TEXT("ResidenceOutlook"),Port->Stops()[Find(TEXT("Residence A / floor 40"))].Local+FVector(-255.,18.,1.7),H+FVector(-1600.,-1200.,170.));
    FVector Pad=Basis.InverseTransformPosition(Port->PadPosition(0))/100.;
    Shot(TEXT("Hangar01Final"),Pad+FVector(18.,-18.,192.),Pad);
    Shot(TEXT("InteriorHangars"),Pad+FVector(-280,-270,260),Pad+FVector(120,80,30));
    After(.2f,[=]{PC->SetViewTarget(Old);PC->GetHUD()->bShowHUD=Show;Cam->Destroy();});
    return true;
}
#endif
