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
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "RHIStats.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/StrongObjectPtr.h"
#include "UnrealClient.h"

namespace VolcanicStreaming
{
// Six passes reverse order after the midpoint. Each pass follows the same two return flights.
constexpr int32 Counts[] = {0, 1, 3, 3, 1, 0};
constexpr int32 TravelFrames = 144, HoldFrames = 72;
constexpr int32 Cycle = 2 * (TravelFrames + HoldFrames);
constexpr int32 FramesPerPass = 2 * Cycle;
constexpr double EnterCm = 3900000., LeaveCm = 4400000.;

struct FGroup
{
    FVector Mirror, Corners[4], Origin, Center;
    FVector2D Low, Extent;
    FLinearColor Colors[4];
    UProceduralMeshComponent* Tile = nullptr;
    UProceduralMeshComponent* Mesh = nullptr;
    FProcMeshSection Original, Cut;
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
        }
        if (!Found) continue;
        const uint32 Expected[] = {uint32(Id[0]),uint32(Id[2]),uint32(Id[1]),uint32(Id[1]),uint32(Id[2]),uint32(Id[3])};
        for (int32 I=0; I + 5 < Fine->ProcIndexBuffer.Num(); I+=3)
        {
            if (FMemory::Memcmp(Fine->ProcIndexBuffer.GetData()+I,Expected,sizeof(Expected))) continue;
            G.Tile = Tile;
            G.Original = *Fine;
            G.Cut = G.Original;
            G.Cut.ProcIndexBuffer.RemoveAt(I,6);
            return true;
        }
    }
    return false;
}

void ApplyCell(FGroup& G, bool bCut)
{
    auto Native = bCut ? G.Cut : G.Original;
    const bool bFine = G.Tile->IsMeshSectionVisible(0);
    Native.bSectionVisible = bFine;
    G.Tile->SetProcMeshSection(0,Native);
    Native.bEnableCollision = false;
    Native.bSectionVisible = !bFine;
    G.Tile->SetProcMeshSection(1,Native);
}

// Run-local binary payload. Each file is generated and consumed by this UE executable.
void Transfer(FArchive& Ar, TArray<FProcMeshSection>& Sections,TArray<TArray<FTransform>>& Rocks)
{
    int32 Count = Sections.Num();
    Ar << Count;
    if (Count < 1 || Count > 64) { Ar.SetError(); return; }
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

bool Bake(UProceduralMeshComponent& Template, const TArray<UHierarchicalInstancedStaticMeshComponent*>& SourceBeds,
    const FGroup& Original,FGroup& G)
{
    TArray<FProcMeshSection> Sections;
    for (int32 J=0; J<Template.GetNumSections(); ++J)
    {
        const auto* Source = Template.GetProcMeshSection(J);
        if (!Source) return false;
        auto& S = Sections.Add_GetRef(*Source);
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
            V.UV0 = FVector2D(Base.R,Base.G);
            V.UV1.X = Base.B;
            S.SectionLocalBox += V.Position;
        }
        if (G.Mirror.Y * G.Mirror.Z < 0.)
            for (int32 I=0; I<S.ProcIndexBuffer.Num(); I+=3) Swap(S.ProcIndexBuffer[I+1],S.ProcIndexBuffer[I+2]);
        G.Triangles += S.ProcIndexBuffer.Num()/3;
        G.BufferBytes += int64(S.ProcVertexBuffer.Num())*sizeof(FProcMeshVertex) + int64(S.ProcIndexBuffer.Num())*sizeof(uint32);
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
            Instances.Emplace(FRotationMatrix::MakeFromXZ(X,Z).ToQuat(),Reproject(T.GetLocation(),Original,G)-G.Origin,T.GetScale3D());
        }
        G.InstanceCount+=Instances.Num();
        G.BufferBytes+=int64(Instances.Num())*sizeof(FTransform);
    }
    TArray<uint8> Bytes;
    FMemoryWriter Writer(Bytes);
    Transfer(Writer,Sections,Rocks);
    G.DiskBytes = Bytes.Num();
    return !Writer.IsError() && FFileHelper::SaveArrayToFile(Bytes,*G.File);
}

struct FPayload
{
    TArray<FProcMeshSection> Sections;
    TArray<TArray<FTransform>> Rocks;
    double ReadMs=0.;
};

FPayload Read(const FString& Filename)
{
    const double Begin=FPlatformTime::Seconds();
    FPayload P;
    TArray<uint8> Bytes;
    if (FFileHelper::LoadFileToArray(Bytes,*Filename))
    {
        FMemoryReader Reader(Bytes);
        Transfer(Reader,P.Sections,P.Rocks);
        if (Reader.IsError() || !Reader.AtEnd()) P.Sections.Empty();
    }
    P.ReadMs=(FPlatformTime::Seconds()-Begin)*1000.;
    return P;
}

struct FFrame
{
    int32 Pass, Limit, Frame, Resident, Pending, Calls;
    int64 Triangles, GeometryBytes, ProcessBytes;
    int32 Rocks;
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
        auto* Template=Source->MeshForDetail(true);
        TArray<UHierarchicalInstancedStaticMeshComponent*> SourceBeds;
        for (auto* Component : Source->GetComponentsByTag(UHierarchicalInstancedStaticMeshComponent::StaticClass(),TEXT("VolcanicDressing")))
        {
            auto* Bed=CastChecked<UHierarchicalInstancedStaticMeshComponent>(Component);
            SourceBeds.Add(Bed);
            Models.Emplace(Bed->GetStaticMesh());
        }
        bool Good=Template && Template->GetNumSections() > 0 && SourceBeds.Num()>0;
        if (Good)
            for (int32 J=0; J<Template->GetNumSections(); ++J) Materials.Emplace(Template->GetMaterial(J));
        for (int32 I=0; I<3 && Good; ++I)
        {
            FGroup& G=Groups[I];
            G.Mirror=FVector(1.,I==1 ? -1. : 1., I==2 ? -1. : 1.);
            const int32 X=I==1 ? SurveyTerrain::Cells-96 : 95;
            const int32 Y=I==2 ? SurveyTerrain::Cells-95 : 94;
            G.File=FPaths::Combine(Dir,FString::Printf(TEXT("group-%d.bin"),I));
            Good=FindCell(*Planet,X,Y,G) && Bake(*Template,SourceBeds,Groups[0],G);
            if (Good)
            {
                for (int32 J=0; J<I; ++J) Good &= G.Tile!=Groups[J].Tile;
                ApplyCell(G,false);
                Test.AddInfo(FString::Printf(TEXT("Group %d cell (%d,%d), %d tris, %d rocks, %lld CPU vertex/index/transform bytes, %lld disk bytes"),I,X,Y,G.Triangles,G.InstanceCount,G.BufferBytes,G.DiskBytes));
            }
        }
        for (bool Near : {true,false}) if (auto* M=Source->MeshForDetail(Near)) M->ClearAllMeshSections();
        for (auto* Bed : SourceBeds) Bed->ClearInstances();
        Source->Destroy();
        Camera->GetCameraComponent()->FieldOfView=65.f;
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
            for (auto& G : Groups) G.Loads=G.Unloads=0;
            PeakResident=0;
        }
        const int32 Phase=FMath::Max(0,Frame)%Cycle;
        const double Out=FMath::Clamp(double(Phase)/TravelFrames,0.,1.);
        const double Back=FMath::Clamp(double(Phase-TravelFrames-HoldFrames)/TravelFrames,0.,1.);
        const double Alpha=Out-Back;
        const FVector2D From(90000.,-65000.),To(1500.,1300.);
        const FVector Eye=EyeAt(FMath::Lerp(From,To,Alpha),5500.);
        const FVector Target=EyeAt({16000.,17000.},0.);
        Camera->SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromXZ(Target-Eye,Eye.GetSafeNormal()).Rotator());
        int32 Resident=0, Pending=0, RockCount=0;
        int64 Triangles=0,Bytes=0;
        for (int32 I=0; I<Counts[Pass]; ++I)
        {
            FGroup& G=Groups[I];
            const double Distance = FVector::Distance(Eye,G.Center);
            if (Loads[I].IsValid() && Loads[I].IsReady())
            {
                auto Payload=Loads[I].Get();
                Loads[I]=TFuture<FPayload>();
                if (Payload.Sections.IsEmpty()) { Test.AddError(TEXT("Regional mesh stream read failed")); bFailed=true; break; }
                if (Distance<LeaveCm) Install(I,Payload);
            }
            if (G.Mesh && Distance>LeaveCm) Unload(I);
            if (!G.Mesh && !Loads[I].IsValid() && Distance<EnterCm)
            {
                Event(I,TEXT("request"),0.);
                Loads[I]=Async(EAsyncExecution::ThreadPool,[File=G.File] { return Read(File); });
            }
            if (G.Mesh) { ++Resident; Triangles+=G.Triangles; Bytes+=G.BufferBytes; RockCount+=G.InstanceCount; }
            Pending+=Loads[I].IsValid();
        }
        PeakResident=FMath::Max(PeakResident,Resident);
        if (Frame>=0) Frames.Add({Pass,Counts[Pass],Frame,Resident,Pending,0,Triangles,Bytes,int64(FPlatformMemory::GetStats().UsedPhysical),RockCount,0.});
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
    int32 Pass=0,Frame=-48,PeakResident=0;
    bool bFailed=false;
    uint64 LastFrame=MAX_uint64;
    TArray<FFrame> Frames;
    FString Events=TEXT("Pass,Limit,Frame,Group,Event,Milliseconds\n");

    void Event(int32 I,const TCHAR* What,double Ms)
    {
        Events+=FString::Printf(TEXT("%d,%d,%d,%d,%s,%.4f\n"),Pass,Counts[Pass],Frame,I,What,Ms);
    }
    void Install(int32 I,FPayload& Payload)
    {
        FGroup& G=Groups[I];
        const double Start=FPlatformTime::Seconds();
        G.Mesh=NewObject<UProceduralMeshComponent>(Planet);
        G.Mesh->SetMobility(EComponentMobility::Movable);
        G.Mesh->SetupAttachment(Planet->GetRootComponent());
        G.Mesh->SetRelativeLocation(G.Origin);
        G.Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        G.Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        G.Mesh->bUseComplexAsSimpleCollision=true;
        G.Mesh->bUseAsyncCooking=false;
        for (int32 J=0; J<Payload.Sections.Num(); ++J)
        {
            G.Mesh->SetMaterial(J,Materials[J].Get());
            G.Mesh->SetProcMeshSection(J,Payload.Sections[J]);
        }
        G.Mesh->RegisterComponent();
        for (int32 K=0; K<Payload.Rocks.Num(); ++K)
        {
            auto* Bed=NewObject<UHierarchicalInstancedStaticMeshComponent>(Planet);
            Bed->SetupAttachment(Planet->GetRootComponent());
            Bed->SetRelativeLocation(G.Origin);
            Bed->SetStaticMesh(Models[K].Get());
            Bed->SetCollisionProfileName(TEXT("BlockAll"));
            Bed->SetCanEverAffectNavigation(false);
            Bed->SetCullDistances(0,150000);
            Planet->AddInstanceComponent(Bed);
            Bed->RegisterComponent();
            Bed->AddInstances(Payload.Rocks[K],false,false,false);
            Bed->BuildTreeIfOutdated(false,true);
            G.Beds.Add(Bed);
        }
        ApplyCell(G,true);
        ++G.Loads;
        Event(I,TEXT("read_decode"),Payload.ReadMs);
        Event(I,TEXT("install"),(FPlatformTime::Seconds()-Start)*1000.);
    }
    void Unload(int32 I)
    {
        const double Start=FPlatformTime::Seconds();
        auto& G=Groups[I];
        ApplyCell(G,false);
        for (auto* Bed : G.Beds)
        {
            Bed->ClearInstances();
            Bed->DestroyComponent();
        }
        G.Beds.Reset();
        G.Mesh->ClearAllMeshSections();
        G.Mesh->DestroyComponent();
        G.Mesh=nullptr;
        ++G.Unloads;
        Event(I,TEXT("unload"),(FPlatformTime::Seconds()-Start)*1000.);
    }
    bool Finish()
    {
        FString Csv=TEXT("Pass,Limit,Frame,Resident,Pending,DrawCalls,Triangles,GeometryBytes,ProcessResidentBytes,Rocks,Milliseconds\n");
        for (auto& F : Frames)
            Csv+=FString::Printf(TEXT("%d,%d,%d,%d,%d,%d,%lld,%lld,%lld,%d,%.5f\n"),F.Pass,F.Limit,F.Frame,F.Resident,F.Pending,F.Calls,F.Triangles,F.GeometryBytes,F.ProcessBytes,F.Rocks,F.Ms);
        Test.TestEqual(TEXT("Every A/B return-flight frame recorded"),Frames.Num(),FramesPerPass*int32(UE_ARRAY_COUNT(Counts)));
        Test.TestTrue(TEXT("Write all flight frames"),FFileHelper::SaveStringToFile(Csv,*FPaths::Combine(Dir,TEXT("frames.csv"))));
        Test.TestTrue(TEXT("Write regional load and unload events"),FFileHelper::SaveStringToFile(Events,*FPaths::Combine(Dir,TEXT("events.csv"))));
        for (int32 I=0; I<3; ++I)
        {
            if (Loads[I].IsValid()) Loads[I].Wait();
            if (Groups[I].Mesh) Unload(I);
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
