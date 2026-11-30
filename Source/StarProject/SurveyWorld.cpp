#include "SurveyWorld.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr int TileCells=24;
constexpr int Stride=TileCells+1;
constexpr int Across=SurveyTerrain::Cells/TileCells;
static_assert(SurveyTerrain::Cells%TileCells==0 && TileCells%4==0);
int GridIndex(int X,int Y) { return Y*Stride+X; }

// Each coarse quad has a central vertex. Along tile boundaries its fan includes
// every original edge vertex, even if the adjacent tile is using the fine mesh.
TArray<int32> CoarseIndices()
{
    TArray<int32> Indices;
    constexpr int Step=4;
    for (int Y=0;Y<TileCells;Y+=Step)
        for (int X=0;X<TileCells;X+=Step)
        {
            TArray<int32,TInlineAllocator<16>> Ring;
            for(int I=0; I<Step; I+=(X==0 ? 1 : Step)) Ring.Add(GridIndex(X,Y+I));
            for(int I=0; I<Step; I+=(Y+Step==TileCells ? 1 : Step)) Ring.Add(GridIndex(X+I,Y+Step));
            for(int I=0; I<Step; I+=(X+Step==TileCells ? 1 : Step)) Ring.Add(GridIndex(X+Step,Y+Step-I));
            for(int I=0; I<Step; I+=(Y==0 ? 1 : Step)) Ring.Add(GridIndex(X+Step-I,Y));
            const int Center=GridIndex(X+Step/2,Y+Step/2);
            for(int I=0; I<Ring.Num(); ++I)
                Indices.Append({Center,Ring[I],Ring[(I+1)%Ring.Num()]});
        }
    return Indices;
}
}

ASurveyPlanet::ASurveyPlanet()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PlanetOrigin")));
    Atmosphere=CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SurveyAtmosphere"));
    Atmosphere->SetupAttachment(RootComponent);
    Atmosphere->TransformMode=ESkyAtmosphereTransformMode::PlanetCenterAtComponentTransform;
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickInterval=.1f;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> M(TEXT("/Game/Survey/M_Regolith"));
    Rock=M.Object;
    for(int I=0;I<6*Across*Across;++I)
    {
        auto* Tile=CreateDefaultSubobject<UProceduralMeshComponent>(*FString::Printf(TEXT("Tile_%02d"),I));
        Tile->SetupAttachment(RootComponent);
        Tile->SetCollisionProfileName(TEXT("BlockAll"));
        Tile->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Ignore);
        Tiles.Add(Tile);
    }
}
void ASurveyPlanet::ConfigureAtmosphere()
{
    const auto& Planet = SurveyAtmosphere::GetPlanet(0);
    // The native renderer uses one spherical density profile. Sample at the
    // latitude whose sin² is the area mean, and put its floor below the basins.
    constexpr double BasinAllowanceKm = 2.;
    const double RepresentativeLatitude = FMath::Asin(1. / FMath::Sqrt(3.));
    const auto Surface = SurveyAtmosphere::Sample(Planet, 0., RepresentativeLatitude);
    const double ScaleKm = Surface.ScaleHeightM / 1000.;
    const double ReferenceDensity = Surface.PressurePa / (1.380649e-23 * Surface.TemperatureK);
    const auto& Gas = Planet.Gas;
    // n-based molecular cross sections at 525.07 nm, in 10^-31 m².
    // Jordan et al., Atmos. Meas. Tech. 12 (2019), Table 1, doi:10.5194/amt-12-1277-2019.
    const double Sigma = 1.e-31 * (5.60 * Gas.Nitrogen + 4.93 * Gas.Oxygen
        + 14.1 * Gas.CarbonDioxide + 4.82 * Gas.Argon);
    const double Beta = ReferenceDensity * Sigma * 1000. * FMath::Exp(BasinAllowanceKm / ScaleKm);
    auto Rayleigh = [Beta](double WavelengthNm) { return float(Beta * FMath::Pow(525.07/WavelengthNm, 4.)); };
    Atmosphere->SetBottomRadius(SurveyTerrain::MeanRadius / 100000. - BasinAllowanceKm);
    Atmosphere->SetAtmosphereHeight(8. * ScaleKm + BasinAllowanceKm);
    Atmosphere->SetRayleighExponentialDistribution(ScaleKm);
    Atmosphere->SetRayleighScattering(FLinearColor(Rayleigh(680.), Rayleigh(550.), Rayleigh(440.)));
    Atmosphere->SetRayleighScatteringScale(1.f);
    // Dust height and single-scattering albedo are authored aerosol properties.
    const double DustHeightKm = .12 * ScaleKm;
    const double DustExtinction = FMath::Max(0.f,DustOpticalDepth) / DustHeightKm
        * FMath::Exp(BasinAllowanceKm / DustHeightKm);
    Atmosphere->SetMieExponentialDistribution(DustHeightKm);
    Atmosphere->SetMieScattering(FLinearColor(.98f, .95f, .87f));
    Atmosphere->SetMieScatteringScale(.93 * DustExtinction);
    Atmosphere->SetMieAbsorption(FLinearColor(.65f, 1.f, 1.7f));
    Atmosphere->SetMieAbsorptionScale(.07 * DustExtinction);
    Atmosphere->SetMieAnisotropy(.76f);
    Atmosphere->SetOtherAbsorptionScale(0.f); // No prescribed ozone layer.
    Atmosphere->SetGroundAlbedo(FColor(111, 91, 76));
}
void ASurveyPlanet::BuildTerrain()
{
    if(Tiles[0]->GetNumSections()==2) return;
    TArray<int32> Fine;
    for(int Y=0;Y<TileCells;++Y)
        for(int X=0;X<TileCells;++X)
        {
            const int A=GridIndex(X,Y), B=A+1, C=A+Stride;
            Fine.Append({A,C,B,B,C,C+1});
        }
    const TArray<int32> Coarse=CoarseIndices();
    // Compact the far vertex buffer and keep exactly the positions used by the near mesh.
    TArray<int32> CompactIndices, SourceIndices;
    TMap<int32,int32> Remap;
    for(int Index:Coarse)
    {
        if(!Remap.Contains(Index)) Remap.Add(Index,SourceIndices.Add(Index));
        CompactIndices.Add(Remap[Index]);
    }
    for(int I=0;I<Tiles.Num();++I)
    {
        TArray<FVector> V,N,FarV,FarN;
        TArray<FLinearColor> C,FarC;
        const int Face=I/(Across*Across), Col=I%Across, Row=(I/Across)%Across;
        const FVector Origin=SurveyTerrain::Vertex(Face,Col*TileCells+TileCells/2,Row*TileCells+TileCells/2);
        for(int Y=0;Y<=TileCells;++Y)
            for(int X=0;X<=TileCells;++X)
            {
                const FVector P=SurveyTerrain::Vertex(Face,Col*TileCells+X,Row*TileCells+Y);
                const FVector Radial=P.GetSafeNormal(), Normal=SurveyTerrain::Normal(Radial);
                const double Height=P.Size()-SurveyTerrain::MeanRadius;
                const float Elevation=FMath::SmoothStep(-1150.,3100.,Height);
                const float Slope=FMath::SmoothStep(.02,.36,1.-FVector::DotProduct(Radial,Normal));
                FLinearColor Base=FMath::Lerp(FLinearColor(.16f,.075f,.039f),FLinearColor(.34f,.28f,.22f),Elevation);
                Base=FMath::Lerp(Base,FLinearColor(.088f,.082f,.079f),Slope);
                const float Band=1.f+.09f*FMath::Sin(Height*.009+Radial.Z*11.);
                C.Add(Base*Band); V.Add(P-Origin); N.Add(Normal);
            }
        for(int J:SourceIndices) { FarV.Add(V[J]); FarN.Add(N[J]); FarC.Add(C[J]); }
        auto* Tile=Tiles[I].Get();
        Tile->SetRelativeLocation(Origin);
        Tile->CreateMeshSection_LinearColor(1,FarV,CompactIndices,FarN,{},FarC,{},false);
        Tile->CreateMeshSection_LinearColor(0,V,Fine,N,{},C,{},true);
        Tile->SetMaterial(0,Rock); Tile->SetMaterial(1,Rock);
        Tile->SetMeshSectionVisible(1,false);
    }
}
void ASurveyPlanet::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    ConfigureAtmosphere();
    BuildTerrain();
}
void ASurveyPlanet::BeginPlay()
{
    Super::BeginPlay();
    ConfigureAtmosphere(); // Also update previously saved levels in cooked games.
    for (const auto& Tile : Tiles) Tile->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Ignore);
    BuildTerrain();
    SelectDetail(FVector(SurveyTerrain::MeanRadius,0,0));
}
void ASurveyPlanet::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(PC)
    {
        FVector Eye; FRotator Rotation;
        PC->GetPlayerViewPoint(Eye,Rotation);
        SelectDetail(Eye);
    }
}
void ASurveyPlanet::SelectDetail(const FVector& Viewer)
{
    for(const auto& Tile:Tiles)
    {
        const bool WasFine=Tile->IsMeshSectionVisible(0);
        const double Limit=Tile->Bounds.SphereRadius+(WasFine ? 11500. : 9000.);
        const bool Fine=FVector::DistSquared(Tile->Bounds.Origin,Viewer)<Limit*Limit;
        if(Fine!=WasFine)
        {
            Tile->SetMeshSectionVisible(0,Fine);
            Tile->SetMeshSectionVisible(1,!Fine);
        }
    }
}
int32 ASurveyPlanet::FineCount() const
{
    int Count=0;
    for(const auto& Tile:Tiles) Count+=Tile->IsMeshSectionVisible(0);
    return Count;
}

FVector ASurveyStar::InitialPosition()
{
    return FVector(.58,.72,-.38).GetSafeNormal()*(SurveyTerrain::MeanRadius*16.);
}
ASurveyStar::ASurveyStar()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("StarCenter")));
    DistantStars=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("DistantStars"));
    DistantStars->SetupAttachment(RootComponent);
    DistantStars->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DistantStars->SetCastShadow(false);
    DistantStars->SetVisibleInRayTracing(false);
    DistantStars->bUseAsOccluder=false;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Backdrop(TEXT("/Game/Survey/M_DeepSky"));
    LegacySkyMaterial=Backdrop.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Starlight(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial"));
    DistantStars->SetMaterial(0,Starlight.Object);
    Photosphere=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Photosphere"));
    Photosphere->SetupAttachment(RootComponent);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> M(TEXT("/Game/Survey/M_Photosphere"));
    Photosphere->SetStaticMesh(Sphere.Object);
    Photosphere->SetMaterial(0,M.Object);
    Photosphere->SetCastShadow(false);
    Photosphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Sunlight=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("StellarLight"));
    Sunlight->SetupAttachment(RootComponent);
    Sunlight->SetMobility(EComponentMobility::Movable);
    Sunlight->SetLightColor(FLinearColor(1.f,.90f,.78f));
    Sunlight->SetAtmosphereSunLight(true);
    Sunlight->SetAtmosphereSunDiskColorScale(FLinearColor::Black); // The photosphere already supplies the visible disk.
    Sunlight->bPerPixelAtmosphereTransmittance=true;
    Sunlight->DynamicShadowDistanceMovableLight=85000.f;
    Sunlight->DynamicShadowCascades=4;
}

void ASurveyStar::BeginPlay()
{
    Super::BeginPlay();
    // The legacy opaque "Is Sky" sphere suppresses the native scattering pass.
    // Only retire that specific material. Sparse emissive stars leave empty
    // pixels for the renderer and are attenuated along with other distant bodies.
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        auto* Mesh=It->GetStaticMeshComponent();
        if (LegacySkyMaterial && Mesh->GetMaterial(0)==LegacySkyMaterial)
            Mesh->SetVisibility(false);
    }
    FRandomStream Stream(743219);
    TArray<FVector> Vertices;
    TArray<int32> Indices;
    constexpr int32 Count=5200;
    Vertices.Reserve(Count*3);
    Indices.Reserve(Count*3);
    for (int32 I=0; I<Count; ++I)
    {
        const FVector Direction=Stream.VRand();
        FVector Tangent,Unused;
        Direction.FindBestAxisVectors(Tangent,Unused);
        const FVector Bitangent=FVector::CrossProduct(Direction,Tangent);
        const double Size=.00036 + .00135*FMath::Pow(Stream.FRand(),4.f);
        const FVector Center=Direction*1000.;
        Vertices.Add(Center+Tangent*(Size*1000.));
        Vertices.Add(Center+(-.5*Tangent+.8660254*Bitangent)*(Size*1000.));
        Vertices.Add(Center+(-.5*Tangent-.8660254*Bitangent)*(Size*1000.));
        Indices.Append({3*I,3*I+1,3*I+2});
    }
    DistantStars->SetAbsolute(true,true,true);
    DistantStars->SetWorldLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
    DistantStars->SetWorldScale3D(FVector(5.e8)); // Celestial sphere radius 5 million km.
    DistantStars->CreateMeshSection_LinearColor(0,Vertices,Indices,{},{},{},{},false);
    Sunlight->SetAtmosphereSunLight(true);
    Sunlight->SetAtmosphereSunDiskColorScale(FLinearColor::Black);
}
void ASurveyStar::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Photosphere->SetRelativeScale3D(FVector(Radius/50.));
    Sunlight->SetIntensity(Illuminance);
    const FVector Center=GetActorLocation();
    if(!Center.IsNearlyZero())
    {
        Sunlight->SetWorldRotation((-Center).Rotation());
        Sunlight->LightSourceAngle=FMath::RadiansToDegrees(2.*FMath::Asin(FMath::Clamp(Radius/Center.Size(),0.,1.)));
    }
}



