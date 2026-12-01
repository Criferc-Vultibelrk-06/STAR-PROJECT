#include "SurveyPort.h"
#include "ProceduralMeshComponent.h"
#include "SurveyTerrain.h"
#include "Components/TextRenderComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
enum ELayer { Concrete,Glass,Alloy,Bronze,Asphalt,IceLight,AmberLight,Paint,Drum,Mast,Shell,Dome,BlockDeck,Terrazzo,Enamel,Steel,Pane,Rubber,RoutePylon,CivicBeacon,MarketBeacon,HomeBeacon,Ceramic,Solar,PorcelainRing,LeafBlade,LeafVein,PalmBark,LayerCount };
const TCHAR* const PortComponentNames[]={TEXT("Concrete"),TEXT("Glass"),TEXT("Alloy"),TEXT("Bronze"),TEXT("Asphalt"),TEXT("IceLight"),TEXT("AmberLight"),TEXT("Paint"),TEXT("Drum"),TEXT("Mast"),TEXT("Shell"),TEXT("Dome"),TEXT("BlockDeck"),TEXT("Terrazzo"),TEXT("Enamel"),TEXT("Steel"),TEXT("Pane"),TEXT("Rubber"),TEXT("RoutePylon"),TEXT("CivicBeacon"),TEXT("MarketBeacon"),TEXT("HomeBeacon"),TEXT("Ceramic"),TEXT("Solar"),TEXT("PorcelainRing"),TEXT("LeafBlade"),TEXT("LeafVein"),TEXT("PalmBark")};
const TCHAR* const Materials[]={TEXT("CastStone"),TEXT("CivicFacade"),TEXT("Alloy"),TEXT("Bronze"),TEXT("Asphalt"),TEXT("IceLight"),TEXT("AmberLight"),TEXT("Paint"),TEXT("SolarRibbon"),TEXT("Alloy"),TEXT("ZincCladding"),TEXT("SolarRibbon"),TEXT("Plaza"),TEXT("Terrazzo"),TEXT("Enamel"),TEXT("Steel"),TEXT("Pane"),TEXT("Rubber"),TEXT("RoutePylon"),TEXT("CivicBeacon"),TEXT("MarketBeacon"),TEXT("HomeBeacon"),TEXT("PolarCeramic"),TEXT("SolarRibbon"),TEXT("PolarCeramic"),TEXT("LeafBlade"),TEXT("LeafVein"),TEXT("PalmBark")};
// East, north and elevation are in metres in the airport tangent frame.
double Ground(double East,double North)
{
    const FVector N=FVector(SurveyTerrain::MeanRadius,East*100.,North*100.).GetSafeNormal();
    return (N.X*SurveyTerrain::GroundRadius(N)-SurveyTerrain::MeanRadius)*.01;
}
}
FVector ASurveyPort::LegacyPadPosition(int Index) const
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
namespace
{
constexpr double HangarHallNorth=196.;
double WingFloor(double X)
{
    double Height=Ground(X,HangarHallNorth);
    for(int E=-3;E<=3;++E) for(int N=-3;N<=3;++N)
        Height=FMath::Max(Height,Ground(X+E*62.,HangarHallNorth+N*37.));
    return Height+.65;
}
double WingEast(int Wing){return Wing==0?-325.:410.;}
}
FVector ASurveyPort::PadPosition(int Index) const
{
    Index=FMath::Clamp(Index,0,HangarCount-1);
    const double Wing=WingEast(Index/6);
    const FVector Local(Wing+(Index%3-1)*122.,HangarHallNorth+((Index%6)<3?-1.:1.)*61.,WingFloor(Wing));
    return GetActorTransform().TransformPosition(Local*100.);
}
FVector ASurveyPort::RailPoint(int Index)
{
    const double T=double(Index)/Spans;
    // Tie the new throats into the existing surveyed alignment within the first/last 500 m.
    constexpr double OldAbutment=74.;
    const double Chainage=FMath::Lerp(OldAbutment,CityStation,T);
    const double AirportBlend=1.-FMath::SmoothStep(0.,500.,Chainage-OldAbutment);
    const double CityBlend=1.-FMath::SmoothStep(0.,500.,CityStation-Chainage);
    const double E=Chainage+(AirportStation-OldAbutment)*AirportBlend;
    const double Curve=FMath::Clamp((E-220.)/9400.,0.,1.);
    const double N=5.*AirportBlend-44.*CityBlend-660.*FMath::Square(FMath::Sin(PI*Curve));
    const double Lift=18.*FMath::SmoothStep(0.,550.,FMath::Min(E-AirportStation,CityStation-E));
    // Survey the whole civic hall, including the rear portal. The ground rises north
    // of the track; a track-centre elevation alone would bury the lobby paving.
    static const double CivicRise=[]{
        double Highest=Ground(CityStation,-44.);
        for(double East=-24.;East<=24.;East+=4.)
            for(double North=0.;North<=76.;North+=4.)
                Highest=FMath::Max(Highest,Ground(CityStation+East,-44.+North));
        return Highest-Ground(CityStation,-44.)+.40;
    }();
    return FVector(E,N,Ground(E,N)+.55+Lift+CivicRise*CityBlend+82.*FMath::SmoothStep(CityStation-1800.,CityStation-180.,E));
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
        auto* L=CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(PortComponentNames[I]);
        L->SetupAttachment(RootComponent);
        L->SetStaticMesh((I==Dome || I==LeafBlade || I==LeafVein)?Sphere.Object:(I==Drum || I==Mast || I==PorcelainRing || I==PalmBark)?Cylinder.Object:Box.Object);
        L->SetMobility(EComponentMobility::Static);
        L->SetCollisionProfileName(TEXT("BlockAll"));
        L->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        if(I==Paint || I==IceLight || I==AmberLight || (I>=CivicBeacon && I<=HomeBeacon) || I==LeafBlade || I==LeafVein) L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        L->SetCanEverAffectNavigation(false);
        DistrictGeometry.Add(L);

    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> SignInk(TEXT("/Engine/EngineMaterials/UnlitText"));
    for(bool City:{false,true}){
        const FVector Stop=RailPoint(City?Spans:0);
        for(int Label=0;Label<3;++Label){
            auto* Text=CreateDefaultSubobject<UTextRenderComponent>(*FString::Printf(TEXT("StationSign%d_%d"),int(City),Label));
            Text->SetupAttachment(RootComponent);
            Text->SetHorizontalAlignment(EHTA_Center);
            Text->SetVerticalAlignment(EVRTA_TextCenter);
            const double Lobby=City?29.:18.5;
            const FVector Offset=Label==0?FVector(0,Lobby-.31,6.18):Label==1?FVector(0,Lobby-.31,7.15):FVector(0,Lobby+.31,6.7);
            Text->SetRelativeLocation((Stop+Offset)*100.);
            Text->SetRelativeRotation(FRotator(0,Label==2?90.:-90.,0));
            if(SignInk.Succeeded())Text->SetTextMaterial(SignInk.Object);
            Text->SetWorldSize(Label==1?42.f:76.f);
            Text->SetTextRenderColor(Label==1?FColor(243,183,88):FColor::White);
            Text->SetText(FText::FromString(Label==0?(City?TEXT("CIVIC COMMONS"):TEXT("MERIDIAN TERMINAL")):
                Label==1?(City?TEXT("01   /   CIVIC HALL"):TEXT("02   /   NORTH ARRIVALS")):TEXT("EXPRESS   /   PLATFORM")));
        }
    }
    Glazing=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ContinuousGlazing"));
    GlazedFloor=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("MetroDeck"));
    for(auto* Skin:{Glazing.Get(),GlazedFloor.Get()}){
        Skin->SetupAttachment(RootComponent); Skin->SetMobility(EComponentMobility::Static);
        Skin->SetCollisionProfileName(TEXT("BlockAll")); Skin->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Skin->bUseComplexAsSimpleCollision=true;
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
    if(InteriorStops.IsEmpty()) BuildDistricts();
    CreateMetroServices();
    LabelInteriorStops();
    RefreshPlatformBoards();
    PositionCar();
}
void ASurveyPort::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    AdvanceMetroServices(DeltaSeconds);
    BoardClock+=DeltaSeconds;
    if(BoardClock>=.25){BoardClock=0.;RefreshPlatformBoards();}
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
    FVector P=RailPoint(City?Spans:0); P.Y+=5.2; P.Z+=1.45; // deck top is 30 cm below the guideway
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
    // Placed actors authored before a layer existed may deserialize the old array length.
    DistrictGeometry.SetNum(LayerCount);
    for(int I=0;I<LayerCount;++I)
        DistrictGeometry[I]=CastChecked<UHierarchicalInstancedStaticMeshComponent>(GetDefaultSubobjectByName(PortComponentNames[I]));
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
    // Each enclosed wing has three open-top flight wells on either side of its passenger hall.
    for(int Wing=0;Wing<2;++Wing){
        const double X=WingEast(Wing),Y=HangarHallNorth,Z=WingFloor(X);
        Block(Terrazzo,X,Y,Z-.7,366,24,.7);
        Block(Shell,X,Y,Z+119.4,366,24,.6);
        for(int S:{-1,1}){
            if((Wing==0 && S==1) || (Wing==1 && S==-1)){
                for(int Edge:{-1,1})Block(Enamel,X+S*182.6,Y+Edge*8.5,Z,.8,7.,120.);
                Block(Enamel,X+S*182.6,Y,Z+5.,.8,10.,115.);
            }else Block(Enamel,X+S*182.6,Y,Z,.8,24,120.);
            for(int Col=0;Col<3;++Col){
                const double E=X+(Col-1)*122.,N=Y+S*61.;
                Pad(E,N,122.,98.,Z);
                if(Wing==0 && Col==0 && S<0){
                    // Outline the open well at roof height. Keep the descent column free.
                    for(int Side:{-1,1}){
                        Block(AmberLight,E+Side*59.2,N,Z+120.1,.65,93.,.22);
                        Block(AmberLight,E,N+Side*47.4,Z+120.1,118.,.65,.22);
                        for(int Step=-2;Step<=2;++Step)
                            Block(IceLight,E+Side*57.5,N+Step*19.,Z+120.3,1.8,4.,.30);
                    }
                    // Paint a 22 m-high 01 on the pad, readable from final approach.
                    for(int Side:{-1,1}){
                        Block(Paint,E-32.+Side*5.5,N-16.,Z+.035,1.6,22.,.05);
                        Block(Paint,E-32.,N-16.+Side*10.3,Z+.035,11.,1.6,.05);
                    }
                    Block(Paint,E-16.,N-16.,Z+.035,2.,22.,.05);
                    Block(Paint,E-17.8,N-6.,Z+.035,5.4,1.7,.05);
                    for(int Step=0;Step<6;++Step){
                        for(int Side:{-1,1})
                            Block(IceLight,E+Side*2.,N+10.+Step*6.,Z+.025,.13,3.2,.04);
                    }
                }
                Block(Concrete,E,N+S*48.6,Z,122,.8,120.);
                for(int Side:{-1,1}){
                    if(Col==0 || Side==1) Block(Concrete,E+Side*60.6,N,Z,.8,98,120.);
                    Block(Enamel,E+Side*32.,Y+S*12.,Z,58.,.65,120.);
                    Block(Steel,E+Side*3.0,Y+S*12.,Z,.18,.90,4.4);
                }
                Block(Enamel,E,Y+S*12.,Z+4.4,6.,.65,115.6);
                Block(AmberLight,E,Y+S*12.,Z+4.29,6.,.75,.11);
                Block(IceLight,E,Y+S*10.,Z+28.8,104.,.22,.15);
            }
        }
    }
    Block(Shell,42,62,26.,29,84,1.2);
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
        if(InteriorParcel(X,Y))continue;
        const double Roof=MetroRoofLimit(X,Y);
        const double Core=1.-FMath::SmoothStep(.12,.96,R);
        const double G=Ground(X,Y);
        // Tilt paving with the local survey; independent building bases follow grade.
        const FVector Along(1.,0.,(Ground(X+95,Y)-Ground(X-95,Y))/190.);
        const FVector Across(0.,1.,(Ground(X,Y+95)-Ground(X,Y-95))/190.);
        const FQuat Grade=FRotationMatrix::MakeFromXY(Along,Across).ToQuat();
        auto Pave=[&]{
            Parts[BlockDeck].Emplace(Grade,FVector(X,Y,G-.95)*100.,FVector(190,190,2.4));
            Beam(Asphalt,{X-100,Y-100,Ground(X-100,Y-100)+.05},{X+100,Y-100,Ground(X+100,Y-100)+.05},10,.5);
            Beam(Asphalt,{X-100,Y-100,Ground(X-100,Y-100)+.05},{X-100,Y+100,Ground(X-100,Y+100)+.05},10,.5);
        };
        const int Sector=(FMath::Abs(Col/4)+2*FMath::Abs(Row/4))%4;
        const bool Commons=(Col%6==0 && Row%5==1) || (Col==0 && Row==-1);
        if(Commons && Roof>G+215.){
            Pave();
            const double Height=R<=.88?204.:60.;
            const double Cap=Height*.40,Spring=G+Height-Cap;
            Block(Drum,X,Y,G-1,133.,133.,Spring-G+1.);
            Block(Dome,X,Y,Spring-Cap,131.,131.,2.*Cap);
            for(double T:{.84,.93,.985})
                Block(PorcelainRing,X,Y,G+(Spring-G)*T,135.,135.,2.0);
            for(int S:{-1,1})Block(Shell,X+S*73,Y,G,20,38,R<=.88?158.:26.);
            continue;
        }
        const int Count=R<.48?6:R<.76?4:3;
        bool Developed=false;
        for(int B=0;B<Count;++B){
            const int NX=Count==6?3:2;
            const double E=X+(B%NX-(NX-1)*.5)*(NX==3?55.:84.)+Plan.FRandRange(-4.,4.);
            const double N=Y+((B/NX)-.5)*81.+Plan.FRandRange(-5.,5.);
            const double Z=Ground(E,N)+.3;
            const double W=Plan.FRandRange(29.,49.),D=Plan.FRandRange(35.,60.);
            const double Raw=(42.+176.*(1.-R)+242.*Core)*Plan.FRandRange(.72,1.18);
            const double Typical=R<=.88?FMath::Clamp(Raw,180.+68.*Core,510.):Raw;
            const double H=FMath::Min(Typical,Roof-Z-11.);
            if(H<Typical*.7)continue;
            Developed=true;
            const int Form=FMath::Abs(Col*17+Row*11+B*7)%7;
            const double Height=H*(.62+.38*(.5+.5*FMath::Cos(Col*.85+Row*.64+B*2.3)));
            Block(Concrete,E,N,Z-2,W+5,D+5,6);
            // A glazed occupied podium sits under each of the three tower silhouettes.
            Block(Glass,E,N,Z+4,W*.95,D*.95,4.6);
            Block(Ceramic,E,N,Z+8.6,W+3,D+3,1.8);
            const double Base=Z+10.4, Rise=FMath::Max(12.,Height-17.);
            if(Form==0 && Core>.45){
                // Split shafts and a bridging crown leave a real slot through the tower.
                for(int S:{-1,1}){
                    Beam(Ceramic,{E+S*W*.36,N,Base},{E+S*W*.25,N,Base+Rise*.84},D*.85,W*.23);
                    Beam(Solar,{E+S*W*.36,N-D*.43,Base+3.},{E+S*W*.25,N-D*.43,Base+Rise*.84},1.3,W*.105);
                }
                Block(Solar,E,N,Base+Rise*.78,W*.62,D*.80,Rise*.12);
                Block(Ceramic,E,N,Base+Rise*.90,W*.68,D*.84,Rise*.06);
            }else if(Form<3){
                Block(Drum,E,N,Base,W,D,Rise*.80);
                Block(Dome,E,N,Base+Rise*.80-2.,W,D,4.);
                for(double T:{.20,.49,.76})Block(PorcelainRing,E,N,Base+Rise*T,W+1.3,D+1.3,2.2);
                Block(PorcelainRing,E,N,Base+Rise*.80+1.8,W*.64,D*.64,3.);
                Block(Mast,E+W*.12,N,Base+Rise*.80+4.8,.75,.75,Rise*.12);
            }else{
                Block(Solar,E,N,Base,W,D,Rise*.72);
                for(int S:{-1,1})
                    Block(Ceramic,E+S*W*.475,N+D*.19,Base,W*.078,D*.60,Rise*.74);
                Block(Shell,E,N,Base+Rise*.72,W+1.,D+1.,1.3);
                Block(Solar,E-W*.07,N,Base+Rise*.72+1.3,W*.73,D*.86,Rise*.19);
                Block(Ceramic,E-W*.07,N,Base+Rise*.91+1.3,W*.79,D*.90,2.1);
                if(Form==5)Beam(Ceramic,{E-W*.40,N+D*.38,Base+Rise*.84},{E+W*.27,N+D*.38,Base+Rise*.99},2.2,2.);
                if(Form==6)Block(Mast,E-W*.19,N,Base+Rise*.91+3.3,.9,.9,Rise*.07);
            }
        }
        if(Developed)Pave();
    }
    // Civic commons at the end of the express, crowned by a stepped beacon.
    const double Civic=Ground(CityStation,78.);
    Block(Mast,CityStation,78.,Civic+HubRoof,4,4,SpireHeight);
    for(int I=0;I<Spans;++I){
        const FVector A=RailPoint(I),B=RailPoint(I+1);
        if(I>0){
            const FVector Tangent=(B-RailPoint(I-1)).GetSafeNormal();
            Beam(Alloy,A-Tangent*2.-FVector(0,0,.24),A+Tangent*2.-FVector(0,0,.24),5.55,.48);
        }
        Beam(Alloy,A-FVector(0,0,1.15),B-FVector(0,0,1.15),5.6,2.3);
        for(int S:{-1,1}) Beam(IceLight,A+FVector(0,S*2.58,.04),B+FVector(0,S*2.58,.04),.19,.14);
        const double Z=Ground(A.X,A.Y);
        if(A.Z-Z>2.)Block(Concrete,A.X,A.Y,Z-1,3.3,4.,A.Z-Z);
    }
    // Open-sided platforms share a continuous finished floor with their host lobby.
    for(int I:{0,Spans}){
        const bool City=I!=0;
        const FVector Rail=RailPoint(I);
        const double X=Rail.X, Y=Rail.Y, Floor=Rail.Z-.30;
        const double HallEnd=City?72.:93.; // measured north from platform centreline
        auto Piece=[&](ELayer Mat,double E,double N,double Z,double W,double D,double H){
            Block(Mat,X+E,Y+N,Floor+Z,W,D,H);
        };
        auto Rod=[&](ELayer Mat,FVector A,FVector B,double W,double H){
            const FVector Origin(X,Y,Floor);
            Beam(Mat,Origin+A,Origin+B,W,H);
        };
        Piece(Terrazzo,0,8,-.65,48,11,.65);
        Piece(Terrazzo,0,(13.5+HallEnd)*.5,-.65,20,HallEnd-13.5,.65);
        Piece(Enamel,0,6,6.7,50,18,.36);
        Piece(Steel,0,-2.8,6.59,50,.30,.48);
        Piece(AmberLight,0,2.9,.014,47,.13,.018);
        // Platform screen and eaves; the track face and both ends remain open.
        for(int Side:{-1,1}){
            Piece(Enamel,Side*16.6,13.26,0,13.2,.38,.98);
            Piece(Pane,Side*16.6,13.26,.98,13.2,.10,4.9);
            Piece(Steel,Side*16.6,13.26,5.88,13.2,.20,.21);
            for(int Bay=0;Bay<6;++Bay){
                double E=Side*(10.15+Bay*2.56);
                Piece(Steel,E,13.26,.96,.10,.17,5.);
            }
            for(int Bay=0;Bay<3;++Bay){
                double E=Side*(3.+Bay*8.);
                Piece(Steel,E,11.75,0,.38,.48,6.68);
                Rod(Steel,{E,11.75,4.5},{E,8.3,6.62},.23,.24);
                Piece(Steel,E,6.4,6.40,.18,17.3,.25);
            }
            // Cantilever benches with separated slats, kick plates and armrests.
            for(int Bay=0;Bay<2;++Bay){
                double E=Side*(12.+Bay*6.);
                for(int Leg:{-1,1})Piece(Steel,E+Leg*1.15,10.4,0,.13,.58,.46);
                for(int Slat=0;Slat<4;++Slat)Piece(Enamel,E,10.12+Slat*.15,.46,3.15,.13,.085);
                Piece(Enamel,E,10.72,.69,3.15,.11,.31);
            }
            Piece(IceLight,Side*12.,6.3,6.36,21.,.15,.05);
        }
        for(int Side:{-1,1}){
            Parts[RoutePylon].Emplace(FRotator(0,Side>0?180.:0.,0),FVector(X+Side*7.2,Y+10.3,Floor)*100.,FVector::OneVector);
        }
        // Raised warning pads and short drainage slots stay below shoe height.
        for(int K=-45;K<=45;++K){
            for(int Row=0;Row<2;++Row)Piece(Rubber,K*.5,3.31+Row*.21,.004,.27,.095,.022);
        }
        // A glazed gallery crosses the seam between station and building. Its central
        // six-metre aisle runs all the way through the lobby to an open expansion portal.
        const double Lobby=City?29.:18.5;
        Piece(Enamel,0,(13.5+Lobby)*.5,6.22,20.8,Lobby-13.5,.32);
        for(int Side:{-1,1}){
            Piece(Pane,Side*9.85,(13.5+Lobby)*.5,.32,.10,Lobby-13.5,5.85);
            Piece(Steel,Side*9.85,(13.5+Lobby)*.5,0,.32,Lobby-13.5,.32);
            Piece(Enamel,Side*9.9,(Lobby+HallEnd)*.5,0,.35,HallEnd-Lobby,1.);
            Piece(Pane,Side*9.9,(Lobby+HallEnd)*.5,1.,.12,HallEnd-Lobby,7.1);
            for(double N=14.;N<HallEnd;N+=4.){
                Piece(Steel,Side*9.87,N,.12,.28,.24,N<Lobby?6.12:8.);
                if(N>=Lobby)Piece(Steel,Side*9.4,N,7.5,1.25,.25,.3);
            }
            for(double N:{Lobby,HallEnd}){
                Piece(Enamel,Side*6.65,N,0,6.65,.52,2.1);
                Piece(Pane,Side*6.65,N,2.1,6.65,.13,3.);
                Piece(Steel,Side*3.25,N,0,.22,.54,5.1);
                Piece(Steel,Side*6.65,N,5.1,6.65,.52,.25);
            }
            Piece(Steel,Side*9.6,(Lobby+HallEnd)*.5,8.14,.58,HallEnd-Lobby,.42);
            Piece(IceLight,Side*3.8,(Lobby+HallEnd)*.5,8.12,.18,HallEnd-Lobby,.06);
            // Twin colours provide a continuous wayfinding band at each entrance.
            Piece(City?IceLight:AmberLight,Side*3.5,(13.5+HallEnd)*.5,.004,.075,HallEnd-13.5,.01);
        }
        Piece(Enamel,0,(Lobby+HallEnd)*.5,8.57,20.6,HallEnd-Lobby+.6,.38);
        Piece(Enamel,0,Lobby,5.35,20.,.55,3.21);
        Piece(Enamel,0,HallEnd,5.35,20.,.55,3.21);
        // The city uses a bronze civic arcade. The airport has passenger service desks,
        // flight information displays and access panels along the outer edges of the hall.
        for(int Side:{-1,1}){
            for(double N=Lobby+5.;N<HallEnd-2.;N+=City?8.:12.){
                if(City){
                    Piece(Bronze,Side*8.96,N,.12,.56,.54,5.65);
                    Rod(Bronze,{Side*8.96,N,5.7},{Side*6.4,N,8.36},.51,.36);
                    Piece(Steel,Side*8.95,N,0,.85,.80,.17);
                    Piece(Enamel,Side*8.25,N+2.4,.12,1.75,3.1,.43);
                    Piece(Steel,Side*8.25,N+2.4,.55,1.81,3.16,.075);
                }else{
                    Piece(Enamel,Side*7.6,N,.08,2.2,4.15,.94);
                    Piece(Steel,Side*7.6,N,1.02,2.34,4.28,.085);
                    Piece(Alloy,Side*7.6,N+.60,1.10,.25,.24,.39);
                    Piece(Glass,Side*7.6,N+.60,1.46,.09,1.2,.66);
                    Piece(AmberLight,Side*6.49,N,.76,.045,3.8,.075);
                }
            }
            for(double N=Lobby+4.;N<HallEnd-1.;N+=6.){
                Piece(Steel,Side*6.65,N,8.43,3.0,.62,.12);
                for(int Slat=0;Slat<6;Slat++)
                    Piece(Enamel,Side*6.65-1.12+Slat*.43,N,8.37,.19,.52,.06);
            }
        }
        // Lobby-level structure under the existing tower or terminal roof.
        for(int Side:{-1,1}){
            if(City){
                for(double N:{34.,55.,70.})Piece(Concrete,Side*18.,N,-1.,2.,2.,13.);
                Piece(Shell,Side*23.,52.,2.3,1.,37.,6.);
            }else{
                for(double N:{22.,52.,86.})Piece(Steel,Side*10.5,N,0,.65,.65,13.);
            }
        }
    }
    for(int I=0;I<LayerCount;++I){
        auto* L=DistrictGeometry[I].Get();
        if(I==RoutePylon){
            if(auto* Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Survey/Port/SM_RoutePylon"))) L->SetStaticMesh(Mesh);
            L->ClearInstances();L->AddInstances(Parts[I],false,false,false);
            continue;
        }
        const FString Path=FString::Printf(TEXT("/Game/Survey/Port/M_%s"),Materials[I]);
        if(auto* M=LoadObject<UMaterialInterface>(nullptr,*Path))L->SetMaterial(0,M);
        L->ClearInstances();L->AddInstances(Parts[I],false,false,false);
    }
    BuildInteriors();
    PositionCar();
}
