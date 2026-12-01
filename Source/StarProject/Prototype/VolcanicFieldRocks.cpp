#include "VolcanicFieldScene.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"

namespace
{
using HISM = UHierarchicalInstancedStaticMeshComponent;

HISM* AddRockLayer(AVolcanicFieldScene& Field, const TCHAR* Rock, const FVector& Origin)
{
    const FString Asset = FString::Printf(TEXT("/Game/Survey/Geology/%s.%s"), Rock, Rock);
    UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, *Asset);
    if (!ensure(Model)) return nullptr;
    HISM* Layer = NewObject<HISM>(&Field, *FString::Printf(TEXT("Field%s"), Rock));
    Layer->SetupAttachment(Field.GetRootComponent());
    Layer->SetRelativeLocation(Origin);
    Layer->SetStaticMesh(Model);
    Layer->ComponentTags.Add(TEXT("VolcanicDressing"));
    Layer->SetCollisionProfileName(TEXT("BlockAll"));
    Layer->SetCanEverAffectNavigation(false);
    Layer->SetCullDistances(0, 150000);
    Field.AddInstanceComponent(Layer);
    Layer->RegisterComponent();
    return Layer;
}
}

double AVolcanicFieldScene::ProfileCrossing(FVector2D Center, FVector2D Bearing, double Fraction)
{
    const double Target = Fraction * ReliefMeters(Center.X, Center.Y);
    double Inside = 0., Outside = 5.;
    // Follow the first outward crossing of this form rather than other, detached records.
    while (Outside < 4500.)
    {
        const FVector2D E = Center + Bearing * Outside;
        if (ReliefMeters(E.X,E.Y) <= Target) break;
        Inside = Outside;
        Outside += 10.;
    }
    for (int32 I = 0; I < 18; ++I)
    {
        const double Mid = .5 * (Inside + Outside);
        const FVector2D E = Center + Bearing * Mid;
        if (ReliefMeters(E.X,E.Y) > Target) Inside = Mid;
        else Outside = Mid;
    }
    return .5*(Inside+Outside);
}

void AVolcanicFieldScene::PopulateFieldRocks()
{
    if (!RockBeds.IsEmpty() || !SurfaceMesh()->GetNumSections()) return;
    const FVector Origin = SitePosition(27400.,15350.,0.);
    RockBeds.Add(AddRockLayer(*this, TEXT("BasaltBlock"), Origin));
    RockBeds.Add(AddRockLayer(*this, TEXT("Talus"), Origin));
    if (!RockBeds[0] || !RockBeds[1]) return;
    TArray<FTransform> Batch[2];
    FRandomStream Random(1403);
    const FVector2D Mesa(27400.,15350.);
    const FVector2D East(1.,0.);
    const double LandingEast = Mesa.X + ProfileCrossing(Mesa,East,.999) - 28.;
    const double FootEast = Mesa.X + ProfileCrossing(Mesa,East,.36);

    auto Place = [&](int32 Kind, FVector2D M, double Scale)
    {
        // Leave the two real ship clearings and the central walking line free.
        if ((FMath::Abs(M.Y-Mesa.Y)<3. && M.X>FootEast-30.) ||
            FVector2D::Distance(M,Mesa)<20. || FVector2D::Distance(M,{LandingEast,Mesa.Y})<22. ||
            FVector2D::Distance(M,WalkStartEN())<20.) return;
        const FVector At = SitePosition(M.X,M.Y,0.), Up = At.GetSafeNormal();
        FHitResult Hit;
        if (!SurfaceMesh()->LineTraceComponent(Hit,At+Up*2000.,At-Up*2000.,FCollisionQueryParams::DefaultQueryParam)) return;
        const FVector N = Hit.ImpactNormal;
        if (N.Dot(Up) < .76) return;
        const FQuat Align = FRotationMatrix::MakeFromZX(N,FVector::YAxisVector).ToQuat();
        const FQuat Q = FQuat(N,Random.FRandRange(-PI,PI)) * Align;
        const FVector Size(Scale*Random.FRandRange(.84,1.12),Scale,Scale*Random.FRandRange(.75,1.04));
        const FBox Bounds = RockBeds[Kind]->GetStaticMesh()->GetBoundingBox();
        // Reject sites that straddle a sharp break. A rock aligned to just its
        // centre triangle can otherwise overhang the toe on the next triangle.
        for (int32 I = 0; I < 8; ++I)
        {
            const double A = I * PI / 4.;
            const FVector HalfSize = Bounds.GetExtent() * Size;
            const FVector Offset = Q.RotateVector({HalfSize.X*FMath::Cos(A), HalfSize.Y*FMath::Sin(A), 0.});
            const FVector Sole = Hit.ImpactPoint + Offset;
            FHitResult Support;
            if (!SurfaceMesh()->LineTraceComponent(Support,Sole+N*50.,Sole-N*50.,
                FCollisionQueryParams::DefaultQueryParam) || FMath::Abs((Support.ImpactPoint-Sole).Dot(N)) > 2.) return;
        }
        const double Bottom = Bounds.Min.Z * Size.Z;
        // The model's lowest point touches the rendered triangle plane with a 1 cm bedding allowance.
        Batch[Kind].Emplace(Q,Hit.ImpactPoint-Origin-N*(Bottom+1.),Size);
    };
    const FVector2D Centers[] = {Mesa,{22500.-.32*2550.,15350.},{27750.,12900.}};
    for (const FVector2D Center : Centers)
    {
        const int32 Spokes = Center.X == 27750. ? 30 : 120;
        for (int32 I=0; I<Spokes; ++I)
        {
            const double A = 2.*PI*I/Spokes;
            const FVector2D D(FMath::Cos(A),FMath::Sin(A)), Tangent(-D.Y,D.X);
            const double Foot = ProfileCrossing(Center,D,.36);
            const double Crown = ProfileCrossing(Center,D,.995);
            if (Crown<15. || Foot > 4200.) continue;
            for (int32 Sample=0; Sample<20; ++Sample)
            {
                // Most fragments sit just below the cliff. Occasional debris reaches the diffuse apron.
                const double Width = Sample<14 ? 13. : 110.;
                const double Offset = Random.FRandRange(-5.,Width);
                Place(Sample%5==0 ? 0 : 1,Center+D*(Foot+Offset)+Tangent*Random.FRandRange(-16.,16.),
                    Random.FRandRange(.23,.96));
            }
            Place(0,Center+D*(Crown*Random.FRandRange(.52,.99))+Tangent*Random.FRandRange(-3.,3.),
                Random.FRandRange(.32,.81));
        }
    }
    for (int32 K=0; K<2; ++K)
    {
        RockBeds[K]->AddInstances(Batch[K],false,false,false);
        RockBeds[K]->BuildTreeIfOutdated(false,true);
    }
}
