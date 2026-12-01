#include "VolcanicFieldScene.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "TerrainAdaptiveMesh.h"
#include "TerrainGroups.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraComponent.h"
#if __has_include("../SurveyVessel.h")
#include "../SurveyVessel.h"
#endif
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Materials/MaterialInterface.h"

namespace VolcanicField
{
    using namespace TerrainGroups;

    // One original (+X) Meridian cell lies entirely north of the quarry route.
    // East and north increase along its two cube axes, as in the port's authored frame.
    constexpr int32 CellX = 95, CellY = 94;
    const FVector2D PlateauEN(22500.,15350.), MesaEN(27400.,15350.), RemnantEN(27750.,12900.);
    constexpr double ApronM = 680.;

    FVector2D EN(FVector World)
    {
        return FVector2D(World.Y, World.Z) * (SurveyTerrain::MeanRadius * .01 / World.X);
    }

    FVector Direction(FVector2D Meters)
    {
        return FVector(SurveyTerrain::MeanRadius, Meters.X * 100., Meters.Y * 100.).GetSafeNormal();
    }

    struct FCell
    {
        // A, B, C, D of the parent two triangles, in the same order as SurveyWorld.cpp.
        FVector Corners[4];
        FVector2D Low, High;
        FVector Planes[2];
        double PlaneD[2];

        double Radius(FVector2D UV, FVector Up) const
        {
            const int32 Side = UV.X + UV.Y <= 1. ? 0 : 1;
            return PlaneD[Side] / FVector::DotProduct(Planes[Side],Up);
        }

        FCell()
        {
            for (int32 I = 0; I < 4; ++I)
                Corners[I] = SurveyTerrain::Vertex(0, CellX + (I & 1), CellY + (I >> 1));
            Low = EN(Corners[0]);
            High = EN(Corners[3]);
            // Same two triangle planes as GroundRadius; these four native corners are fixed.
            for (int32 Side = 0; Side < 2; ++Side)
            {
                const FVector& A = Corners[Side * 3];
                Planes[Side] = FVector::CrossProduct(Corners[1]-A,Corners[2]-A).GetSafeNormal();
                PlaneD[Side] = FVector::DotProduct(Planes[Side],A);
            }
        }
    };

    const FCell& Cell()
    {
        static const FCell Value;
        return Value;
    }

    struct FForm
    {
        FVector2D Center;
        FRegion Profile;
        FVolcanicSampler Sample;
        FForm(FVector2D InCenter, const FRegion& InProfile)
            : Center(InCenter), Profile(InProfile), Sample(MakeVolcanicSampler(InProfile,EBody::Meridian,false)) {}
    };

    const TArray<FForm>& Forms()
    {
        static const TArray<FForm> Value = []
        {
            // The mesa uses the same site-0 cross-section as the matched exhibit.
            const FRegion Mesa = DemoPlanet(0).Regions[0];
            FRegion Plateau = Mesa, Remnant = Mesa;
            Plateau.Variant = EVariant::Plateau;
            Plateau.SizeMeters = 5100.;
            Plateau.ReliefMeters = 310.;
            Remnant.Variant = EVariant::Butte;
            Remnant.SizeMeters = 280.;
            Remnant.ReliefMeters = 105.;
            return TArray<FForm>{{PlateauEN,Plateau},{MesaEN,Mesa},{RemnantEN,Remnant}};
        }();
        return Value;
    }

    double Displacement(FVector2D Position, FMaterialWeights& OutMaterials, double* OutCoverage = nullptr)
    {
        const FCell& Domain = Cell();
        const FVector2D ToWestSouth = Position - Domain.Low, ToEastNorth = Domain.High - Position;
        const double Margin = FMath::Min(ToWestSouth.GetMin(), ToEastNorth.GetMin());
        if (OutCoverage) *OutCoverage = 0.;
        if (Margin <= 0.) return 0.;
        double Highest = 0.;
        double CombinedCoverage = 0.;
        for (const FForm& Form : Forms())
        {
            const FVector2D Offset = Position - Form.Center;
            FMaterialWeights Weights{};
            double Coverage;
            const double Height = Form.Sample(Offset, Weights, Coverage);
            // Union coverage continuously where the aprons of two remnants overlap.
            CombinedCoverage = FMath::Max(CombinedCoverage,Coverage);
            if (Height > Highest)
            {
                Highest = Height;
                OutMaterials = Weights;
            }
        }
        // Keep the perimeter and its derivative continuous even where the plateau's
        // long western apron approaches the edge of this cell.
        const double Border = FMath::SmoothStep(0., ApronM, Margin);
        if (OutCoverage) *OutCoverage = CombinedCoverage * Border;
        return Highest * Border;
    }

    double EasternCrossing(double ReliefM)
    {
        // Scan from the plain so a changed outline or a bench cannot select a
        // crossing on the inner side of the scarp. Distances are physical metres.
        double Outside = Cell().High.X;
        while (Outside > MesaEN.X)
        {
            double Inside = FMath::Max(MesaEN.X, Outside - 10.);
            if (AVolcanicFieldScene::ReliefMeters(Inside, MesaEN.Y) > ReliefM)
            {
                for (int32 I = 0; I < 16; ++I)
                {
                    const double Mid = .5 * (Inside + Outside);
                    if (AVolcanicFieldScene::ReliefMeters(Mid, MesaEN.Y) > ReliefM) Inside = Mid;
                    else Outside = Mid;
                }
                return .5 * (Inside + Outside);
            }
            Outside = Inside;
        }
        return MesaEN.X;
    }

    struct FBaseVertex { FVector Normal; FLinearColor Color; };

    FLinearColor BaseColor(FVector2D UV, const FBaseVertex (&Corners)[4])
    {
        const bool bLower = UV.X + UV.Y <= 1.;
        const float B = float(bLower ? UV.X : 1. - UV.Y), C = float(bLower ? UV.Y : 1. - UV.X);
        return Corners[bLower ? 0 : 3].Color * (1.f-B-C) + Corners[1].Color * B + Corners[2].Color * C;
    }

    // Stitch the refined mesh to the four unchanged parent corners, so a native
    // neighbouring face never has to match hanging vertices along this cutout.
    void AddCollar(TerrainAdaptiveMesh::FMesh& Mesh, int32 Last, FVector Origin, const FBaseVertex (&Base)[4])
    {
        TArray<int32> Edges[4];
        for (int32 I = 0; I < Mesh.Vertices.Num(); ++I)
        {
            const FIntVector P = Mesh.Vertices[I].Point;
            if (P.Y == 0) Edges[0].Add(I);
            if (P.X == Last) Edges[1].Add(I);
            if (P.Y == Last) Edges[2].Add(I);
            if (P.X == 0) Edges[3].Add(I);
        }
        const int32 First = Mesh.Vertices.Num();
        constexpr int32 Ring[] = {0,1,3,2};
        for (int32 I : Ring)
            Mesh.Vertices.Add({{}, {Cell().Corners[I] - Origin, 0., FLinearColor::Transparent, Base[I].Color}, Base[I].Normal});
        TArray<int32>& Indices = Mesh.Sections[0].Indices;
        for (int32 Side = 0; Side < 4; ++Side)
        {
            TArray<int32>& Edge = Edges[Side];
            Edge.Sort([&](int32 A, int32 B)
            {
                const auto& P = Mesh.Vertices[A].Point;
                const auto& Q = Mesh.Vertices[B].Point;
                const int32 Axis = Side % 2;
                return Side < 2 ? P[Axis] < Q[Axis] : P[Axis] > Q[Axis];
            });
            for (int32 I = 1; I < Edge.Num(); ++I)
                Indices.Append({First + Side, Edge[I-1], Edge[I]});
            Indices.Append({First + Side, Edge.Last(), First + (Side+1)%4});
        }
    }

    void BuildLOD(UProceduralMeshComponent& Component, bool bNear,
        const FBaseVertex (&Base)[4], bool bOverview = false)
    {
        const FCell& Domain = Cell();
        const FVector Origin = Domain.Corners[0];
        Component.SetRelativeLocation(Origin);
        const int32 Cells = bOverview ? 192 : 96;
        const int32 Last = Cells * TerrainAdaptiveMesh::CellSpan;
        auto Sample = [&](FIntVector Key) -> TerrainAdaptiveMesh::FSample
        {
            constexpr double Inset = .004; // similar inset rectangle preserves the native B--C diagonal
            const FVector2D UV = FVector2D(Inset) + FVector2D(Key.X,Key.Y) * ((1. - 2.*Inset) / Last);
            const FVector2D M = Domain.Low + (Domain.High - Domain.Low) * UV;
            FMaterialWeights Materials{};
            double Coverage;
            const double H = Displacement(M, Materials, &Coverage);
            const FVector Up = Direction(M);
            const double R = Domain.Radius(UV,Up) + H * 100.;
            // The authored shader reads RGB rock/cover/ejecta. The native regolith
            // shader reads the original triangle albedo from the two UV channels.
            const FLinearColor Weights(Materials.ExposedRock, Materials.SurfaceCover,
                Materials.Ejecta, Coverage);
            return {Up*R - Origin, H * 100., Weights, BaseColor(UV, Base)};
        };
        const TerrainAdaptiveMesh::FPatch Patch{{0,0,0},{1,0,0},{0,1,0},{Cells,Cells}};
        // At the 36 km overview distance, use the same spherical height, apron,
        // normal samples, materials and perimeter, with a one-metre midpoint tolerance.
        auto Mesh = bOverview ? TerrainAdaptiveMesh::Build(MakeArrayView(&Patch,1),Sample,2,100.,100.)
            : TerrainAdaptiveMesh::BuildField(Patch, Sample, bNear);
        // Area-weighted triangle normals depend on diagonal direction on narrow benches.
        // Use derivatives of this exact sampled profile for the shading normal on the field.
        // Both LODs then shade the same body-space point identically even in the native plain.
        auto Position = [&](FVector2D M)
        {
            FMaterialWeights Weights{};
            const FVector Up = Direction(M);
            const double R = Domain.Radius((M - Domain.Low)/(Domain.High - Domain.Low),Up);
            return Up * (R + 100. * Displacement(M,Weights));
        };
        constexpr double HalfStepM = .5;
        for (auto& Vertex : Mesh.Vertices)
        {
            const FVector2D M = EN(Vertex.Sample.Position + Origin);
            const FVector East = Position(M + FVector2D(HalfStepM,0.)) - Position(M - FVector2D(HalfStepM,0.));
            const FVector North = Position(M + FVector2D(0.,HalfStepM)) - Position(M - FVector2D(0.,HalfStepM));
            const FVector VolcanicNormal = FVector::CrossProduct(East,North).GetSafeNormal();
            const FVector2D UV = (M-Domain.Low)/(Domain.High-Domain.Low);
            const bool bLower = UV.X+UV.Y<=1.;
            const double B = bLower ? UV.X : 1.-UV.Y, C = bLower ? UV.Y : 1.-UV.X;
            const FVector NativeNormal = (Base[bLower ? 0 : 3].Normal * (1.-B-C)
                + Base[1].Normal * B + Base[2].Normal * C).GetSafeNormal();
            Vertex.Normal = FMath::Lerp(NativeNormal,VolcanicNormal,double(Vertex.Sample.Color.A)).GetSafeNormal();
        }
        AddCollar(Mesh, Last, Origin, Base);
        TerrainAdaptiveMesh::CreateSection(Mesh,0,Component,true);
    }
}

AVolcanicFieldScene::AVolcanicFieldScene()
{
    NearField = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("VolcanicFieldNear"));
    FarField = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("VolcanicFieldFar"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
        TEXT("/Game/Prototype/VolcanicField/MI_VolcanicField_Meridian"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Apron(
        TEXT("/Game/Prototype/VolcanicField/MI_VolcanicApron_Meridian"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> StockRegolith(TEXT("/Game/Survey/M_Regolith"));
    for (UProceduralMeshComponent* Component : {NearField.Get(),FarField.Get()})
    {
        Component->SetMaterial(0,Material.Object);
        Component->SetMaterial(1,StockRegolith.Object);
        Component->SetMaterial(2,Apron.Object);
        Component->SetupAttachment(GetRootComponent());
        Component->bUseAsyncCooking = false;
        Component->bUseComplexAsSimpleCollision = true;
        Component->SetCollisionProfileName(TEXT("BlockAll"));
        Component->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetCanEverAffectNavigation(false);
    }
}

void AVolcanicFieldScene::PrepareField()
{
    using namespace VolcanicField;
    if (IsValid(ParentTile) && GetTiles().Contains(ParentTile) && NearField->GetNumSections() > 0
        && FarField->GetNumSections() > 0 && NativeIndices.IsValidIndex(NativeCellIndex + 5))
    {
        SetGroupEnabled(bGroupEnabled);
        return;
    }
    // Find the original pair by its vertices, independent of render tile numbering.
    for (UProceduralMeshComponent* Tile : GetTiles())
    {
        const FProcMeshSection* Fine = Tile->GetProcMeshSection(0);
        if (!Fine) continue;
        int32 Indices[4];
        FBaseVertex Base[4];
        bool bFound = true;
        for (int32 J = 0; J < 4; ++J)
        {
            const FVector Local = Cell().Corners[J] - Tile->GetRelativeLocation();
            Indices[J] = Fine->ProcVertexBuffer.IndexOfByPredicate(
                [&](const FProcMeshVertex& V) { return V.Position.Equals(Local, .1); });
            if (Indices[J] == INDEX_NONE) { bFound = false; break; }
            const FProcMeshVertex& V = Fine->ProcVertexBuffer[Indices[J]];
            Base[J] = {V.Normal, V.Color.ReinterpretAsLinear()};
        }
        if (!bFound) continue;
        const uint32 Expected[] = {uint32(Indices[0]),uint32(Indices[2]),uint32(Indices[1]),
            uint32(Indices[1]),uint32(Indices[2]),uint32(Indices[3])};
        for (int32 I = 0; I+5 < Fine->ProcIndexBuffer.Num(); I += 3)
        {
            if (FMemory::Memcmp(Fine->ProcIndexBuffer.GetData()+I,Expected,sizeof(Expected)) != 0) continue;
            ParentTile = Tile;
            NativeCellIndex = I;
            NativeIndices = Fine->ProcIndexBuffer;
            BuildLOD(*NearField,true,Base);
            BuildLOD(*FarField,false,Base);
            SetGroupEnabled(bGroupEnabled);
            return;
        }
    }
    ensureMsgf(false,TEXT("Volcanic field could not find its two original Meridian facets"));
}

bool AVolcanicFieldScene::BuildStreamingOverview(UProceduralMeshComponent& Target) const
{
    if (!ParentTile || !NativeIndices.IsValidIndex(NativeCellIndex+5)) return false;
    const FProcMeshSection* Tile=ParentTile->GetProcMeshSection(0);
    if (!Tile) return false;
    VolcanicField::FBaseVertex Base[4];
    constexpr int32 CornerIndex[] = {0,2,1,5}; // A,C,B; B,C,D
    for (int32 J=0; J<4; ++J)
    {
        const auto& V=Tile->ProcVertexBuffer[NativeIndices[NativeCellIndex+CornerIndex[J]]];
        Base[J]={V.Normal,V.Color.ReinterpretAsLinear()};
    }
    for (int32 Slot=0; Slot<3; ++Slot) Target.SetMaterial(Slot,NearField->GetMaterial(Slot));
    VolcanicField::BuildLOD(Target,false,Base,true);
    return Target.GetNumSections()==3;
}

void AVolcanicFieldScene::SetGroupEnabled(bool bEnabled)
{
    bGroupEnabled = bEnabled;
    for (UHierarchicalInstancedStaticMeshComponent* Bed : RockBeds)
    {
        if (!Bed) continue;
        Bed->SetVisibility(bEnabled);
        Bed->SetCollisionEnabled(bEnabled ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    }
    if (!ParentTile) return;
    const FProcMeshSection* Existing = ParentTile->GetProcMeshSection(0);
    const FProcMeshSection* Far = ParentTile->GetProcMeshSection(1);
    if (!Existing) return;
    const int32 Count = NativeIndices.Num() - (bEnabled ? 6 : 0);
    if (Existing->ProcIndexBuffer.Num() == Count && Far && Far->ProcIndexBuffer.Num() == Count)
    {
        SwitchSurface();
        return;
    }
    FProcMeshSection Native = *Existing;
    Native.ProcIndexBuffer = NativeIndices;
    if (bEnabled) Native.ProcIndexBuffer.RemoveAt(NativeCellIndex,6);
    // Hold the surrounding native tile at identical fine detail in both A/B scenes.
    // Its neighbours already retain every fine boundary vertex at either detail.
    const bool bFine = ParentTile->IsMeshSectionVisible(0);
    Native.bSectionVisible = bFine;
    ParentTile->SetProcMeshSection(0,Native);
    Native.bEnableCollision = false;
    Native.bSectionVisible = !bFine;
    ParentTile->SetProcMeshSection(1,Native);
    SwitchSurface();
}

void AVolcanicFieldScene::SwitchSurface()
{
    for (UProceduralMeshComponent* Component : {NearField.Get(),FarField.Get()})
    {
        const bool bActive = bGroupEnabled && Component == SurfaceMesh();
        Component->SetVisibility(bActive);
        Component->SetCollisionEnabled(bActive ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    }
}

UProceduralMeshComponent* AVolcanicFieldScene::MeshForDetail(bool bNear) const
{
    return bNear ? NearField.Get() : FarField.Get();
}

void AVolcanicFieldScene::UpdateFieldDetail(FVector Viewer)
{
    using namespace VolcanicField;
    if (!ParentTile) return;
    double ClosestCm = UE_DOUBLE_BIG_NUMBER;
    for (const FForm& Form : Forms())
    {
        const FVector Point = SitePosition(Form.Center.X, Form.Center.Y, 0.);
        const double BoundCm = 100. * (.65 * Form.Profile.SizeMeters + ApronM);
        ClosestCm = FMath::Min(ClosestCm, FVector::Distance(Point, Viewer)-BoundCm);
    }
    bool bNear = ClosestCm < (bNearDetail ? 400000. : 300000.);
    if (!bNear && Viewer.X > 0.)
    {
        const FVector2D M = EN(Viewer);
        const FCell& Domain = Cell();
        if (M.X >= Domain.Low.X && M.X <= Domain.High.X && M.Y >= Domain.Low.Y && M.Y <= Domain.High.Y)
            bNear = Viewer.Size() - SitePosition(M.X,M.Y,0.).Size() < 30000.;
    }
    if (bNear != bNearDetail)
    {
        bNearDetail = bNear;
        SwitchSurface();
    }
}

void AVolcanicFieldScene::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    PrepareField();
}

void AVolcanicFieldScene::BeginPlay()
{
    Super::BeginPlay();
    PrepareField();
    PopulateFieldRocks();
    SetGroupEnabled(bGroupEnabled);
}

void AVolcanicFieldScene::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
    {
        FVector Eye; FRotator Rotation;
        PC->GetPlayerViewPoint(Eye,Rotation);
        UpdateFieldDetail(Eye);
    }
}

double AVolcanicFieldScene::ReliefMeters(double E, double N)
{
    TerrainGroups::FMaterialWeights Materials{};
    return VolcanicField::Displacement({E,N},Materials);
}

double AVolcanicFieldScene::VolcanicCoverage(FVector2D EastNorth)
{
    TerrainGroups::FMaterialWeights Materials{};
    double Coverage;
    VolcanicField::Displacement(EastNorth, Materials, &Coverage);
    return Coverage;
}

FVector AVolcanicFieldScene::SitePosition(double E, double N, double HeightAboveSurfaceMeters)
{
    const FVector Up = VolcanicField::Direction({E,N});
    return Up * (SurveyTerrain::GroundRadius(Up) + 100.*(ReliefMeters(E,N)+HeightAboveSurfaceMeters));
}

FVector2D AVolcanicFieldScene::WalkStartEN()
{
    using namespace VolcanicField;
    const double PlannedEast = MesaEN.X + .5 * DemoPlanet(0).Regions[0].SizeMeters + ApronM;
    // A one-millimetre threshold ignores cancellation residue in a rounded
    // piecewise-linear art profile long after its apron reaches the native plain.
    static const double East = FMath::Max3(PlannedEast, EasternCrossing(.001), WalkEndEN().X + ApronM) + 8.;
    return {East, MesaEN.Y};
}

FVector2D AVolcanicFieldScene::WalkEndEN()
{
    using namespace VolcanicField;
    // Walk inward from the plain until the east transect turns from talus to
    // cliff. Stand three metres outside that bend, on the walkable side.
    static const double East = []
    {
        auto IsCliff = [](double E)
        {
            constexpr double HalfStepM = .5;
            const double Rise = ReliefMeters(E-HalfStepM,MesaEN.Y)-ReliefMeters(E+HalfStepM,MesaEN.Y);
            return Rise/(2.*HalfStepM) > 1.; // forty-five degrees along the transect
        };
        double Outside = Cell().High.X;
        for (double Inside = Outside-2.; Inside > MesaEN.X; Inside -= 2.)
        {
            if (IsCliff(Inside))
            {
                for (int32 I=0; I<16; ++I)
                {
                    const double Mid = .5*(Outside+Inside);
                    if (IsCliff(Mid)) Inside=Mid; else Outside=Mid;
                }
                return .5*(Outside+Inside) + 3.;
            }
            Outside = Inside;
        }
        ensureMsgf(false,TEXT("No talus-to-cliff break on the field's eastern walk"));
        return Outside;
    }();
    return {East, MesaEN.Y};
}

void AVolcanicFieldPilot::StageView(const FVector& Eye, const FVector& Aim)
{
    const FVector Up = Eye.GetSafeNormal(), Direction = (Aim-Eye).GetSafeNormal();
    Heading = FVector::VectorPlaneProject(Direction,Up).GetSafeNormal();
    Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Direction.Dot(Up),-1.,1.)));
    FQuat Hull = FRotationMatrix::MakeFromZX(Up,Heading).ToQuat();
    FVector Seat = FVector::ZeroVector;
    FRotator CameraLook(Pitch,0.,0.);
#if __has_include("../SurveyVessel.h")
    if (IsFlying())
    {
        // Walkable-vessel flight places the camera at the physical seat and
        // aims the hull. The survey prototype instead aims the origin camera.
        FlightTilt = FRotator(Pitch,0.,0.);
        Hull *= FlightTilt.Quaternion();
        Seat = SurveyVessel::SeatEye;
        CameraLook = FRotator::ZeroRotator;
    }
#endif
    SetActorLocationAndRotation(Eye-Hull.RotateVector(Seat),Hull);
    Camera->SetRelativeLocationAndRotation(Seat,CameraLook);
    if (IsFlying()) Ship->SetActorLocationAndRotation(GetActorLocation(),Hull);
}

void AVolcanicFieldPilot::BeginPlay()
{
    Super::BeginPlay();
    bCheckpointEnabled = false;
    bFlying = true;
    const FVector Start = AVolcanicFieldScene::SitePosition(27400.,3800.,3000.);
    const FVector Crown = AVolcanicFieldScene::SitePosition(27400.,15350.,0.);
    StageView(Start,Crown);
#if !__has_include("../SurveyVessel.h")
    Ship->SetActorHiddenInGame(true);
#endif
    MarkPosition(TEXT("Volcanic field / mesa crown"), Crown, TEXT("Volcanic field fixture"));
}

AVolcanicFieldMode::AVolcanicFieldMode()
{
    DefaultPawnClass = AVolcanicFieldPilot::StaticClass();
}

void AVolcanicFieldMode::StartPlay()
{
    if (!TActorIterator<ASurveyPlanet>(GetWorld()))
        GetWorld()->SpawnActor<AVolcanicFieldScene>();
    Super::StartPlay();
}
