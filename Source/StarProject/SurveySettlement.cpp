#include "SurveySettlement.h"
#include "QuarryBasaltOutcrop.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "SurveyAtmosphereModel.h"
#include "ProceduralMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace MeridianSites
{
enum EPart { Stone, Shell, Bronze, Glass, Steel, Pipe, Luminaire, Marking, Core, CoreBand, Label, Count };
struct FFinish { const TCHAR* Name; const TCHAR* Material; int CullDistance; };
const FFinish Finishes[] = {
    {TEXT("Masonry"), TEXT("Concrete"), 180000}, {TEXT("Roof"), TEXT("Shell"), 180000},
    {TEXT("Copper"), TEXT("Bronze"), 65000}, {TEXT("Glazing"), TEXT("Glass"), 95000},
    {TEXT("Frame"), TEXT("Alloy"), 150000}, {TEXT("Vessels"), TEXT("Alloy"), 150000},
    {TEXT("Lighting"), TEXT("IceLight"), 32000}, {TEXT("Wayfinding"), TEXT("AmberLight"), 32000},
    {TEXT("DrillCore"), TEXT("Concrete"), 4500}, {TEXT("CoreBand"), TEXT("Bronze"), 4500},
    {TEXT("TrayLabel"), TEXT("Paint"), 4500}
};

FVector SurfaceAt(const FVector& P)
{
    return P.GetSafeNormal() * SurveyTerrain::GroundRadius(P);
}

// Local centimetres. The dial faces the visitor on the south side of the counter.
const FVector DialCenter(139., 169., 137.);
double DialAngle(double PressurePa)
{
    return 225. - 270. * FMath::Clamp(PressurePa / 100000., 0., 1.);
}
}

// Unity builds can place this file beside SurveyPort.cpp, whose anonymous layer enum
// reuses names such as Steel and Count. Block-scope using-declarations take precedence
// over both, where a using-directive would leave the names ambiguous.
#define USING_MERIDIAN_SITE_PARTS \
    using MeridianSites::EPart; using MeridianSites::Stone; using MeridianSites::Shell; \
    using MeridianSites::Bronze; using MeridianSites::Glass; using MeridianSites::Steel; \
    using MeridianSites::Pipe; using MeridianSites::Luminaire; using MeridianSites::Marking; \
    using MeridianSites::Core; using MeridianSites::CoreBand; using MeridianSites::Label; \
    using MeridianSites::Count; using MeridianSites::Finishes; using MeridianSites::DialCenter; \
    using MeridianSites::DialAngle;

ASurveySettlement::ASurveySettlement()
{
    USING_MERIDIAN_SITE_PARTS
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SiteOrigin")));
    RootComponent->SetMobility(EComponentMobility::Static);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
    for (int I = 0; I < Count; ++I)
    {
        const auto& Finish = Finishes[I];
        auto* Layer = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(Finish.Name);
        Layer->SetupAttachment(RootComponent);
        Layer->SetStaticMesh(I == Pipe || I == Core || I == CoreBand ? Cylinder.Object : Cube.Object);
        const FString Path = FString::Printf(TEXT("/Game/Survey/Port/M_%s"), Finish.Material);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(*Path);
        Layer->SetMaterial(0, Material.Object);
        Layer->SetMobility(EComponentMobility::Static);
        Layer->SetCollisionProfileName(TEXT("BlockAll"));
        Layer->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
        if (I == Luminaire || I == Marking || I == Core || I == CoreBand || I == Label)
            Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Layer->SetCullDistances(Finish.CullDistance * 3 / 4, Finish.CullDistance);
        Layer->SetCanEverAffectNavigation(false);
        SiteMeshes.Add(Layer);
    }
    Specimen = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("VentifactSpecimen"));
    Specimen->SetupAttachment(RootComponent);
    Specimen->SetRelativeLocation(FVector(-85., 190., 120.));
    Specimen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Specimen->SetCanEverAffectNavigation(false);
    Specimen->SetCullDistance(3500.f);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Basalt(TEXT("/Game/Survey/Geology/MI_BasaltBlock"));
    if (Basalt.Succeeded()) Specimen->SetMaterial(0, Basalt.Object);
    GaugeNeedle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LockerGaugeNeedle"));
    GaugeNeedle->SetupAttachment(RootComponent);
    GaugeNeedle->SetMobility(EComponentMobility::Movable);
    GaugeNeedle->SetStaticMesh(Cube.Object);
    GaugeNeedle->SetMaterial(0, SiteMeshes[Marking]->GetMaterial(0));
    GaugeNeedle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GaugeNeedle->SetCanEverAffectNavigation(false);
    GaugeNeedle->SetCastShadow(false);
    GaugeNeedle->SetCullDistance(3200.f);
    Fascia = CreateDefaultSubobject<UTextRenderComponent>(TEXT("EntranceSign"));
    Fascia->SetupAttachment(RootComponent);
    Fascia->SetHorizontalAlignment(EHTA_Center);
    Fascia->SetVerticalAlignment(EVRTA_TextCenter);
    Fascia->SetTextRenderColor(FColor(219, 248, 245));
    Fascia->SetWorldSize(34.f);
    Fascia->SetCullDistance(14000.f);
    Fascia->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    auto* BenchLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("SampleBenchLight"));
    BenchLight->SetupAttachment(RootComponent);
    BenchLight->SetRelativeLocationAndRotation(FVector(0., 190., 431.), FRotator(-90., 0., 0.));
    BenchLight->SetMobility(EComponentMobility::Movable);
    BenchLight->SetIntensityUnits(ELightUnits::Lumens);
    BenchLight->SetIntensity(260.f);
    BenchLight->SetLightColor(FLinearColor(1.f, .91f, .80f));
    BenchLight->SetInnerConeAngle(24.f);
    BenchLight->SetOuterConeAngle(52.f);
    BenchLight->SetAttenuationRadius(750.f);
    BenchLight->SetCastShadows(false);
    BenchLight->SetMaxDrawDistance(7000.f);
    BenchLight->MaxDistanceFadeRange = 2000.f;

    // Landing apron. Its frame is levelled on the local vertical in OnConstruction, so the
    // deck stays flat for the hull even where the yard's terrain-fitted frame is tilted.
    ApronFrame = CreateDefaultSubobject<USceneComponent>(TEXT("ApronFrame"));
    ApronFrame->SetupAttachment(RootComponent);
    ApronFrame->SetMobility(EComponentMobility::Static);
    Apron = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ApronDeck"));
    Apron->SetupAttachment(ApronFrame);
    Apron->SetMobility(EComponentMobility::Static);
    Apron->SetStaticMesh(Cube.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paving(TEXT("/Game/Survey/Port/M_Asphalt"));
    if (Paving.Succeeded()) Apron->SetMaterial(0, Paving.Object);
    Apron->SetCollisionProfileName(TEXT("BlockAll"));
    Apron->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
    Apron->SetCanEverAffectNavigation(false);
    auto MakeOverlay = [this](const TCHAR* Name, UMaterialInterface* Material)
    {
        auto* Layer = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
        Layer->SetupAttachment(ApronFrame);
        Layer->SetMobility(EComponentMobility::Static);
        Layer->SetStaticMesh(Cube.Object);
        Layer->SetMaterial(0, Material);
        // Paint and lamps must never become support: the legs read the deck itself.
        Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Layer->SetCastShadow(false);
        Layer->SetCanEverAffectNavigation(false);
        return Layer;
    };
    ApronMarkings = MakeOverlay(TEXT("ApronMarkings"), SiteMeshes[Marking]->GetMaterial(0));
    ApronLights = MakeOverlay(TEXT("ApronLights"), SiteMeshes[Luminaire]->GetMaterial(0));
    // Steps from the raised deck down to the yard: solid, walkable, never hull support.
    ApronSteps = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ApronSteps"));
    ApronSteps->SetupAttachment(ApronFrame);
    ApronSteps->SetMobility(EComponentMobility::Static);
    ApronSteps->SetStaticMesh(Cube.Object);
    ApronSteps->SetMaterial(0, SiteMeshes[Stone]->GetMaterial(0));
    ApronSteps->SetCollisionProfileName(TEXT("BlockAll"));
    ApronSteps->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
    ApronSteps->SetCanEverAffectNavigation(false);

    // Signs use the unlit text material the port's station signs use, so they stay
    // legible in the shade of a canopy under the fixed sun.
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> UnlitInk(TEXT("/Engine/EngineMaterials/UnlitText"));
    auto MakeSign = [this](const TCHAR* Name, USceneComponent* Parent, double Size, FColor Color)
    {
        auto* Text = CreateDefaultSubobject<UTextRenderComponent>(Name);
        Text->SetupAttachment(Parent);
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
        Text->SetWorldSize(Size);
        Text->SetTextRenderColor(Color);
        Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Text->SetCastShadow(false);
        return Text;
    };
    if (UnlitInk.Succeeded()) Fascia->SetTextMaterial(UnlitInk.Object);
    WayfindingFront = MakeSign(TEXT("StreetPylonFront"), RootComponent, 19., FColor(236, 246, 244));
    WayfindingBack = MakeSign(TEXT("StreetPylonBack"), RootComponent, 19., FColor(236, 246, 244));
    ApronNumber = MakeSign(TEXT("ApronNumber"), ApronFrame, 260., FColor(255, 196, 96));
    for (UTextRenderComponent* Text : {WayfindingFront.Get(), WayfindingBack.Get(), ApronNumber.Get()})
    {
        if (UnlitInk.Succeeded()) Text->SetTextMaterial(UnlitInk.Object);
        Text->SetCullDistance(Text == ApronNumber ? 60000.f : 9000.f);
    }

    // Downlight over the visitor aisle, so the counter front reads from the open bay.
    AisleLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("CounterAisleLight"));
    AisleLight->SetupAttachment(RootComponent);
    AisleLight->SetRelativeLocationAndRotation(FVector(0., -40., 425.), FRotator(-58., 90., 0.));
    AisleLight->SetMobility(EComponentMobility::Movable);
    AisleLight->SetIntensityUnits(ELightUnits::Lumens);
    AisleLight->SetIntensity(380.f);
    AisleLight->SetLightColor(FLinearColor(1.f, .93f, .84f));
    AisleLight->SetInnerConeAngle(22.f);
    AisleLight->SetOuterConeAngle(46.f);
    AisleLight->SetAttenuationRadius(800.f);
    AisleLight->SetCastShadows(false);
    AisleLight->SetMaxDrawDistance(7000.f);
    AisleLight->MaxDistanceFadeRange = 2000.f;
}

namespace QuarryApron
{
// Site metres: south-west of the arcade, clear of the headframe (north-west), the
// silos (north-east) and the basalt outcrop (south-east, about 12 m from the deck edge).
constexpr double East = -15., North = -16.;
constexpr double Half = 8.;        // 16 m square, about 2.5x the hull's span
constexpr double Rise = .3;        // deck top above the highest ground under it
constexpr double Footing = .6;     // plinth depth below the lowest ground under it
constexpr double Gate = 40.;       // clears the 12 m headframe with margin
constexpr double Capture = 30.;
constexpr double Approach = 2000.;
}

void ASurveySettlement::BuildApron()
{
    const bool bDeck = HasLandingDeck();
    Apron->SetVisibility(bDeck);
    Apron->SetCollisionEnabled(bDeck ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    ApronMarkings->SetVisibility(bDeck);
    ApronLights->SetVisibility(bDeck);
    ApronNumber->SetVisibility(bDeck);
    ApronSteps->SetVisibility(bDeck);
    ApronSteps->SetCollisionEnabled(bDeck ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    ApronMarkings->ClearInstances();
    ApronLights->ClearInstances();
    ApronSteps->ClearInstances();
    if (!bDeck) return;

    // Block-scope copies, for the same unity-build reason as USING_MERIDIAN_SITE_PARTS.
    constexpr double East = QuarryApron::East, North = QuarryApron::North, Half = QuarryApron::Half;
    constexpr double Rise = QuarryApron::Rise, Footing = QuarryApron::Footing;
    const FTransform Site = GetActorTransform();
    const FVector Seed = Site.TransformPosition(FVector(East, North, 0.) * 100.);
    const FVector Up = Seed.GetSafeNormal();
    const FVector Forward = FVector::VectorPlaneProject(Site.GetUnitAxis(EAxis::X), Up).GetSafeNormal();
    const FVector Right = FVector::CrossProduct(Up, Forward);
    double High = -TNumericLimits<double>::Max(), Low = TNumericLimits<double>::Max();
    constexpr int Steps = 8;
    for (int A = -Steps/2; A <= Steps/2; ++A)
        for (int B = -Steps/2; B <= Steps/2; ++B)
        {
            const FVector P = Seed + (Forward * A + Right * B) * (Half * 100. / (Steps/2));
            const double Ground = (MeridianSites::SurfaceAt(P) - Seed).Dot(Up);
            High = FMath::Max(High, Ground);
            Low = FMath::Min(Low, Ground);
        }
    const FTransform Deck(FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat(), Seed + Up * (High + Rise * 100.));
    ApronFrame->SetRelativeTransform(Deck.GetRelativeTransform(Site));
    const double Depth = High - Low + (Rise + Footing) * 100.;
    Apron->SetRelativeTransform(FTransform(FQuat::Identity, FVector(0., 0., -Depth * .5),
        FVector(Half * 2., Half * 2., Depth * .01)));

    // Deck-local metres; overlays sit 1 cm proud of the paving.
    TArray<FTransform> Paint, Lamps;
    auto Strip = [&Paint](double X, double Y, double L, double W)
    {
        Paint.Emplace(FQuat::Identity, FVector(X, Y, .015) * 100., FVector(L, W, .01));
    };
    constexpr double Edge = Half - .6, TouchBox = 3.6;
    for (int S : {-1, 1})
    {
        Strip(0., S * Edge, Edge * 2. + .3, .3);
        Strip(S * Edge, 0., .3, Edge * 2. + .3);
        // Touchdown box sized for the four legs with about a metre and a half to spare.
        Strip(0., S * TouchBox, TouchBox * 2. + .2, .2);
        Strip(S * TouchBox, 0., .2, TouchBox * 2. + .2);
    }
    // Walkway from the steps to the inner box, with chevrons pointing toward the yard.
    constexpr double StairY = 4.5, StairWidth = 3.;
    Strip(Edge - 1.6, 0., 1.4, .3);
    for (int I = 0; I < 3; ++I)
        for (int S : {-1, 1})
            Paint.Emplace(FRotator(0., S * 45., 0.).Quaternion(),
                FVector(TouchBox + 1.1 + I * 1.1 - .18, StairY + S * .25, .015) * 100., FVector(.8, .16, .01));
    // Amber posts at the corners give the deck depth and extent on final approach.
    for (int A : {-1, 1})
        for (int B : {-1, 1})
            Paint.Emplace(FQuat::Identity, FVector(A * (Half - .25), B * (Half - .25), .3) * 100., FVector(.24, .24, .6));
    for (int I = 0; I < 9; ++I)
    {
        const double T = -Half + .25 + I * (Half * 2. - .5) / 8.;
        for (int S : {-1, 1})
        {
            Lamps.Emplace(FQuat::Identity, FVector(T, S * (Half - .2), .06) * 100., FVector(.22, .22, .12));
            // No lamps underfoot where the steps leave the east edge.
            if (I > 0 && I < 8 && !(S > 0 && FMath::Abs(T - StairY) < StairWidth * .5 + .3))
                Lamps.Emplace(FQuat::Identity, FVector(S * (Half - .2), T, .06) * 100., FVector(.22, .22, .12));
        }
    }
    ApronMarkings->AddInstances(Paint, false, false, false);
    ApronLights->AddInstances(Lamps, false, false, false);

    // Stand number painted across the south margin, upright for a pilot approaching from the west.
    ApronNumber->SetRelativeLocationAndRotation(FVector(0., -(TouchBox + Edge) * 50., 2.), FRotator(90., 0., 180.));
    ApronNumber->SetText(FText::FromString(TEXT("04")));

    // Steps off the east edge toward the arcade. Each riser stays under the pawn's
    // ~32 cm step-up reach, and the flight ends where it meets the yard surface.
    constexpr double StepRise = .2, Tread = .45;
    const FTransform DeckWorld = Deck;
    auto GroundBelow = [&DeckWorld](double X, double Y)
    {
        const FVector P = DeckWorld.TransformPosition(FVector(X, Y, 0.) * 100.);
        return DeckWorld.InverseTransformPosition(MeridianSites::SurfaceAt(P)).Z * .01;
    };
    TArray<FTransform> Treads;
    int StepCount = 0;
    double FootGround = GroundBelow(Half + .5, StairY);
    for (int I = 1; I <= 16; ++I)
    {
        const double X = Half + (I - .5) * Tread, Top = -I * StepRise;
        const double Ground = GroundBelow(X, StairY);
        if (Top <= Ground + .05) { FootGround = Ground; break; }
        const double Bottom = Ground - .3;
        Treads.Emplace(FQuat::Identity, FVector(X, StairY, (Top + Bottom) * .5) * 100.,
            FVector(Tread + .02, StairWidth, Top - Bottom));
        StepCount = I;
        FootGround = GroundBelow(Half + (I + 1.5) * Tread, StairY);
    }
    if (!Treads.IsEmpty()) ApronSteps->AddInstances(Treads, false, false, false);
    StairHeadLocal = FVector(Half - 1.2, StairY, 1.75);
    StairFootLocal = FVector(Half + StepCount * Tread + 1.4, StairY, FootGround + 1.75);
}

bool ASurveySettlement::ApronStairs(FVector& Head, FVector& Foot) const
{
    if (!HasLandingDeck()) return false;
    const FTransform Frame = ApronFrame->GetComponentTransform();
    Head = Frame.TransformPosition(StairHeadLocal * 100.);
    Foot = Frame.TransformPosition(StairFootLocal * 100.);
    return true;
}

FSurveyLandingDeck ASurveySettlement::LandingDeck() const
{
    FSurveyLandingDeck Deck;
    if (!HasLandingDeck()) return Deck;
    const FTransform Frame = ApronFrame->GetComponentTransform();
    Deck.Label = TEXT("QUARRY 04 APRON");
    Deck.Centre = Frame.GetLocation();
    Deck.Up = Frame.GetUnitAxis(EAxis::Z);
    Deck.Forward = Frame.GetUnitAxis(EAxis::X);
    Deck.HalfLength = Deck.HalfWidth = QuarryApron::Half * 100.;
    Deck.GateHeight = QuarryApron::Gate * 100.;
    Deck.CaptureRadius = QuarryApron::Capture * 100.;
    Deck.ApproachRadius = QuarryApron::Approach * 100.;
    return Deck;
}

bool ASurveySettlement::SupportsShip(const FTransform& Hull, double Tolerance) const
{
    if (!HasLandingDeck() || !Apron->IsCollisionEnabled()) return false;
    const FVector Up = Hull.GetUnitAxis(EAxis::Z);
    const FVector DeckUp = ApronFrame->GetComponentTransform().GetUnitAxis(EAxis::Z);
    if (Up.Dot(DeckUp) < .995) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SurveySkidContact), false);
    for (const FVector& Leg : SurveyHull::SkidFeet)
    {
        const FVector Foot = Hull.TransformPosition(Leg);
        FHitResult Hit;
        // Start inside the leg so a foot resting a few millimetres into the paving still
        // reports the deck, and stop just beyond the pawn's disembark tolerance.
        if (!GetWorld()->LineTraceSingleByChannel(Hit, Foot + Up * 60., Foot - Up * Tolerance,
                ECC_GameTraceChannel1, Query)
            || Hit.GetComponent() != Apron || Hit.ImpactNormal.Dot(DeckUp) < .95)
            return false;
    }
    return true;
}

void ASurveySettlement::InstallSites(UWorld* World, const ASurveyPort& Port)
{
    using MeridianSites::SurfaceAt;
    const FTransform PortFrame = Port.GetActorTransform();
    const int Street = Port.CivicStreetStop();
    const FVector WalkExit = Street != INDEX_NONE ? Port.Stops()[Street].Local : FVector(ASurveyPort::CityStation, 0., 0.);
    bool Present[2] = {};
    for (TActorIterator<ASurveySettlement> Site(World); Site; ++Site) Present[Site->bQuarry] = true;
    for (int I = 0; I < 2; ++I)
    {
        if (Present[I]) continue;
        const FVector SiteMetres = I == 0 ? WalkExit + FVector(30., 32., 0.)
                                         : FVector(ASurveyPort::CityStation + 6200., 1350., 0.);
        const FVector Seed = PortFrame.TransformPosition(SiteMetres * 100.);
        const FVector Center = SurfaceAt(Seed);
        const FVector East = PortFrame.GetUnitAxis(EAxis::X), North = PortFrame.GetUnitAxis(EAxis::Y);
        const FVector Along = SurfaceAt(Center + East * 100.) - SurfaceAt(Center - East * 100.);
        const FVector Across = SurfaceAt(Center + North * 100.) - SurfaceAt(Center - North * 100.);
        const FTransform Frame(FRotationMatrix::MakeFromXY(Along, Across).ToQuat(), Center);
        auto* Site = World->SpawnActorDeferred<ASurveySettlement>(StaticClass(), Frame, nullptr, nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (Site)
        {
            Site->bQuarry = I != 0;
            // The lift building's bridge meets the street 16 m north of the lift stop.
            if (I == 0 && Street != INDEX_NONE)
                Site->StreetExit = Frame.InverseTransformPosition(
                    PortFrame.TransformPosition((WalkExit + FVector(0., 16., 0.)) * 100.)) * .01;
            Site->FinishSpawning(Frame);
        }
    }
}

double ASurveySettlement::Grade(double E, double N) const
{
    const FVector Projected = GetActorTransform().TransformPosition(FVector(E, N, 0.) * 100.);
    return GetActorTransform().InverseTransformPosition(MeridianSites::SurfaceAt(Projected)).Z * .01;
}

FVector ASurveySettlement::StandingPoint(double E, double N, double Height) const
{
    return GetActorTransform().TransformPosition(FVector(E, N, Grade(E, N) + Height) * 100.);
}

FVector ASurveySettlement::ServicePoint() const
{
    // In the clear aisle on the visitor side of each sample counter.
    return GetActorTransform().TransformPosition(FVector(0., 0., 185.));
}

void ASurveySettlement::BeginPlay()
{
    Super::BeginPlay();
    if (bQuarry)
    {
        const FVector P = StandingPoint(8., -7.5, -.04);
        GetWorld()->SpawnActor<AQuarryBasaltOutcrop>(AQuarryBasaltOutcrop::StaticClass(), P, GetActorRotation());
    }
}

double ASurveySettlement::LockerPressure() const
{
    return SurveyAtmosphere::LockerPressurePa(InitialPressurePa, ReservoirPa,
        GetWorld()->GetTimeSeconds() - ValveChangedAt, bVenting);
}

void ASurveySettlement::SwitchLockerValve()
{
    InitialPressurePa = LockerPressure();
    ValveChangedAt = GetWorld()->GetTimeSeconds();
    bVenting = !bVenting;
    const FVector Vessel = GetActorTransform().TransformPosition(FVector(-235., 305., 100.));
    ReservoirPa = bVenting ? SurveyAtmosphere::Sample(SurveyAtmosphere::GetPlanet(0),
        (Vessel.Size() - SurveyTerrain::MeanRadius) * .01, FMath::Asin(Vessel.GetSafeNormal().Z)).PressurePa
        : SurveyAtmosphere::LockerSetpointPa;
    GetWorldTimerManager().SetTimer(GaugeTimer, this, &ASurveySettlement::UpdateGauge, .125f, true);
}

void ASurveySettlement::UpdateGauge()
{
    const double Pressure = HasActorBegunPlay() ? LockerPressure() : InitialPressurePa;
    const FRotator Rotation(MeridianSites::DialAngle(Pressure), 0., 0.);
    GaugeNeedle->SetRelativeTransform(FTransform(Rotation, MeridianSites::DialCenter +
        FVector(0., -1.6, 0.) + Rotation.Vector() * 7.2, FVector(.144, .009, .014)));
    if (HasActorBegunPlay() && FMath::Abs(Pressure - ReservoirPa) < 10.)
        GetWorldTimerManager().ClearTimer(GaugeTimer);
}

void ASurveySettlement::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    SurveyGeologyMesh::LoadSection(*Specimen, TEXT("MeridianVentifact.obj"), false);
    UpdateGauge();
    BuildApron();
    USING_MERIDIAN_SITE_PARTS
    TArray<FTransform> Parts[Count];
    // Metres, referenced to each site's surveyed tangent plane. Meshes are one metre.
    auto Box = [&](EPart Part, double X, double Y, double Base, double W, double D, double H)
    {
        Parts[Part].Emplace(FQuat::Identity, FVector(X, Y, Base + H * .5) * 100., FVector(W, D, H));
    };
    auto Girder = [&](FVector A, FVector B, double Section)
    {
        Parts[Steel].Emplace((B-A).Rotation(), (A+B) * 50., FVector((B-A).Size(), Section, Section));
    };
    // A covered public interior. The south side opens directly onto the station approach.
    const double HalfWidth = bQuarry ? 5. : 10.;
    Box(Stone, 0., .4, -.35, HalfWidth*2., 8., .45);
    Box(Stone, 0., 4.35, -.12, HalfWidth*2., .36, 3.25);
    Box(Glass, 0., 4.35, 3.13, HalfWidth*2., .24, 1.35);
    Box(Shell, 0., .5, 4.48, HalfWidth*2.+1.2, 9.6, .28);
    for (double X : {-HalfWidth+.2, 0., HalfWidth-.2})
    {
        Box(Steel, X, -3.4, .10, .22, .22, 4.38);
        Box(Steel, X, 4.20, .10, .22, .22, 4.38);
        Box(Bronze, X, .5, 4.22, .18, 8.9, .26);
    }
    Box(Steel, 0., -4.17, 3.85, HalfWidth*2.+1.2, .26, .65);
    Box(Luminaire, 0., -4.32, 3.89, HalfWidth*2.-.6, .03, .045);
    // Dark bronze sign band on the fascia beam; the unlit lettering reads against it in shade.
    Box(Bronze, 0., -4.315, 3.99, bQuarry ? 5.4 : 9.2, .03, .46);
    Fascia->SetRelativeLocationAndRotation(FVector(0.,-434.,422.), FRotator(0.,-90.,0.));
    Fascia->SetWorldSize(bQuarry ? 40.f : 36.f);
    Fascia->SetText(FText::FromString(bQuarry ? TEXT("CORE YARD   /   04") : TEXT("MERIDIAN   /   GEOLOGICAL EXCHANGE")));
    // The counter has a recessed toe-kick, a reader, sample trays and illuminated display.
    Box(Steel, 0., 2., .1, 3.4, .8, .82);
    Box(Bronze, 0., 1.94, .92, 3.7, 1.03, .13);
    Box(Glass, .65, 2.04, 1.05, .83, .15, .46);
    Box(Luminaire, 0., 1.90, 4.32, 1.25, .14, .06);
    Box(Luminaire, .65, 1.95, 1.16, .62, .025, .24);
    Box(Stone, -.85, 1.90, 1.05, .61, .38, .15);
    Box(Label, -.85, 1.703, 1.09, .26, .012, .065);
    Box(Steel, 1.39, 1.76, 1.05, .10, .10, .32);
    // Analog pressure dial, 0 to 100 kPa in 10 kPa divisions.
    Parts[Pipe].Emplace(FRotator(0., 0., 90.), DialCenter + FVector(0., 3., 0.), FVector(.41, .41, .06));
    for (int Tick = 0; Tick <= 10; ++Tick)
    {
        const FRotator Rotation(DialAngle(Tick * 10000.), 0., 0.);
        Parts[Label].Emplace(Rotation, DialCenter + FVector(0., -.5, 0.) + Rotation.Vector() * 16.8,
            FVector(Tick % 5 == 0 ? .048 : .030, .008, .009));
    }
    // A sealed reference-sample vessel sits behind the counter; the arcade is open to ambient air.
    Box(Pipe, -2.35, 3.05, .10, .95, .95, 1.45);
    Box(Pipe, -2.35, 3.05, 1.55, 1.02, 1.02, .09);
    Box(Marking, -2.35, 2.57, 1.16, .19, .07, .10);
    if (!bQuarry)
    {
        // Three accession bays, read from the open gallery. Successive shelf edges
        // carry one to three index marks above the sorting and inspection bench.
        constexpr double RackX = -5.6;
        Box(Steel, RackX, 3.82, .10, 4.25, .17, 2.83);
        Box(Bronze, RackX, 3.29, .87, 4.42, 1.22, .13);
        for (double X : {RackX-2.04, RackX+2.04})
            Box(Steel, X, 3.35, .10, .10, .81, 2.85);
        const FQuat HorizontalCore = FRotator(90., 0., 0.).Quaternion();
        for (int Shelf=0; Shelf<3; ++Shelf)
        {
            const double Z = 1.27 + .49*Shelf;
            Box(Steel, RackX, 3.49, Z, 4.16, .76, .065);
            for (int Bay=0; Bay<3; ++Bay)
            {
                const double X = RackX + (Bay-1)*1.35;
                Box(Label, X, 3.097, Z-.022, .40, .025, .11);
                for (int Bar=0; Bar<=Bay; ++Bar)
                    Box(Marking, X-.12+.085*Bar, 3.079, Z, .030, .016, .060);
                for (int Row=0; Row<2; ++Row)
                {
                    const double Length = .69+.095*((Shelf+2*Bay+Row)%5);
                    const double Y = 3.31+.27*Row, H = Z+.156;
                    Parts[Core].Emplace(HorizontalCore, FVector(X, Y, H)*100., FVector(.18,.18,Length));
                    Parts[CoreBand].Emplace(HorizontalCore, FVector(X+.5*Length-.077,Y,H)*100.,
                        FVector(.186,.186,.046));
                }
            }
        }
        Box(Shell, RackX, 3.42, 2.94, 4.34, .95, .103);
        Box(Luminaire, RackX, 2.962, 2.92, 4.09, .075, .035);
        // Street benches, divided glazing, bronze sun-breakers and a clerestory lantern.
        for (int Sign : {-1, 1})
        {
            const double X = Sign*7.05;
            Box(Stone, X, 1.60, .10, 3.25, .55, .37);
            Box(Bronze, X, 1.60, .47, 3.5, .73, .09);
            Box(Glass, Sign*9.85, 1.4, .20, .21, 5.55, 3.93);
            for (int Slat=0; Slat<8; ++Slat)
                Box(Bronze, Sign*10.08, -1.35+.75*Slat, .22, .32, .09, 3.87);
        }
        Box(Glass, 0., 2.5, 4.76, 13., 3.5, 1.1);
        Box(Shell, 0., 2.5, 5.86, 13.6, 4.05, .19);
        for (int I=-3; I<=3; ++I) Box(Steel, I*1.85, .73, 4.76, .13, .15, 1.1);
        for (int I=-2; I<=2; ++I)
        {
            const double X = 4.25*I;
            Box(Bronze, X, -7.3, Grade(X,-7.3)-.05, .20, .20, .83);
            Box(Luminaire, X, -7.3, Grade(X,-7.3)+.78, .18, .18, .12);
        }
    }
    else
    {
        // Drill headframe with open bracing, receiver silos and a sloping covered feed.
        constexpr double HeadX = -17., HeadY = 10.;
        const double Base = Grade(HeadX, HeadY);
        for (int S : {-1, 1})
        {
            for (int T : {-1, 1})
            {
                const FVector Foot(HeadX+2.6*S, HeadY+2.6*T, Base-.35);
                const FVector Crown(HeadX+1.25*S, HeadY+1.25*T, Base+11.8);
                Girder(Foot, Crown, .28);
                Girder(Foot, FVector(HeadX-1.9*S,HeadY+2.0*T,Base+6.1), .15);
            }
            const double SX = 11.+S*2.1, SY = 9., SZ = Grade(SX,SY);
            Box(Stone, SX, SY, SZ-.5, 3.8, 3.8, .88);
            Box(Pipe, SX, SY, SZ+.38, 3.5, 3.5, 6.3);
            Box(Pipe, SX, SY, SZ+6.68, 3.7, 3.7, .24);
        }
        Box(Bronze, HeadX, HeadY, Base+11.55, 4.45, 3.75, .52);
        Box(Marking, HeadX, HeadY, Base+12.08, .24, .24, .49);
        const FVector FeedStart(HeadX,HeadY+1.2,Base+3.2), FeedEnd(11.,10.,Grade(11.,10.)+6.2);
        Parts[Shell].Emplace((FeedEnd-FeedStart).Rotation(), (FeedEnd+FeedStart)*50.,
            FVector((FeedEnd-FeedStart).Size(), 1.34, .62));
        for (int I=1; I<4; ++I)
        {
            const FVector P = FMath::Lerp(FeedStart,FeedEnd,I*.25);
            Girder(FVector(P.X-.8,P.Y,Grade(P.X-.8,P.Y)-.3), P, .18);
            Girder(FVector(P.X+.8,P.Y,Grade(P.X+.8,P.Y)-.3), P, .18);
        }
    }
    BuildStreetWayfinding(Parts);
    for (int I=0; I<Count; ++I)
    {
        SiteMeshes[I]->ClearInstances();
        if (!Parts[I].IsEmpty()) SiteMeshes[I]->AddInstances(Parts[I], false, false, false);
    }
}

namespace ExchangeWayfinding
{
// Site metres. The guide line runs north from the lift bridge, east along the street
// south of the bollards, then north through the west bay to the counter aisle.
constexpr double GuideNorth = -9.5, BayEast = -2.1, AisleNorth = -1.;
// Pylon just ahead and to the right of someone stepping north off the bridge.
constexpr double PylonEast = 2.2, PylonNorth = 4.;
}

TArray<FVector> ASurveySettlement::StreetGuide() const
{
    TArray<FVector> Points;
    if (bQuarry || StreetExit.IsNearlyZero()) return Points;
    using namespace ExchangeWayfinding;
    for (const FVector2D& P : {FVector2D(StreetExit.X, StreetExit.Y), FVector2D(StreetExit.X, GuideNorth),
                               FVector2D(BayEast, GuideNorth), FVector2D(BayEast, AisleNorth)})
        Points.Add(StandingPoint(P.X, P.Y, 1.75));
    Points.Add(ServicePoint());
    return Points;
}

FVector ASurveySettlement::StreetPylon() const
{
    return StreetExit.IsNearlyZero() ? FVector::ZeroVector
        : StandingPoint(StreetExit.X + ExchangeWayfinding::PylonEast, StreetExit.Y + ExchangeWayfinding::PylonNorth, 2.2);
}

void ASurveySettlement::BuildStreetWayfinding(TArray<FTransform>* Parts)
{
    const bool bSign = !bQuarry && !StreetExit.IsNearlyZero();
    WayfindingFront->SetVisibility(bSign);
    WayfindingBack->SetVisibility(bSign);
    if (!bSign) return;
    using namespace ExchangeWayfinding;
    auto Piece = [&](MeridianSites::EPart Part, double X, double Y, double Base, double W, double D, double H)
    {
        Parts[Part].Emplace(FQuat::Identity, FVector(X, Y, Base + H * .5) * 100., FVector(W, D, H));
    };
    // Pylon beside the bridge landing, broad face to anyone stepping off the bridge.
    const double PX = StreetExit.X + PylonEast, PY = StreetExit.Y + PylonNorth, G = Grade(PX, PY);
    Piece(MeridianSites::Stone, PX, PY, G - .25, 1.55, .62, .5);
    Piece(MeridianSites::Shell, PX, PY, G + .25, 1.3, .4, 2.95);
    for (int Side : {-1, 1})
    {
        Piece(MeridianSites::Bronze, PX, PY + Side * .205, G + .55, 1.16, .02, 2.3);
        Piece(MeridianSites::Luminaire, PX + Side * .665, PY, G + .4, .04, .42, 2.7);
    }
    Piece(MeridianSites::Marking, PX, PY, G + 3.2, 1.34, .43, .12);
    const double Walk = FVector2D(-PX, -PY).Size();
    WayfindingFront->SetRelativeLocationAndRotation(FVector(PX, PY - .23, G + 2.05) * 100., FRotator(0., -90., 0.));
    WayfindingFront->SetText(FText::FromString(FString::Printf(
        TEXT("GEOLOGICAL\nEXCHANGE\n \nSURVEY DESK\n%.0f m   >"), FMath::RoundToDouble(Walk / 5.) * 5.)));
    WayfindingBack->SetRelativeLocationAndRotation(FVector(PX, PY + .23, G + 2.05) * 100., FRotator(0., 90., 0.));
    WayfindingBack->SetText(FText::FromString(TEXT("CIVIC STREET\nLIFT\n \nSTATION LOBBY\n<   EXPRESS")));

    // Amber floor marks every 2 m along the walking line, flush with the paving.
    const TArray<FVector> Line = {FVector(StreetExit.X, StreetExit.Y + 1., 0.), FVector(StreetExit.X, GuideNorth, 0.),
                                  FVector(BayEast, GuideNorth, 0.), FVector(BayEast, -4.2, 0.)};
    for (int I = 0; I + 1 < Line.Num(); ++I)
    {
        const FVector A = Line[I], B = Line[I + 1];
        const int Marks = FMath::Max(1, FMath::RoundToInt((B - A).Size() / 2.));
        for (int K = I == 0 ? 0 : 1; K <= Marks; ++K)
        {
            const FVector P = FMath::Lerp(A, B, double(K) / Marks);
            Parts[MeridianSites::Marking].Emplace(FRotator(0., 45., 0.).Quaternion(),
                FVector(P.X, P.Y, Grade(P.X, P.Y) + .008) * 100., FVector(.32, .32, .016));
        }
    }
}

#undef USING_MERIDIAN_SITE_PARTS
