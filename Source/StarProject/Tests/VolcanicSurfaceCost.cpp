#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "VolcanicFieldViewTransforms.h"
#include "../Prototype/VolcanicFieldScene.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "RHIStats.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"

namespace VolcanicSurfaceCost
{
// Bit 1 selects the final surface materials, bit 0 selects visible rock dressing.
// Warm all four states first. Traverse the measured states in reverse on repetition.
constexpr int32 States[] = {3,2,0,1, 0,1,3,2, 2,3,1,0};
constexpr int32 WarmBlocks=4, WarmFrames=48, MeasureFrames=96;

class FMeasure : public IAutomationLatentCommand
{
public:
    FMeasure(FAutomationTestBase& InTest,AVolcanicFieldScene& InSite,ACameraActor& InCamera,
        ASurveyStar& InStar,APlayerController& InPC)
        : Test(InTest),Site(InSite),Camera(InCamera),Star(InStar),PC(InPC),Previous(InPC.GetViewTarget())
    {
    }

    bool Setup()
    {
        if (const AHUD* HUD=PC.GetHUD()) ShowHUD=HUD->bShowHUD;
        const auto View=VolcanicFieldViews::MakeViews()[1];
        Camera.GetCameraComponent()->FieldOfView=65.f;
        Camera.GetCameraComponent()->bConstrainAspectRatio=false;
        Camera.SetActorLocationAndRotation(View.Eye,FRotationMatrix::MakeFromXZ(View.Aim-View.Eye,View.Eye.GetSafeNormal()).Rotator());
        Site.SetGroupEnabled(true);
        Site.UpdateFieldDetail(View.Eye);
        Mesh=Site.MeshForDetail(true);
        if (!Test.TestTrue(TEXT("V2 uses the near mesh with three material slots"),
            Mesh && Mesh==Site.SurfaceMesh() && Mesh->GetNumSections()==3)) return false;
        for (int32 Slot=0; Slot<3; ++Slot)
        {
            const auto* Section=Mesh->GetProcMeshSection(Slot);
            UMaterialInterface* Material=Mesh->GetMaterial(Slot);
            if (!Test.TestTrue(TEXT("Every section is populated, collidable and visible"),
                Section && Material && Section->bEnableCollision && Section->bSectionVisible && Section->ProcIndexBuffer.Num()>0)) return false;
            Authored.Emplace(Material);
            Sections.Add(Section);
            Test.AddInfo(FString::Printf(TEXT("V2 slot %d: %d triangles, %s"),Slot,
                Section->ProcIndexBuffer.Num()/3,*Material->GetPathName()));
        }
        if (!Test.TestEqual(TEXT("Stock baseline uses the scene's native material"),
            Authored[1]->GetPathName(),FString(TEXT("/Game/Survey/M_Regolith.M_Regolith")))) return false;
        int32 Instances=0;
        for (auto* Comp:Site.GetComponentsByTag(UHierarchicalInstancedStaticMeshComponent::StaticClass(),TEXT("VolcanicDressing")))
        {
            auto* Bed=CastChecked<UHierarchicalInstancedStaticMeshComponent>(Comp);
            Beds.Add(Bed);
            Instances+=Bed->GetInstanceCount();
        }
        if (!Test.TestTrue(TEXT("Shared scene has the existing rock instances"),Instances>0)) return false;
        Test.AddInfo(FString::Printf(TEXT("V2 eye %s aim %s, 500 m, 65 degrees. %d instances in %d unchanged rock layers. GPU and primitive counters cover the complete viewport and can lag the game frame."),
            *View.Eye.ToString(),*View.Aim.ToString(),Instances,Beds.Num()));
        if (AHUD* HUD=PC.GetHUD()) HUD->bShowHUD=false;
        PC.SetViewTarget(&Camera);
        return true;
    }

    bool Update() override
    {
        if (LastFrame==GFrameCounter) return false;
        LastFrame=GFrameCounter;
        if (!Frame)
        {
            const int32 State=States[Block];
            for (int32 Slot=0; Slot<3; ++Slot)
                Mesh->SetMaterial(Slot,Authored[(State&2) ? Slot : 1].Get());
            for (auto* Bed:Beds) Bed->SetVisibility((State&1)!=0);
            if (Block>=WarmBlocks)
                UE_LOG(LogTemp,Display,TEXT("V2 surface cost block %d starts; surface=%s, rocks=%d"),Block-WarmBlocks,
                    (State&2) ? TEXT("final") : TEXT("stock"),State&1);
        }
        ++Frame;
        if (Frame<=WarmFrames) return false;
        if (Block>=WarmBlocks)
        {
            const uint32 GPUCycles=RHIGetGPUFrameCycles(0);
            GPUSamples+=GPUCycles!=0;
            const int32 Draws=GNumDrawCallsRHI[0], Primitives=GNumPrimitivesDrawnRHI[0];
            ValidCounters+=(Draws>0 && Primitives>0);
            Csv+=FString::Printf(TEXT("%d,%d,%s,%d,%llu,%.5f,%d,%d,%.5f\n"),Block-WarmBlocks,
                Frame-WarmFrames-1,(States[Block]&2) ? TEXT("final") : TEXT("stock"),States[Block]&1,LastFrame,
                FApp::GetDeltaTime()*1000.,Draws,Primitives,FPlatformTime::ToMilliseconds(GPUCycles));
            ++Samples;
            if (Frame<WarmFrames+MeasureFrames) return false;
        }
        Test.TestTrue(TEXT("Same near mesh and visible geometry throughout comparison"),Site.SurfaceMesh()==Mesh && Mesh->IsVisible());
        for (int32 Slot=0; Slot<3; ++Slot)
            Test.TestTrue(TEXT("Material switches preserve section storage and collision"),
                Mesh->GetProcMeshSection(Slot)==Sections[Slot] && Sections[Slot]->bEnableCollision && Mesh->IsMeshSectionVisible(Slot));
        Frame=0;
        if (++Block<UE_ARRAY_COUNT(States)) return false;
        Test.TestEqual(TEXT("Balanced two passes of 96 samples in all four conditions"),Samples,8*MeasureFrames);
        Test.TestEqual(TEXT("RHI counts draws and primitives on every measured frame"),ValidCounters,Samples);
        Test.AddInfo(FString::Printf(TEXT("%d/%d nonzero whole-GPU timing samples; a zero value means timing unavailable."),GPUSamples,Samples));
        const FString Filename=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("VolcanicSurfaceCost")/
            (FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".csv")));
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename),true);
        Test.TestTrue(TEXT("Write full V2 material and dressing comparison"),FFileHelper::SaveStringToFile(Csv,*Filename));
        Test.AddInfo(TEXT("V2 surface cost evidence: ")+Filename);
        Cleanup();
        return true;
    }

    void Cleanup()
    {
        PC.SetViewTarget(Previous);
        if (AHUD* HUD=PC.GetHUD()) HUD->bShowHUD=ShowHUD;
        Site.Destroy(); Star.Destroy(); Camera.Destroy();
    }
private:
    FAutomationTestBase& Test;
    AVolcanicFieldScene& Site;
    ACameraActor& Camera;
    ASurveyStar& Star;
    APlayerController& PC;
    AActor* Previous;
    UProceduralMeshComponent* Mesh=nullptr;
    TArray<TStrongObjectPtr<UMaterialInterface>> Authored;
    TArray<const FProcMeshSection*> Sections;
    TArray<UHierarchicalInstancedStaticMeshComponent*> Beds;
    uint64 LastFrame=MAX_uint64;
    int32 Frame=0,Block=0,Samples=0,ValidCounters=0,GPUSamples=0;
    bool ShowHUD=true;
    FString Csv=TEXT("Block,Sample,Material,Rocks,Frame,Milliseconds,DrawCalls,Primitives,GpuMilliseconds\n");
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVolcanicV2SurfaceCost,"TerrainLab.Meridian.V2SurfaceCost",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FVolcanicV2SurfaceCost::RunTest(const FString&)
{
    UGameViewportClient* Viewport=GEngine->GameViewport;
    UWorld* World=Viewport ? Viewport->GetWorld() : nullptr;
    if (!World || !Viewport->Viewport || Viewport->Viewport->GetSizeXY()!=FIntPoint(1280,720) ||
        World->GetOutermost()->GetName()!=TEXT("/Engine/Maps/Entry") ||
        !World->GetAuthGameMode() || World->GetAuthGameMode()->GetClass()!=AGameModeBase::StaticClass())
        { AddError(TEXT("Use the FixedViews Entry scene and a rendered 1280 x 720 game viewport")); return false; }
    auto* PC=World->GetFirstPlayerController();
    if (!TestNotNull(TEXT("V2 player controller"),PC)) return false;
    auto* Site=World->SpawnActor<AVolcanicFieldScene>();
    auto* Star=World->SpawnActor<ASurveyStar>(ASurveyStar::InitialPosition(),FRotator::ZeroRotator);
    auto* Camera=World->SpawnActor<ACameraActor>();
    if (!Site || !Star || !Camera) { AddError(TEXT("Could not spawn the standalone V2 test scene"));return false; }
    auto Measure=MakeShared<VolcanicSurfaceCost::FMeasure>(*this,*Site,*Camera,*Star,*PC);
    if (!Measure->Setup()) { Measure->Cleanup(); return false; }
    FAutomationTestFramework::Get().EnqueueLatentCommand(Measure);
    return true;
}
#endif
