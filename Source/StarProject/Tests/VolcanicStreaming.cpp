// Reproducible regional geometry-streaming experiment. No production map or save is opened.
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/VolcanicFieldScene.h"
#include "../SurveyTerrain.h"
#include "Async/Async.h"
#include "Camera/CameraActor.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "RHIStats.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/StrongObjectPtr.h"
#include "UnrealClient.h"

namespace VolcanicStreaming
{
// Six passes reverse order after the midpoint. Each pass follows the same two return flights.
constexpr int32 Counts[] = {0, 1, 3, 3, 1, 0};
constexpr int32 TravelFrames = 144, HoldNearFrames = 192, HoldFarFrames = 72;
constexpr int32 Cycle = 2 * TravelFrames + HoldNearFrames + HoldFarFrames;
constexpr int32 FramesPerPass = 2 * Cycle;
constexpr double EnterCm = 5600000., LeaveCm = 6200000.;
constexpr int32 TrianglesPerShard = 24576, RocksPerBed = 128;
struct FPayload
{
    TArray<FProcMeshSection> Sections;
    TArray<int32> MaterialSlots;
    TArray<TArray<FTransform>> Rocks;
    double ReadMs=0.;
};

struct FGroup
{
    FVector Mirror, Corners[4], Origin, Center;
    FVector2D Low, Extent;
    FLinearColor Colors[4];
    FVector Normals[4];
    UProceduralMeshComponent* Tile = nullptr;
    UProceduralMeshComponent* Ground = nullptr;
    TArray<UProceduralMeshComponent*> Surfaces;
    TUniquePtr<FPayload> Payload;
    int32 NextShard=0, NextLayer=0, NextRock=0;
    bool bResident=false, bRetiring=false;
    double RequestTime=0.;
    FVector Landmark;
    FProcMeshSection Cut;
    TArray<UHierarchicalInstancedStaticMeshComponent*> Beds;
    FPlane Planes[2];
    int32 InstanceCount = 0;
    FString File;
    int64 DiskBytes = 0, BufferBytes = 0;
    int32 Triangles = 0, Loads = 0, Unloads = 0;
};

FVector2D GridPoint(FVector V) { return FVector2D(V.Y,V.Z) * (SurveyTerrain::MeanRadius / (100. * V.X)); }
FVector EyeAt(FVector2D EN, double AltMeters)
{
    const FVector Up = FVector(SurveyTerrain::MeanRadius, EN.X * 100., EN.Y * 100.).GetSafeNormal();
    return Up * (SurveyTerrain::GroundRadius(Up) + AltMeters * 100.);
}

bool FindCell(ASurveyPlanet& Planet, int32 X, int32 Y, FGroup& G)
{
    for (int32 J = 0; J < 4; ++J)
        G.Corners[J] = SurveyTerrain::Vertex(0,X + (J & 1),Y + (J >> 1));
    G.Low = GridPoint(G.Corners[0]);
    G.Extent = GridPoint(G.Corners[3]) - G.Low;
    G.Origin = G.Corners[0];
    G.Planes[0]=FPlane(G.Corners[0],G.Corners[1],G.Corners[2]);
    G.Planes[1]=FPlane(G.Corners[3],G.Corners[2],G.Corners[1]);
    G.Center = EyeAt(G.Low + G.Extent * .5, 0.);
    for (UProceduralMeshComponent* Tile : Planet.GetTiles())
    {
        const FProcMeshSection* Fine = Tile->GetProcMeshSection(0);
        if (!Fine) continue;
        int32 Id[4];
        bool Found = true;
        for (int32 J=0; J<4; ++J)
        {
            const FVector Local = Tile->GetComponentTransform().InverseTransformPosition(G.Corners[J]);
            Id[J] = Fine->ProcVertexBuffer.IndexOfByPredicate([&](const FProcMeshVertex& V){ return V.Position.Equals(Local,.1); });
            if (Id[J] == INDEX_NONE) { Found = false; break; }
            G.Colors[J] = Fine->ProcVertexBuffer[Id[J]].Color.ReinterpretAsLinear();
            G.Normals[J] = Fine->ProcVertexBuffer[Id[J]].Normal;
        }
        if (!Found) continue;
        const uint32 Expected[] = {uint32(Id[0]),uint32(Id[2]),uint32(Id[1]),uint32(Id[1]),uint32(Id[2]),uint32(Id[3])};
        for (int32 I=0; I + 5 < Fine->ProcIndexBuffer.Num(); I+=3)
        {
            if (FMemory::Memcmp(Fine->ProcIndexBuffer.GetData()+I,Expected,sizeof(Expected))) continue;
            G.Tile = Tile;
            G.Cut = *Fine;
            G.Cut.ProcIndexBuffer.RemoveAt(I,6);
            return true;
        }
    }
    return false;
}

// Split the two original native faces out once. The zero, one and three group
// flights share this exact surround and fallback. Switching it never recooks the tile.
void PrepareGround(FGroup& G,ASurveyPlanet& Planet)
{
    const bool Fine=G.Tile->IsMeshSectionVisible(0);
    G.Cut.bSectionVisible=Fine;
    G.Tile->SetProcMeshSection(0,G.Cut);
    G.Cut.bEnableCollision=false;
    G.Cut.bSectionVisible=!Fine;
    G.Tile->SetProcMeshSection(1,G.Cut);
    G.Ground=NewObject<UProceduralMeshComponent>(&Planet);
    G.Ground->SetupAttachment(Planet.GetRootComponent());
    G.Ground->SetRelativeLocation(G.Origin);
    G.Ground->SetMaterial(0,G.Tile->GetMaterial(0));
    G.Ground->SetCollisionProfileName(TEXT("BlockAll"));
    G.Ground->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Ignore);
    G.Ground->bUseComplexAsSimpleCollision=true;
    FProcMeshSection Native;
    Native.bEnableCollision=true;
    for (int32 J=0; J<4; ++J)
    {
        auto& Vertex=Native.ProcVertexBuffer.AddDefaulted_GetRef();
        Vertex.Position=G.Corners[J]-G.Origin;
        Vertex.Normal=G.Normals[J];
        Vertex.Color=G.Colors[J].ToFColor(false);
        Native.SectionLocalBox+=Vertex.Position;
    }
    Native.ProcIndexBuffer={0,2,1,1,2,3};
    G.Ground->SetProcMeshSection(0,Native);
    G.Ground->RegisterComponent();
}

void UseNativeGround(FGroup& G,bool bNative)
{
    G.Ground->SetMeshSectionVisible(0,bNative);
    G.Ground->SetCollisionEnabled(bNative ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

// Run-local binary payload. Each file is generated and consumed by this UE executable.
void Transfer(FArchive& Ar, TArray<FProcMeshSection>& Sections,TArray<int32>& Slots,TArray<TArray<FTransform>>& Rocks)
{
    int32 Count = Sections.Num();
    Ar << Count;
    if (Count < 1 || Count > 4096) { Ar.SetError(); return; }
    Ar << Slots;
    if (Slots.Num()!=Count || Slots.ContainsByPredicate([](int32 Slot){return Slot<0 || Slot>2;}))
        { Ar.SetError(); return; }
    if (Ar.IsLoading()) Sections.SetNum(Count);
    for (FProcMeshSection& S : Sections)
    {
        int32 N = S.ProcVertexBuffer.Num();
        Ar << N;
        if (N < 0 || N > 10000000) { Ar.SetError(); return; }
        if (Ar.IsLoading()) S.ProcVertexBuffer.SetNum(N);
        for (auto& V : S.ProcVertexBuffer)
            Ar << V.Position << V.Normal << V.Tangent.TangentX << V.Tangent.bFlipTangentY << V.Color
               << V.UV0 << V.UV1 << V.UV2 << V.UV3;
        Ar << S.ProcIndexBuffer << S.SectionLocalBox << S.bEnableCollision << S.bSectionVisible;
    }
    Ar << Rocks;
}

// Place the same physical group into a reflected native cell. Preserve its authored relief
// above local ground, winding and material mask; use the destination native albedo in UV0/1.
double BaseRadius(FVector Up,const FGroup& G)
{
    const FVector2D UV=(GridPoint(Up)-G.Low)/G.Extent;
    const FPlane& P=G.Planes[UV.X+UV.Y<=1. ? 0 : 1];
    return P.W/FVector::DotProduct(P,Up);
}

FVector Reproject(FVector Old,const FGroup& Original,const FGroup& Dest)
{
    const FVector Reflected=Old*Dest.Mirror;
    const FVector Up=Reflected.GetSafeNormal();
    return Reflected+(BaseRadius(Up,Dest)-BaseRadius(Old.GetSafeNormal(),Original))*Up;
}

#include "VolcanicStreamingAccuracy.h"

bool Bake(UProceduralMeshComponent& Template, const TArray<UHierarchicalInstancedStaticMeshComponent*>& SourceBeds,
    const FGroup& Original,FGroup& G)
{
    TArray<FProcMeshSection> Sections;
    TArray<int32> Slots;
    for (int32 J=0; J<Template.GetNumSections(); ++J)
    {
        const auto* Source = Template.GetProcMeshSection(J);
        if (!Source) return false;
        FProcMeshSection S=*Source;
        S.SectionLocalBox.Init();
        for (auto& V : S.ProcVertexBuffer)
        {
            const FVector Old = Template.GetComponentTransform().TransformPosition(V.Position);
            const FVector World = Reproject(Old,Original,G);
            V.Position = World - G.Origin;
            V.Normal *= G.Mirror;
            V.Tangent.TangentX *= G.Mirror;
            if (G.Mirror.Y * G.Mirror.Z < 0.) V.Tangent.bFlipTangentY = !V.Tangent.bFlipTangentY;
            const FVector2D UV = (GridPoint(World) - G.Low) / G.Extent;
            const bool Lower = UV.X + UV.Y <= 1.;
            const float B = Lower ? UV.X : 1. - UV.Y, C = Lower ? UV.Y : 1. - UV.X;
            const auto Base = G.Colors[Lower ? 0 : 3]*(1.f-B-C) + G.Colors[1]*B + G.Colors[2]*C;
            if (J==1) // Stock M_Regolith consumes native vertex colors directly.
            {
                V.Color=Base.ToFColor(false);
                V.UV0=V.UV1=FVector2D::ZeroVector;
            }
            else
            {
                V.UV0=FVector2D(Base.R,Base.G);
                V.UV1.X=Base.B;
            }
            if (J==1 || V.Color.A==0)
                V.Normal=(G.Normals[Lower ? 0 : 3]*(1.-B-C)+G.Normals[1]*B+G.Normals[2]*C).GetSafeNormal();
            S.SectionLocalBox += V.Position;
        }
        if (G.Mirror.Y * G.Mirror.Z < 0.)
            for (int32 I=0; I<S.ProcIndexBuffer.Num(); I+=3) Swap(S.ProcIndexBuffer[I+1],S.ProcIndexBuffer[I+2]);
        // Bound one game-thread registration and one async Chaos cook. Preserve every
        // original triangle, vertex attribute, winding, material and sampling position.
        const FProcMeshSection& Whole=S;
        for (int32 First=0; First<Whole.ProcIndexBuffer.Num(); First+=3*TrianglesPerShard)
        {
            auto& Shard=Sections.AddDefaulted_GetRef();
            Slots.Add(J);
            Shard.bEnableCollision=Whole.bEnableCollision;
            Shard.bSectionVisible=false;
            const int32 End=FMath::Min(First+3*TrianglesPerShard,Whole.ProcIndexBuffer.Num());
            TMap<uint32,uint32> ToLocal;
            Shard.ProcIndexBuffer.Reserve(End-First);
            for (int32 N=First; N<End; ++N)
            {
                const uint32 Old=Whole.ProcIndexBuffer[N];
                if (const uint32* Found=ToLocal.Find(Old)) { Shard.ProcIndexBuffer.Add(*Found); continue; }
                const auto& Vertex=Whole.ProcVertexBuffer[Old];
                const uint32 Local=Shard.ProcVertexBuffer.Add(Vertex);
                ToLocal.Add(Old,Local);
                Shard.ProcIndexBuffer.Add(Local);
                Shard.SectionLocalBox+=Vertex.Position;
            }
            G.Triangles+=Shard.ProcIndexBuffer.Num()/3;
            G.BufferBytes+=int64(Shard.ProcVertexBuffer.Num())*sizeof(FProcMeshVertex)+int64(Shard.ProcIndexBuffer.Num())*sizeof(uint32);
        }
    }
    TArray<TArray<FTransform>> Rocks;
    for (const auto* Bed : SourceBeds)
    {
        auto& Instances=Rocks.AddDefaulted_GetRef();
        Instances.Reserve(Bed->GetInstanceCount());
        for (int32 N=0; N<Bed->GetInstanceCount(); ++N)
        {
            FTransform T;
            if (!Bed->GetInstanceTransform(N,T,true)) return false;
            const FVector X=T.GetUnitAxis(EAxis::X)*G.Mirror;
            const FVector Z=T.GetUnitAxis(EAxis::Z)*G.Mirror;
            const FVector Scale=T.GetScale3D()*FVector(1.,G.Mirror.Y*G.Mirror.Z,1.);
            Instances.Emplace(FRotationMatrix::MakeFromXZ(X,Z).ToQuat(),Reproject(T.GetLocation(),Original,G)-G.Origin,Scale);
        }
        G.InstanceCount+=Instances.Num();
        G.BufferBytes+=int64(Instances.Num())*sizeof(FTransform);
    }
    TArray<uint8> Bytes;
    FMemoryWriter Writer(Bytes);
    Transfer(Writer,Sections,Slots,Rocks);
    G.DiskBytes = Bytes.Num();
    return !Writer.IsError() && FFileHelper::SaveArrayToFile(Bytes,*G.File);
}

FPayload Read(const FString& Filename)
{
    const double Begin=FPlatformTime::Seconds();
    FPayload P;
    TArray<uint8> Bytes;
    if (FFileHelper::LoadFileToArray(Bytes,*Filename))
    {
        FMemoryReader Reader(Bytes);
        Transfer(Reader,P.Sections,P.MaterialSlots,P.Rocks);
        if (Reader.IsError() || !Reader.AtEnd()) P.Sections.Empty();
    }
    P.ReadMs=(FPlatformTime::Seconds()-Begin)*1000.;
    return P;
}

struct FFrame
{
    int32 Pass, Limit, Frame, Resident, Pending, Calls;
    int64 Triangles, GeometryBytes, ProcessBytes;
    int32 Rocks, Common;
    double Ms;
};

class FExperiment : public IAutomationLatentCommand
{
public:
    FExperiment(FAutomationTestBase& T, FString Folder, ASurveyPlanet& P, ASurveyStar& S, ACameraActor& C, APlayerController& Controller)
        : Test(T),Dir(MoveTemp(Folder)),Planet(&P),Star(&S),Camera(&C),PC(&Controller),Previous(Controller.GetViewTarget()) {}

    bool Setup()
    {
        IFileManager::Get().MakeDirectory(*Dir,true);
        auto* Source = Planet->GetWorld()->SpawnActor<AVolcanicFieldScene>();
        if (!Source) return false;
        auto* Reference=Source->MeshForDetail(true);
        const bool FullDetail=FParse::Param(FCommandLine::Get(),TEXT("VolcanicStreamFullDetail"));
        auto* Overview=NewObject<UProceduralMeshComponent>(Source);
        auto* Template=FullDetail ? Reference : Overview;
        if (!FullDetail)
        {
            Overview->SetupAttachment(Source->GetRootComponent());
            Overview->SetVisibility(false);
            Overview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Overview->RegisterComponent();
            if (!Source->BuildStreamingOverview(*Overview)) {Test.AddError(TEXT("Could not build overview from the field sampler")); return false;}
        }
        TArray<UHierarchicalInstancedStaticMeshComponent*> SourceBeds;
        for (auto* Component : Source->GetComponentsByTag(UHierarchicalInstancedStaticMeshComponent::StaticClass(),TEXT("VolcanicDressing")))
        {
            auto* Bed=CastChecked<UHierarchicalInstancedStaticMeshComponent>(Component);
            SourceBeds.Add(Bed);
            Models.Emplace(Bed->GetStaticMesh());
        }
        bool Good=Template && Template->GetNumSections()==3 && SourceBeds.Num()>0 &&
            Template->GetProcMeshSection(0)->bEnableCollision && Template->GetProcMeshSection(1)->bEnableCollision && Template->GetProcMeshSection(2)->bEnableCollision;
        UE_LOG(LogTemp,Display,TEXT("Streaming fixture: field sections %d, beds %d, planet location %s, source location %s"),
            Template ? Template->GetNumSections() : -1, SourceBeds.Num(), *Planet->GetActorLocation().ToString(), *Source->GetActorLocation().ToString());
        if (!Good) Test.AddError(TEXT("Streaming source must have 3 disjoint colliding material sections, and populated rock beds"));
        if (Good)
            for (int32 J=0; J<Template->GetNumSections(); ++J) Materials.Emplace(Template->GetMaterial(J));
        for (int32 I=0; I<3 && Good; ++I)
        {
            FGroup& G=Groups[I];
            G.Mirror=FVector(1.,I==1 ? -1. : 1., I==2 ? -1. : 1.);
            const int32 X=I==1 ? SurveyTerrain::Cells-96 : 95;
            const int32 Y=I==2 ? SurveyTerrain::Cells-95 : 94;
            G.File=FPaths::Combine(Dir,FString::Printf(TEXT("group-%d.bin"),I));
            Good=FindCell(*Planet,X,Y,G);
            if (!Good) { Test.AddError(FString::Printf(TEXT("Missing native indexed cell (%d,%d) in planet's %d tiles"),X,Y,Planet->GetTiles().Num())); break; }
            UE_LOG(LogTemp,Display,TEXT("Found (%d,%d) in tile %s for stream bake"),X,Y,*G.Tile->GetName());
            Good=FullDetail || ValidateOverview(*Reference,*Template,Groups[0],G,Test);
            if (!Good) break;
            // Even the closest eye on this flight is over 35 km above ground.
            // Physical rock dressing has a 1.5 km draw range. Its near payload was
            // measured separately; this overview doesn't request it.
            const TArray<UHierarchicalInstancedStaticMeshComponent*> EmptyBeds;
            Good=Bake(*Template,FullDetail ? SourceBeds : EmptyBeds,Groups[0],G);
            if (!Good) { Test.AddError(FString::Printf(TEXT("Failed encoding/writing group %d (%lld bytes) to %s"),I,G.DiskBytes,*G.File)); break; }
            if (Good)
            {
                for (int32 J=0; J<I; ++J)
                    if (G.Tile==Groups[J].Tile) { Test.AddError(FString::Printf(TEXT("Group %d shares parent tile with group %d"),I,J)); Good=false; }
                G.Landmark=Reproject(Source->SitePosition(27400.,15350.,0.),Groups[0],G);
                PrepareGround(G,*Planet);
                UE_LOG(LogTemp,Display,TEXT("Wrote volcanic group %d: %lld bytes"),I,G.DiskBytes);
                Test.AddInfo(FString::Printf(TEXT("Group %d cell (%d,%d), %d tris, %d rocks, %lld CPU vertex/index/transform bytes, %lld disk bytes"),I,X,Y,G.Triangles,G.InstanceCount,G.BufferBytes,G.DiskBytes));
            }
        }
        if (!FullDetail) Overview->ClearAllMeshSections();
        for (bool Near : {true,false}) if (auto* M=Source->MeshForDetail(Near)) M->ClearAllMeshSections();
        for (auto* Bed : SourceBeds) Bed->ClearInstances();
        Source->Destroy();
        Camera->GetCameraComponent()->FieldOfView=92.f;
        Camera->GetCameraComponent()->bConstrainAspectRatio=false;
        PC->SetViewTarget(Camera);
        Frames.Reserve(FramesPerPass*UE_ARRAY_COUNT(Counts));
        return Good;
    }

    bool Update() override
    {
        if (GFrameCounter==LastFrame) return false;
        LastFrame=GFrameCounter;
        // The frame delta is for the frame just completed. Group/register/unload events
        // attached to that earlier frame can therefore be correlated with its measured cost.
        if (!Frames.IsEmpty() && Frames.Last().Ms==0.)
        {
            Frames.Last().Ms=FApp::GetDeltaTime()*1000.;
            Frames.Last().Calls=GNumDrawCallsRHI[0];
        }
        if (Pass==UE_ARRAY_COUNT(Counts) || bFailed) return Finish();
        if (Frame == -48)
        {
            UE_LOG(LogTemp,Display,TEXT("Volcanic stream pass %d of %d: %d enabled regions"),Pass+1,UE_ARRAY_COUNT(Counts),Counts[Pass]);
            for (auto& G : Groups) G.Loads=G.Unloads=0;
            PeakResident=0;
        }
        const int32 Phase=FMath::Max(0,Frame)%Cycle;
        const double Out=FMath::Clamp(double(Phase)/TravelFrames,0.,1.);
        const double Back=FMath::Clamp(double(Phase-TravelFrames-HoldNearFrames)/TravelFrames,0.,1.);
        const double Alpha=Out-Back;
        const FVector2D From(90000.,-65000.),To(0.,0.);
        const FVector Eye=EyeAt(FMath::Lerp(From,To,Alpha),36000.);
        const FVector Target=EyeAt(To,0.);
        Camera->SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromXZ(Target-Eye,FVector::ZAxisVector).Rotator());
        int32 Resident=0, Pending=0, RockCount=0;
        int64 Triangles=0,Bytes=0;
        const int32 Limit=Counts[Pass];
        const bool Common=Phase>=TravelFrames+HoldNearFrames-40 && Phase<TravelFrames+HoldNearFrames;
        for (int32 I=0; I<Limit; ++I)
        {
            FGroup& G=Groups[I];
            const double Distance=FVector::Distance(Eye,G.Center);
            if (Loads[I].IsValid() && Loads[I].IsReady())
            {
                G.Payload=MakeUnique<FPayload>(Loads[I].Get());
                Loads[I]=TFuture<FPayload>();
                if (G.Payload->Sections.IsEmpty()) { Test.AddError(TEXT("Regional mesh stream read failed")); bFailed=true; break; }
                Event(I,TEXT("read_decode"),G.Payload->ReadMs);
            }
            if (G.bResident && Distance>LeaveCm) BeginUnload(I);
            if (G.Payload && !G.bResident && Distance>LeaveCm && !G.bRetiring)
            {
                Test.AddError(TEXT("Region left the preload radius before its colliders were ready"));
                bFailed=true;
                break;
            }
            if (!G.bResident && !G.bRetiring && !G.Payload && !Loads[I].IsValid() && Distance<EnterCm)
            {
                G.RequestTime=FPlatformTime::Seconds();
                Event(I,TEXT("request"),0.);
                Loads[I]=Async(EAsyncExecution::ThreadPool,[File=G.File] { return Read(File); });
            }
        }
        // Round-robin across regions. Limit each tick's submission time and event
        // count, and stage the original tile until every replacement shape is usable.
        const double Deadline=FPlatformTime::Seconds()+.004;
        for (int32 Step=0,Idle=0; Limit && Step<12 && Idle<Limit && FPlatformTime::Seconds()<Deadline; ++Step)
        {
            const int32 I=(Next++ % Limit);
            if (Advance(I)) Idle=0; else ++Idle;
        }
        for (int32 I=0; I<Limit; ++I)
        {
            const auto& G=Groups[I];
            if (G.bResident) { ++Resident; Triangles+=G.Triangles; Bytes+=G.BufferBytes; RockCount+=G.InstanceCount; }
            Pending+=Loads[I].IsValid() || G.Payload.IsValid() || G.bRetiring;
            if (Phase==TravelFrames+HoldNearFrames-12)
            {
                FVector2D Pixel;
                int32 Width=0,Height=0;
                PC->GetViewportSize(Width,Height);
                const bool InView=PC->ProjectWorldLocationToScreen(G.Landmark,Pixel) &&
                    Pixel.X>0. && Pixel.X<Width && Pixel.Y>0. && Pixel.Y<Height;
                Test.TestTrue(TEXT("Every requested group landmark projects inside the common camera frame"),InView && G.bResident);
                const float Now=Planet->GetWorld()->GetTimeSeconds();
                const bool Drew=G.Surfaces.ContainsByPredicate([Now](const UProceduralMeshComponent* Part)
                { const float Last=Part->GetLastRenderTimeOnScreen(); return Last>0.f && Now-Last<1.f; });
                Test.TestTrue(TEXT("Every group submitted a surface on screen in the common view"),Drew);
            }
        }
        PeakResident=FMath::Max(PeakResident,Resident);
        if (Frame>=0) Frames.Add({Pass,Limit,Frame,Resident,Pending,0,Triangles,Bytes,int64(FPlatformMemory::GetStats().UsedPhysical),RockCount,Common,0.});
        if (++Frame<FramesPerPass) return false;
        Test.TestEqual(TEXT("All requested regions were resident together in the common view"),PeakResident,Counts[Pass]);
        Test.TestEqual(TEXT("Returned to zero resident and pending regions"),Resident+Pending,0);
        for (int32 I=0; I<Counts[Pass]; ++I)
        {
            Test.TestEqual(TEXT("Two native group installations on repeat approaches"),Groups[I].Loads,2);
            Test.TestEqual(TEXT("Two native group unloads on departures"),Groups[I].Unloads,2);
        }
        ++Pass;
        Frame=-48;
        return false;
    }

private:
    FAutomationTestBase& Test;
    FString Dir;
    ASurveyPlanet* Planet;
    ASurveyStar* Star;
    ACameraActor* Camera;
    APlayerController* PC;
    AActor* Previous;
    FGroup Groups[3];
    TFuture<FPayload> Loads[3];
    TArray<TStrongObjectPtr<UMaterialInterface>> Materials;
    TArray<TStrongObjectPtr<UStaticMesh>> Models;
    int32 Pass=0,Frame=-48,PeakResident=0,Next=0;
    bool bFailed=false;
    uint64 LastFrame=MAX_uint64;
    TArray<FFrame> Frames;
    FString Events=TEXT("Pass,Limit,Frame,Group,Event,Milliseconds\n");

    void Event(int32 I,const TCHAR* What,double Ms)
    {
        Events+=FString::Printf(TEXT("%d,%d,%d,%d,%s,%.4f\n"),Pass,Counts[Pass],Frame,I,What,Ms);
    }
    bool Advance(int32 I)
    {
        auto& G=Groups[I];
        if (G.bRetiring) { RetireOne(I); return true; }
        if (!G.Payload) return false;
        const double Start=FPlatformTime::Seconds();
        auto& P=*G.Payload;
        if (G.NextShard<P.Sections.Num())
        {
            const int32 MaterialSlot=P.MaterialSlots[G.NextShard];
            auto& Part=P.Sections[G.NextShard++];
            auto* Mesh=NewObject<UProceduralMeshComponent>(Planet);
            Mesh->SetupAttachment(Planet->GetRootComponent());
            Mesh->SetRelativeLocation(G.Origin);
            Mesh->SetCollisionProfileName(TEXT("BlockAll"));
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->bUseComplexAsSimpleCollision=true;
            Mesh->bUseAsyncCooking=true;
            Mesh->SetMaterial(0,Materials[MaterialSlot].Get());
            Mesh->RegisterComponent();
            Mesh->SetProcMeshSection(0,Part);
            G.Surfaces.Add(Mesh);
            Part.Reset();
            Event(I,TEXT("submit_mesh"),1000.*(FPlatformTime::Seconds()-Start));
            return true;
        }
        while (G.NextLayer<P.Rocks.Num() && G.NextRock>=P.Rocks[G.NextLayer].Num())
        {
            ++G.NextLayer;
            G.NextRock=0;
        }
        if (G.NextLayer<P.Rocks.Num())
        {
            const auto& Transforms=P.Rocks[G.NextLayer];
            auto* Bed=NewObject<UHierarchicalInstancedStaticMeshComponent>(Planet);
            Bed->SetupAttachment(Planet->GetRootComponent());
            Bed->SetRelativeLocation(G.Origin);
            Bed->SetStaticMesh(Models[G.NextLayer].Get());
            Bed->SetCollisionProfileName(TEXT("BlockAll"));
            Bed->SetCollisionResponseToAllChannels(ECR_Ignore);
            Bed->SetCanEverAffectNavigation(false);
            Bed->SetCullDistances(0,150000);
            Bed->SetVisibility(false);
            Bed->bAutoRebuildTreeOnInstanceChanges=false;
            Bed->RegisterComponent();
            const int32 Length=FMath::Min(RocksPerBed,Transforms.Num()-G.NextRock);
            TArray<FTransform> Batch(Transforms.GetData()+G.NextRock,Length);
            Bed->AddInstances(Batch,false,false,false);
            Bed->BuildTreeIfOutdated(true,true);
            G.Beds.Add(Bed);
            G.NextRock+=Length;
            Event(I,TEXT("submit_rocks"),1000.*(FPlatformTime::Seconds()-Start));
            return true;
        }
        for (auto* Part:G.Surfaces)
        {
            if (!Part->GetProcMeshSection(0)->bEnableCollision) continue;
            const auto* Body=Part->GetBodySetup();
            if (Body->bFailedToCreatePhysicsMeshes) { Test.AddError(TEXT("A streamed Chaos cook failed")); bFailed=true; return false; }
            if (!Body->bCreatedPhysicsMeshes || Body->TriMeshGeometries.IsEmpty()) return false;
        }
        for (auto* Bed:G.Beds) if (Bed->IsAsyncBuilding()) return false;
        // Complex collision is already cooked. Reveal exactly these mesh sections,
        // enable their shapes, and remove the underlying native cell within this tick.
        for (auto* Part:G.Surfaces)
        {
            if (Part->GetProcMeshSection(0)->bEnableCollision)
                Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Part->SetMeshSectionVisible(0,true);
        }
        for (auto* Bed:G.Beds)
        {
            Bed->SetCollisionResponseToAllChannels(ECR_Block);
            Bed->SetVisibility(true);
        }
        UseNativeGround(G,false);
        G.Payload.Reset();
        G.bResident=true;
        ++G.Loads;
        // A component trace on the actual summit verifies that its matching streamed
        // Chaos surface can be used as soon as the native cell is removed.
        const FVector Up=G.Landmark.GetSafeNormal();
        FHitResult Hit;
        const bool bContact=G.Surfaces.ContainsByPredicate([&](UProceduralMeshComponent* Part)
            {return Part->GetProcMeshSection(0)->bEnableCollision && Part->LineTraceComponent(Hit,G.Landmark+Up*2000.,G.Landmark-Up*2000.,FCollisionQueryParams::DefaultQueryParam);});
        Test.TestTrue(TEXT("Streamed summit collider is ready when the native tile is cut"),bContact);
        UE_LOG(LogTemp,Display,TEXT("Volcanic stream group %d ready in pass %d frame %d"),I,Pass+1,Frame);
        Event(I,TEXT("install"),1000.*(FPlatformTime::Seconds()-Start));
        Event(I,TEXT("request_to_ready"),1000.*(FPlatformTime::Seconds()-G.RequestTime));
        return true;
    }
    void BeginUnload(int32 I)
    {
        auto& G=Groups[I];
        const double Start=FPlatformTime::Seconds();
        UseNativeGround(G,true);
        const FVector Up=G.Center.GetSafeNormal();
        FHitResult NativeHit;
        const bool NativeRestored=G.Ground->LineTraceComponent(NativeHit,G.Center+Up*2000.,G.Center-Up*2000.,FCollisionQueryParams::DefaultQueryParam);
        Test.TestTrue(TEXT("Restored parent tile is collidable on stream departure"),NativeRestored);
        for (auto* Part:G.Surfaces)
        {
            Part->SetMeshSectionVisible(0,false);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        for (auto* Bed:G.Beds)
        {
            Bed->SetVisibility(false);
            Bed->SetCollisionResponseToAllChannels(ECR_Ignore);
        }
        G.bResident=false;
        G.bRetiring=true;
        G.NextShard=G.NextLayer=G.NextRock=0;
        G.RequestTime=FPlatformTime::Seconds();
        Event(I,TEXT("detach"),1000.*(G.RequestTime-Start));
    }
    void RetireOne(int32 I)
    {
        const double Start=FPlatformTime::Seconds();
        auto& G=Groups[I];
        if (!G.Beds.IsEmpty())
        {
            auto* Bed=G.Beds.Pop(EAllowShrinking::No);
            Bed->ClearInstances();
            Bed->DestroyComponent();
        }
        else if (!G.Surfaces.IsEmpty())
        {
            auto* Part=G.Surfaces.Pop(EAllowShrinking::No);
            Part->DestroyComponent();
            Part->GetProcMeshSection(0)->Reset();
            Part->GetBodySetup()->ClearPhysicsMeshes();
        }
        else
        {
            G.bRetiring=false;
            ++G.Unloads;
            Event(I,TEXT("unload"),1000.*(FPlatformTime::Seconds()-G.RequestTime));
            return;
        }
        Event(I,TEXT("release_batch"),1000.*(FPlatformTime::Seconds()-Start));
    }
    bool Finish()
    {
        FString Csv=TEXT("Pass,Limit,Frame,Resident,Pending,DrawCalls,Triangles,GeometryBytes,ProcessResidentBytes,Rocks,Common,Milliseconds\n");
        for (auto& F : Frames)
            Csv+=FString::Printf(TEXT("%d,%d,%d,%d,%d,%d,%lld,%lld,%lld,%d,%d,%.5f\n"),F.Pass,F.Limit,F.Frame,F.Resident,F.Pending,F.Calls,F.Triangles,F.GeometryBytes,F.ProcessBytes,F.Rocks,F.Common,F.Ms);
        Test.TestEqual(TEXT("Every A/B return-flight frame recorded"),Frames.Num(),FramesPerPass*int32(UE_ARRAY_COUNT(Counts)));
        Test.TestTrue(TEXT("Write all flight frames"),FFileHelper::SaveStringToFile(Csv,*FPaths::Combine(Dir,TEXT("frames.csv"))));
        Test.TestTrue(TEXT("Write regional load and unload events"),FFileHelper::SaveStringToFile(Events,*FPaths::Combine(Dir,TEXT("events.csv"))));
        for (int32 I=0; I<3; ++I)
        {
            if (Loads[I].IsValid()) Loads[I].Wait();
            if (Groups[I].bResident) BeginUnload(I);
            while (Groups[I].bRetiring) RetireOne(I);
            IFileManager::Get().Delete(*Groups[I].File);
        }
        PC->SetViewTarget(Previous);
        Camera->Destroy(); Star->Destroy(); Planet->Destroy();
        Test.AddInfo(TEXT("Multi-group streaming evidence: ")+Dir);
        return true;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVolcanicStreamingTest,"TerrainLab.Meridian.StreamingFlight",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FVolcanicStreamingTest::RunTest(const FString&)
{
    UGameViewportClient* Viewport=GEngine->GameViewport;
    auto* World=Viewport ? Viewport->GetWorld() : nullptr;
    if (!World || World->GetOutermost()->GetName()!=TEXT("/Engine/Maps/Entry") ||
        !World->GetAuthGameMode() || World->GetAuthGameMode()->GetClass()!=AGameModeBase::StaticClass())
        { AddError(TEXT("Run on /Engine/Maps/Entry?game=/Script/Engine.GameModeBase in a rendered -game viewport"));return false; }
    if (!Viewport->Viewport || Viewport->Viewport->GetSizeXY()!=FIntPoint(1280,720))
        { AddError(TEXT("Streaming geometric screen-error bound requires the tested 1280 by 720 viewport")); return false; }
    auto* PC=World->GetFirstPlayerController();
    auto* Planet=World->SpawnActor<ASurveyPlanet>();
    auto* Star=World->SpawnActor<ASurveyStar>(ASurveyStar::InitialPosition(),FRotator::ZeroRotator);
    auto* Camera=World->SpawnActor<ACameraActor>();
    if (!PC || !Planet || !Star || !Camera) { AddError(TEXT("Missing streaming test scene actors"));return false; }
    const FString Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("VolcanicStreaming")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
    auto Experiment=MakeShared<VolcanicStreaming::FExperiment>(*this,Dir,*Planet,*Star,*Camera,*PC);
    if (!TestTrue(TEXT("Bake three distinct, native-cell-aligned group payloads from the final field mesh"),Experiment->Setup())) return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(Experiment);
    return true;
}
#endif
