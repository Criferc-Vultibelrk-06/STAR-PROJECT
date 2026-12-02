#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
enum ELayer { Concrete,Glass,Alloy,Bronze,Asphalt,IceLight,AmberLight,Paint,Drum,Mast,Shell,Dome,BlockDeck,LayerCount };
const TCHAR* const Names[]={TEXT("Concrete"),TEXT("Glass"),TEXT("Alloy"),TEXT("Bronze"),TEXT("Asphalt"),TEXT("IceLight"),TEXT("AmberLight"),TEXT("Paint"),TEXT("Drum"),TEXT("Mast"),TEXT("Shell"),TEXT("Dome"),TEXT("BlockDeck")};
const TCHAR* const Materials[]={TEXT("Concrete"),TEXT("Glass"),TEXT("Alloy"),TEXT("Bronze"),TEXT("Asphalt"),TEXT("IceLight"),TEXT("AmberLight"),TEXT("Paint"),TEXT("Glass"),TEXT("Alloy"),TEXT("Shell"),TEXT("Canopy"),TEXT("Plaza")};
// East, north and elevation are in metres in the airport tangent frame.
double Ground(double East,double North)
{
    const FVector N=FVector(SurveyTerrain::MeanRadius,East*100.,North*100.).GetSafeNormal();
    return (N.X*SurveyTerrain::GroundRadius(N)-SurveyTerrain::MeanRadius)*.01;
}
}
FVector ASurveyPort::PadPosition(int Index) const
{
    Index=FMath::Clamp(Index,0,18);
    double X=0.,Y=Index==0?0.:(Index==1?-62.:62.),Z=.33;
    if(Index>=3)
    {
        const int I=Index-3,Side=I<8?-1:1;
        const double E=-145.-317.*((I%8)/4),N=Side*202.;
        double G=Ground(E,N);
        for(int A:{-1,1}) for(int B:{-1,1}) G=FMath::Max(G,Ground(E+A*142.,N+B*101.));
        X=E+((I%4)<2?-69.:69.); Y=N+((I%2)==0?-58.:58.); Z=G+1.4;
    }
    return GetActorTransform().TransformPosition(FVector(X,Y,Z)*100.);
}
FVector ASurveyPort::RailPoint(int Index)
{
    const double T=double(Index)/Spans, E=FMath::Lerp(AirportStation,CityStation,T);
    const double Curve=FMath::Clamp((E-220.)/9400.,0.,1.);
    const double N=-660.*FMath::Square(FMath::Sin(PI*Curve));
    const double Lift=18.*FMath::SmoothStep(0.,550.,FMath::Min(E-AirportStation,CityStation-E));
    return FVector(E,N,Ground(E,N)+.55+Lift);
}
ASurveyPort::ASurveyPort()
{
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PortOrigin")));
    RootComponent->SetMobility(EComponentMobility::Static);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    for(int I=0;I<LayerCount;++I)
    {
        auto* L=CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(Names[I]);
        L->SetupAttachment(RootComponent);
        L->SetStaticMesh(I==Dome?Sphere.Object:(I==Drum || I==Mast)?Cylinder.Object:Box.Object);
        L->SetMobility(EComponentMobility::Static);
        L->SetCollisionProfileName(TEXT("BlockAll"));
        L->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        if(I==Paint || I==IceLight || I==AmberLight) L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        L->SetCanEverAffectNavigation(false);
        DistrictGeometry.Add(L);

    }
    Car=CreateDefaultSubobject<USceneComponent>(TEXT("ExpressCar")); Car->SetupAttachment(RootComponent);
    Car->SetMobility(EComponentMobility::Movable);
    auto Panel=[&](const TCHAR* Name,FVector Pos,FVector Size,const TCHAR* Mat,UStaticMesh* Mesh){
        auto* P=CreateDefaultSubobject<UStaticMeshComponent>(Name);
        P->SetupAttachment(Car); P->SetStaticMesh(Mesh); P->SetRelativeLocation(Pos*100.);
        P->SetRelativeScale3D(Size); P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> M(Mat); P->SetMaterial(0,M.Object);
    };
    Panel(TEXT("CarFloor"),{0,0,.85},{21,3.6,1.3},TEXT("/Game/Survey/Port/M_Alloy"),Sphere.Object);
    Panel(TEXT("CarDeck"),{0,0,1.22},{17,3.1,.35},TEXT("/Game/Survey/Port/M_Concrete"),Box.Object);
    Panel(TEXT("CarRoof"),{0,0,4.1},{20,3.7,.68},TEXT("/Game/Survey/Port/M_Paint"),Sphere.Object);
    for(int I=0;I<4;++I) for(int Side:{-1,1})
        Panel(*FString::Printf(TEXT("CarPost%d_%d"),I,Side),{-7.5+5.*I,1.43*Side,2.65},{.18,.18,2.8},TEXT("/Game/Survey/Port/M_Alloy"),Box.Object);
}
void ASurveyPort::BeginPlay()
{
    Super::BeginPlay();
    if(DistrictGeometry[BlockDeck]->GetInstanceCount()==0) BuildDistricts();
    PositionCar();
}
void ASurveyPort::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(IsMoving()){ Progress=FMath::Min(1.,Progress+DeltaSeconds/100.); PositionCar(); }
}
void ASurveyPort::PositionCar()
{
    // Five-second acceleration and deceleration ramps with constant-speed cruise.
    constexpr double Ramp=.05;
    const double P=Progress;
    double S=P<Ramp?P*P/(2.*Ramp):P>1.-Ramp?(1.-Ramp)-FMath::Square(1.-P)/(2.*Ramp):P-Ramp*.5;
    S=FMath::Clamp(S/(1.-Ramp),0.,1.);
    const double Index=(bCityBound?S:1.-S)*Spans;
    const int I=FMath::Min(Spans-1,FMath::FloorToInt(Index));
    const FVector A=RailPoint(I),B=RailPoint(I+1);
    Car->SetRelativeLocationAndRotation(FMath::Lerp(A,B,Index-I)*100.,(B-A).Rotation());
}
FVector ASurveyPort::StationExit(bool City) const
{
    FVector P=RailPoint(City?Spans:0); P.Y+=5.2; P.Z=Ground(P.X,P.Y)+2.01;
    return GetActorTransform().TransformPosition(P*100.);
}
FVector ASurveyPort::PassengerEye() const {return Car->GetComponentTransform().TransformPosition(FVector(260.,0.,304.));}
int ASurveyPort::NearbyStation(const FVector& P) const
{
    for(int I=0;I<2;++I) if(FVector::DistSquared(P,StationExit(I!=0))<FMath::Square(1400.)) return I;
    return INDEX_NONE;
}
bool ASurveyPort::RequestTrip(int Station)
{
    if(IsMoving() || (Station!=0 && Station!=1)) return false;
    const bool Occupied=(Station==int(bCityBound));
    bCityBound=!bCityBound; Progress=0.; PositionCar();
    return Occupied;
}
void ASurveyPort::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    BuildDistricts();
    PositionCar();
}
void ASurveyPort::BuildDistricts()
{
    TArray<FTransform> Parts[LayerCount];
    auto Block=[&](ELayer L,double E,double N,double Base,double W,double D,double H,double Yaw=0.){
        Parts[L].Emplace(FRotator(0,Yaw,0),FVector(E,N,Base+H*.5)*100.,FVector(W,D,H));
    };
    auto Beam=[&](ELayer L,FVector A,FVector B,double Width,double Depth){
        Parts[L].Emplace((B-A).Rotation(),(A+B)*50.,FVector((B-A).Size()+.08,Width,Depth));
    };
    auto Pad=[&](double E,double N,double W,double D,double Z){
        Block(Asphalt,E,N,Z-.8,W,D,.8);
        for(int S:{-1,1}){
            Block(Paint,E,N+S*D*.39,Z,W*.62,.45,.04);
            Block(Paint,E+S*W*.40,N,Z,.45,D*.60,.04);
            Block(Paint,E+S*W*.052,N,Z,.85,D*.21,.04);
            for(int T:{-1,1})Block(IceLight,E+S*W*.44,N+T*D*.43,Z,2.7,.55,.21);
        }
        Block(Paint,E,N,Z,W*.11,.85,.04);
    };
    // Interstellar terminal: three light stands, four satellite concourses with
    // four heavy stands each, connected service aprons and open repair hangars.
    Block(Concrete,0,0,-1,86,192,1.21);
    for(int I=0;I<19;++I){
        const FVector P=GetActorTransform().InverseTransformPosition(PadPosition(I))/100.;
        Pad(P.X,P.Y,I<3?54.:119.,I<3?50.:77.,P.Z);
    }
    for(int S:{-1,1}){
        Block(Glass,42,S*62,0,22,77,13);
        Block(Shell,42,S*62,13,29,84,1.2);
        Block(Asphalt,-308,S*103,Ground(-308,S*103)-2,580,25,3.);
        for(int Wing=0;Wing<2;++Wing){
            const double E=-145.-317.*Wing,N=S*202.;
            double G=Ground(E,N);
            for(int A:{-1,1})for(int B:{-1,1}) G=FMath::Max(G,Ground(E+A*142.,N+B*101.));
            G+=.6;
            Block(Concrete,E,N,G-13,284,202,13.5);
            Block(Glass,E,N,G+.5,250,22,17);
            Block(Shell,E,N,G+17.5,265,31,2.2);
            for(int J:{-1,1}) for(int K:{-1,1}){
                const double X=E+J*69.,Y=N+K*58.;

                Block(Alloy,X,Y-K*35.,G+4,5.5,18,4);
            }
        }
        // Cargo yard and maintenance sheds, with their doors facing the aprons.
        for(int I=0;I<3;++I){
            const double E=-107.-158.*I,N=350.*S,G=Ground(E,N);
            Block(Concrete,E,N+34*S,G-2,130,3,31);
            for(int K:{-1,1})Block(Alloy,E+K*64,N,G-2,3,70,31);
            Block(Shell,E,N,G+29,135,75,2.6);
            Block(AmberLight,E,N-35*S,G+28,119,.6,.48);
        }
    }
    Block(Mast,-65,78,0,14,14,65);Block(Drum,-65,78,64,31,31,9);
    Block(Shell,-65,78,73,30,29,1.6,22);Block(Mast,-65,78,74,1.4,1.4,17);
    // Mixed-use blocks are distinct, non-overlapping 190 m parcels on a 200 m
    // grid. Each has street frontage, an accessible court and actual buildings.
    FRandomStream Plan(183907);
    for(int Col=-24;Col<=24;++Col)for(int Row=-22;Row<=22;++Row){
        const double X=CityStation+200.*Col,Y=Row*200.;
        const double R=FMath::Sqrt(FMath::Square(Col/24.)+FMath::Square(Row/21.));
        const double Edge=1.+.055*FMath::Sin(3.*FMath::Atan2(Y,X-CityStation));
        if(R>Edge || Row==0) continue; // reserved cross-city transit promenade
        const double Core=1.-FMath::SmoothStep(.12,.96,R);
        const double G=Ground(X,Y);
        // Tilt paving with the local survey; independent building bases follow grade.
        const FVector Along(1.,0.,(Ground(X+95,Y)-Ground(X-95,Y))/190.);
        const FVector Across(0.,1.,(Ground(X,Y+95)-Ground(X,Y-95))/190.);
        const FQuat Grade=FRotationMatrix::MakeFromXY(Along,Across).ToQuat();
        Parts[BlockDeck].Emplace(Grade,FVector(X,Y,G-.95)*100.,FVector(190,190,2.4));
        Beam(Asphalt,{X-100,Y-100,Ground(X-100,Y-100)+.05},{X+100,Y-100,Ground(X+100,Y-100)+.05},10,.5);
        Beam(Asphalt,{X-100,Y-100,Ground(X-100,Y-100)+.05},{X-100,Y+100,Ground(X-100,Y+100)+.05},10,.5);
        const int Sector=(FMath::Abs(Col/4)+2*FMath::Abs(Row/4))%4;
        const bool Commons=(Col%6==0 && Row%5==1) || (Col==0 && Row==-1);
        if(Commons){
            Block(Drum,X,Y,G-1,142,142,4);
            Block(Dome,X,Y,G-24,131,131,54);
            for(int S:{-1,1})Block(Shell,X+S*73,Y,G,20,38,8);
            continue;
        }
        const int Count=R<.48?6:R<.76?4:3;
        for(int B=0;B<Count;++B){
            const int NX=Count==6?3:2;
            const double E=X+(B%NX-(NX-1)*.5)*(NX==3?55.:84.)+Plan.FRandRange(-4.,4.);
            const double N=Y+((B/NX)-.5)*81.+Plan.FRandRange(-5.,5.);
            const double Z=Ground(E,N)+.3;
            const double W=Plan.FRandRange(29.,49.),D=Plan.FRandRange(35.,60.);
            const double H=(15.+225.*Core*Core)*Plan.FRandRange(.60,1.1);
            if(Sector==2 && R>.3){
                Block(Concrete,E,N,Z-2,W+9,D+8,6);
                Block(Drum,E,N,Z+4,W,D,H*.73);
                Block(Dome,E,N,Z+H*.73,W*1.02,D*1.02,8.);
            }else{
                Block(Concrete,E,N,Z-2,W+6,D+6,7);
                Block(Glass,E,N,Z+5,W,D,H*.72);
                Block(Shell,E,N,Z+5+H*.72,W+2,D+2,1.5);
                Block(Glass,E+1,N,Z+6.5+H*.72,W*.78,D*.83,H*.28);
                Block(Shell,E+1,N,Z+6.5+H,W*.83,D*.9,1.8);
                if(Core>.55)Block(Alloy,E-W*.48,N+D*.38,Z+5,2.4,3.2,H*.86);
            }
        }
    }
    // Civic commons at the end of the express, crowned by a stepped beacon.
    const double Civic=Ground(CityStation,78.);
    for(int Tier=0;Tier<5;++Tier){
        const double W=81.-12.*Tier;
        Block(Drum,CityStation,78.,Civic+Tier*80.,W,W*.77,81.);
        Block(Shell,CityStation,78.,Civic+Tier*80.+78.,W*1.03,W*.82,2.8,18.);
    }
    Block(Mast,CityStation,78.,Civic+400.,2,2,37);
    for(int I=0;I<Spans;++I){
        const FVector A=RailPoint(I),B=RailPoint(I+1);
        Beam(Alloy,A-FVector(0,0,1.15),B-FVector(0,0,1.15),5.6,2.3);
        for(int S:{-1,1}) Beam(IceLight,A+FVector(0,S*2.58,.04),B+FVector(0,S*2.58,.04),.19,.14);
        const double Z=Ground(A.X,A.Y);
        if(A.Z-Z>2.)Block(Concrete,A.X,A.Y,Z-1,3.3,4.,A.Z-Z);
    }
    for(int I:{0,Spans}){
        const FVector P=RailPoint(I); const double Z=Ground(P.X,P.Y);
        Block(Concrete,P.X,P.Y+7,Z-.9,52,9,1.15);
        Block(Shell,P.X,P.Y+7,Z+6.5,55,12,.65);
        for(int S:{-1,1})Block(Alloy,P.X+S*20,P.Y+10.6,Z,1.,1.,6.5);
        Block(AmberLight,P.X,P.Y+3.4,Z+.25,48,.32,.07);
    }
    for(int I=0;I<LayerCount;++I){
        auto* L=DistrictGeometry[I].Get();
        const FString Path=FString::Printf(TEXT("/Game/Survey/Port/M_%s"),Materials[I]);
        if(auto* M=LoadObject<UMaterialInterface>(nullptr,*Path))L->SetMaterial(0,M);
        L->ClearInstances();L->AddInstances(Parts[I],false,false,false);
    }
    PositionCar();
}
