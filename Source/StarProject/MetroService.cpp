#include "SurveyPort.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInterface.h"

void ASurveyPort::CreateMetroServices()
{
    for(int I=0;I<InteriorStops.Num();++I){
        const FName Net=InteriorStops[I].Network;
        if(!Net.ToString().StartsWith(TEXT("Metro")))continue;
        auto& Line=Services.FindOrAdd(Net);
        if(Line.Origin==INDEX_NONE){Line.Origin=I;continue;}
        Line.Destination=I;
        Line.Path=MetroPath(Line.Origin,I);
        for(int J=1;J<Line.Path.Num();++J)Line.Length+=FVector::Dist(Line.Path[J-1],Line.Path[J]);
        Line.Vehicle=NewObject<USceneComponent>(this);
        Line.Vehicle->SetMobility(EComponentMobility::Movable);
        Line.Vehicle->SetupAttachment(GetRootComponent());Line.Vehicle->RegisterComponent();
        auto Part=[&](FVector P,FVector Size,const TCHAR* Material){
            auto* Mesh=NewObject<UStaticMeshComponent>(this);
            Mesh->SetMobility(EComponentMobility::Movable);Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetupAttachment(Line.Vehicle);Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube")));
            Mesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,Material));
            Mesh->SetRelativeLocation(P*100.);Mesh->SetRelativeScale3D(Size);Mesh->RegisterComponent();
        };
        Part({0,0,.525},{9.,3.25,.35},TEXT("/Game/Survey/Port/M_Alloy"));
        Part({0,0,3.35},{9.,3.15,.20},TEXT("/Game/Survey/Port/M_ZincCladding"));
        for(int Side:{-1,1}){
            for(int Bay:{-1,1}){
                Part({Bay*2.7,Side*1.48,1.99},{3.3,.07,2.56},TEXT("/Game/Survey/Port/M_CurtainGlass"));
                Part({Bay*2.7,Side*1.14,1.14},{2.5,.53,.34},TEXT("/Game/Survey/Port/M_Enamel"));
            }
            for(double X:{-4.35,-1.05,1.05,4.35})
                Part({X,Side*1.48,2.},{.13,.16,2.65},TEXT("/Game/Survey/Port/M_Steel"));
            Part({Side*4.42,0,2.},{.07,2.85,2.57},TEXT("/Game/Survey/Port/M_CurtainGlass"));
            Part({Side*4.5,0,.73},{.08,2.55,.1},TEXT("/Game/Survey/Port/M_IceLight"));
        }
        PositionMetro(Line,0.);
    }
}
void ASurveyPort::PositionMetro(FMetroService& Line,double Distance)
{
    for(int I=1;I<Line.Path.Num();++I){
        const FVector A=Line.Path[I-1],D=Line.Path[I]-A;
        const double L=D.Size();
        if(Distance<=L || I==Line.Path.Num()-1){
            Line.Vehicle->SetRelativeLocationAndRotation((A+D*FMath::Clamp(Distance/L,0.,1.))*100.,D.Rotation());
            return;
        }
        Distance-=L;
    }
}
const TCHAR* ASurveyPort::LineTitle(int Index)
{
    static const TCHAR* Titles[]={TEXT("W1  WEST / MARKET + MEDICAL"),TEXT("W2  WEST / CITY CUSTOMS"),TEXT("W3  WEST / OUTER CUSTOMS"),TEXT("E1  EAST / CITY CUSTOMS"),TEXT("E2  EAST / OUTER CUSTOMS")};
    return Titles[FMath::Clamp(Index,0,4)];
}
FString ASurveyPort::StopTitle(const FInteriorStop& Stop)
{
    if(Stop.Label.StartsWith(TEXT("City rail interchange / "))){
        const int Line=FCString::Atoi(*Stop.Label.Right(1))-1;
        return FString::Printf(TEXT("L%02d   %s"),Line+2,LineTitle(Line));
    }
    return Stop.Label;
}
FString ASurveyPort::MetroBoard(int Stop,bool Passenger) const
{
    const auto& Station=InteriorStops[Stop];
    const auto* Line=Services.Find(Station.Network);
    if(!Line)return {};
    const int Peer=Line->Origin==Stop?Line->Destination:Line->Origin;
    const int Seconds=FMath::CeilToInt(FMath::Max(0.,Line->Duration-Line->Elapsed));
    if(Passenger)return FString::Printf(TEXT("Next: %s   |   %ds"),*Station.Label,Seconds);
    FString State;
    if(Line->Duration>0.)
        State=Line->Destination==Stop?FString::Printf(TEXT("Approaching  %ds"),Seconds):TEXT("Departed");
    else State=Line->Origin==Stop?TEXT("Ready   [T] Board"):TEXT("[T] Call train");
    return InteriorStops[Peer].Label+TEXT("   |   ")+State;
}
void ASurveyPort::RefreshPlatformBoards()
{
    for(const FBoardFace& Face:PlatformBoards){
        const FString Display=MetroBoard(Face.Stop);
        if(Face.Text->Text.ToString()!=Display)Face.Text->SetText(FText::FromString(Display));
    }
}
bool ASurveyPort::MetroAt(int Stop) const
{
    const auto* Line=Services.Find(InteriorStops[Stop].Network);
    return Line && Line->Duration==0. && Line->Origin==Stop;
}
bool ASurveyPort::MetroMoving(int Stop) const
{
    const auto* Line=Services.Find(InteriorStops[Stop].Network);
    return Line && Line->Duration>0.;
}
FVector ASurveyPort::MetroPassengerEye(int Stop) const
{
    return Services.FindChecked(InteriorStops[Stop].Network).Vehicle->GetComponentTransform().TransformPosition({0,0,240.});
}
int ASurveyPort::RequestMetro(int Stop)
{
    auto* Line=Services.Find(InteriorStops[Stop].Network);
    if(!Line || Line->Duration>0.)return INDEX_NONE;
    Line->Elapsed=0.;
    Line->Duration=Line->Length/(85.*.9);
    return Stop==Line->Origin?Line->Destination:INDEX_NONE;
}
void ASurveyPort::AdvanceMetroServices(double Dt)
{
    for(auto& Entry:Services){
        auto& Line=Entry.Value;
        if(Line.Duration<=0.)continue;
        Line.Elapsed+=Dt;
        double T=FMath::Clamp(Line.Elapsed/Line.Duration,0.,1.);
        const double Position=T<.1?5.*T*T:T>.9?.9-5.*FMath::Square(1.-T):T-.05;
        PositionMetro(Line,Line.Length*Position/.9);
        if(T>=1.){
            Swap(Line.Origin,Line.Destination);
            Algo::Reverse(Line.Path);
            Line.Duration=0.;
        }
    }
}
