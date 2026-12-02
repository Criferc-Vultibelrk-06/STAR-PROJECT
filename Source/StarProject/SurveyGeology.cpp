#include "SurveyGeology.h"
#include "SurveyTerrain.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
enum ERock { Basalt, Slab, Ledge, Blade, Talus, Chip, Count };
const TCHAR* Names[] = {TEXT("BasaltBlock"), TEXT("BrokenSlab"), TEXT("BeddedLedge"),
                       TEXT("Blade"), TEXT("Talus"), TEXT("Chip")};
const FVector Basin = FVector(.89,.42,-.17).GetSafeNormal();
const FVector Ridge = FVector(1,.34,.09).GetSafeNormal();

FVector Offset(const FVector& Up, double East, double North)
{
    FVector Along = FVector::CrossProduct(FVector::ZAxisVector, Up).GetSafeNormal();
    if (Along.IsNearlyZero()) Along = FVector::YAxisVector;
    return (Up*SurveyTerrain::MeanRadius + Along*East + FVector::CrossProduct(Up,Along)*North).GetSafeNormal();
}
}
ASurveyGeology::ASurveyGeology()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("GeologyOrigin")));
    for (int I=0; I<Count; ++I)
    {
        auto* Layer = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(Names[I]);
        Layer->SetupAttachment(RootComponent);
        const FString Path = FString::Printf(TEXT("/Game/Survey/Geology/%s"), Names[I]);
        ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(*Path);
        Layer->SetStaticMesh(Mesh.Object);
        Layer->SetMobility(EComponentMobility::Static);
        Layer->SetCollisionProfileName(TEXT("BlockAll"));
        Layer->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        if (I==Chip) Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Layer->SetCullDistances(0,I==Chip ? 6100 : I==Talus ? 17000 : 92000);
        Layer->SetCanEverAffectNavigation(false);
        Beds.Add(Layer);
    }
    RootComponent->SetMobility(EComponentMobility::Static);
}

void ASurveyGeology::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Populate();
}
void ASurveyGeology::BeginPlay()
{
    Super::BeginPlay();
    Populate();
}
void ASurveyGeology::Populate()
{
    if (Beds[Basalt]->GetInstanceCount()>0) return;
    FRandomStream Random(781121);
    TArray<FTransform> Batch[Count];
    auto Place = [&](ERock Kind,const FVector& Direction,double Scale,double Strike) {
        const FVector Up=Direction.GetSafeNormal();
        const double Ground=SurveyTerrain::GroundRadius(Up);
        const FVector At=Up*Ground;
        if(Up.X>.9 && At.Y>-7200. && At.Y<28200. && FMath::Abs(At.Z)<11200.) return;
        // Keep the landing apron and its eastbound exit clear for the hull and astronaut.
        const bool OnApproach=Up.X>.94 && Up.Y>-.035 && Up.Y<.245;
        const double Radius=Scale*(Kind==Ledge ? 270. : Kind==Slab ? 170. : 130.);
        if (OnApproach && FMath::Abs(Up.Z)*Ground<480.+Radius && Kind!=Chip) return;
        if (Kind==Chip && Up.X>.99 && FMath::Abs(At.Y)<5500. && FMath::Abs(At.Z)<10500.) return;
        const FVector Normal=SurveyTerrain::Normal(Up);
        const FQuat Basis=FRotationMatrix::MakeFromZX(Normal,FVector::ZAxisVector.Equals(Normal,.01)
            ? FVector::YAxisVector : FVector::VectorPlaneProject(FVector(.17,.35,1),Normal).GetSafeNormal()).ToQuat();
        const FVector Size(Scale*Random.FRandRange(.82,1.22),Scale*Random.FRandRange(.82,1.14),
                           Scale*Random.FRandRange(.78,1.18));
        Batch[Kind].Emplace(FQuat(Normal,Strike)*Basis,Up*Ground,Size);
    };
    // Bedding follows a common strike within each exposure; debris spreads downslope.
    for (int Clump=0;Clump<1250;++Clump)
    {
        const double Z=Random.FRandRange(-1.,1.), Angle=Random.FRand()*2.*PI;
        const double R=FMath::Sqrt(1.-Z*Z);
        const FVector Site(R*FMath::Cos(Angle),R*FMath::Sin(Angle),Z);
        const double Strike=Random.FRand()*2.*PI;
        const bool Low=SurveyTerrain::GroundRadius(Site)<SurveyTerrain::MeanRadius-280.;
        const bool Exposed=FVector::DotProduct(Site,SurveyTerrain::Normal(Site))<.997 || Clump%17==0;
        Place(Exposed ? Ledge : Low ? Slab : Basalt,Site,Random.FRandRange(.45,1.38),Strike);
        for (int J=0;J<6;++J)
        {
            const FVector N=Offset(Site,Random.FRandRange(-580,580),Random.FRandRange(-460,460));
            Place(J==0 && Exposed ? Blade : J==1 ? Slab : Talus,N,Random.FRandRange(.18,.68),Strike+Random.FRandRange(-1.,1.));
        }
        for (int J=0;J<15;++J)
            Place(Chip,Offset(Site,Random.FRandRange(-660,660),Random.FRandRange(-570,570)),
                  Random.FRandRange(.08,.32),Random.FRand()*PI);
    }
    // Staggered bedding shelves along the crest, talus fans at their foot.
    for(int I=0;I<32;++I)
    {
        const double North=(I-15.5)*260.;
        const double East=380.*FMath::Sin(I*.39);
        Place(Ledge,Offset(Ridge,East,North),Random.FRandRange(1.15,2.65),.35+Random.FRandRange(-.19,.19));
        if(I%4==0) Place(Blade,Offset(Ridge,East-380.,North+90.),Random.FRandRange(1.3,2.4),.45);
        for(int J=0;J<12;++J)
            Place(Talus,Offset(Ridge,East+Random.FRandRange(180,890),North+Random.FRandRange(-330,330)),
                  Random.FRandRange(.26,.83),Random.FRand()*PI);
    }
    // Discontinuous ejecta arcs leave the cracked basin floor open.
    for(int I=0;I<140;++I)
    {
        const double A=I*2.*PI/140., Dist=SurveyTerrain::MeanRadius*Random.FRandRange(.168,.195);
        if(FMath::Sin(3.*A+.35)<-.56) continue;
        Place(I%6==0 ? Basalt : Slab,Offset(Basin,Dist*FMath::Cos(A),Dist*FMath::Sin(A)),
              Random.FRandRange(.61,1.58),A+.2);
    }
    // Broken outcrops and gravel fans skirt the settled valley. Leave gaps for
    // approach corridors rather than ringing the town with a continuous berm.
    for(int I=0;I<270;++I)
    {
        const double A=Random.FRandRange(-PI,PI), R=Random.FRandRange(1.03,1.94);
        const double East=28700.+62500.*R*FMath::Cos(A), North=43500.*R*FMath::Sin(A);
        const auto Site=Offset(FVector::XAxisVector,East,North);
        Place(I%4==0 ? Ledge : Basalt,Site,Random.FRandRange(.65,2.1),A+.4);
        for(int J=0;J<12;++J)
            Place(J%4 ? Chip : Talus,Offset(Site,Random.FRandRange(-730.,730.),Random.FRandRange(-460.,460.)),
                  J%4 ? Random.FRandRange(.09,.28) : Random.FRandRange(.20,.69),A);
    }
    for(int I=0;I<Count;++I) Beds[I]->AddInstances(Batch[I],false,false,false);
}
