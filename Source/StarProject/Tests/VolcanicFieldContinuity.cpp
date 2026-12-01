#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/VolcanicFieldScene.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "ProceduralMeshComponent.h"
#include "Tests/AutomationCommon.h"

namespace VolcanicContinuity
{
using FFieldScene = AVolcanicFieldScene;

struct FProbe
{
    FVector Reference;
    double Radius[2] = {};
    double NearNormalDotUp = 0.;
};

bool Measure(FFieldScene& Field, TArray<FProbe>& Probes, int32 Level, FAutomationTestBase& Test)
{
    const bool bNear = Level == 1;
    Field.UpdateFieldDetail(FFieldScene::SitePosition(27400., 15350., bNear ? 10. : 16000.));
    if (!Test.TestEqual(TEXT("Active detail at reference station"),Field.IsNearDetail(),bNear)) return false;
    auto* Section = Field.SurfaceMesh();
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(FieldContinuity),true);
    for (FProbe& P : Probes)
    {
        const FVector Ray = P.Reference.GetSafeNormal() * 180000.;
        FHitResult Hit;
        if (!Section->LineTraceComponent(Hit,P.Reference + Ray,P.Reference - Ray,Params))
        {
            Test.AddError(FString::Printf(TEXT("No contact on LOD %d at %s"), Level,*P.Reference.ToString()));
            return false;
        }
        P.Radius[Level] = Hit.ImpactPoint.Size();
        if (bNear)
            P.NearNormalDotUp = FMath::Abs(Hit.ImpactNormal.Dot(P.Reference.GetSafeNormal()));
    }
    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVolcanicFieldContinuity, "StarProject.Prototype.TerrainGroups.FieldContinuity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FVolcanicFieldContinuity::RunTest(const FString&)
{
    using namespace VolcanicContinuity;
    FTestWorldWrapper Scene;
    if (!TestTrue(TEXT("Create geometry validation world"),Scene.CreateTestWorld(EWorldType::Game))) return false;
    UWorld* World = Scene.GetTestWorld();
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!Scene.BeginPlayInTestWorld()) return false;
    auto* Field = World->SpawnActor<FFieldScene>();
    if (!TestNotNull(TEXT("Construct the Meridian field"),Field)) return false;

    TArray<FProbe> Probes;
    // Follow radial transects of the mesa, plateau and small butte at non-grid-aligned positions.
    const FVector2D Centers[] = {{27400.,15350.},{22500.,15350.},{27750.,12900.}};
    const double Radii[] = {2420.,2860.,460.};
    for (int32 Form = 0; Form < 3; ++Form)
    {
        for (int32 I = 0; I < 120; ++I)
        {
            const double Angle = UE_TWO_PI * (I + .371) / 120.;
            const FVector2D Axis(FMath::Cos(Angle),FMath::Sin(Angle));
            for (int32 R = 1; R <= 128; ++R)
            {
                const FVector2D M = Centers[Form] + Axis * ((R-.211)*Radii[Form]/128.);
                Probes.Add({FFieldScene::SitePosition(M.X,M.Y,0.)});
            }
        }
    }
    const FVector2D Start = FFieldScene::WalkStartEN(), End = FFieldScene::WalkEndEN();
    for (int32 I=0; I<=1000; ++I)
    {
        const FVector2D M = FMath::Lerp(Start,End,I/1000.);
        Probes.Add({FFieldScene::SitePosition(M.X,M.Y,0.)});
    }
    if (!Measure(*Field,Probes,0,*this) || !Measure(*Field,Probes,1,*this)) return false;
    double MaxJumpCm = 0., SumSq = 0., MaxSurfaceErrorCm = 0., WalkMaxCm = 0., MaxNormalCm = 0.;
    TArray<double> VerticalCm;
    VerticalCm.Reserve(Probes.Num());
    for (const FProbe& P : Probes)
    {
        MaxJumpCm = FMath::Max(MaxJumpCm,FMath::Abs(P.Radius[1]-P.Radius[0]));
        const double Error = FMath::Abs(P.Radius[1]-P.Reference.Size());
        SumSq += Error*Error;
        MaxSurfaceErrorCm = FMath::Max(MaxSurfaceErrorCm,Error);
        VerticalCm.Add(Error);
        MaxNormalCm = FMath::Max(MaxNormalCm,Error * P.NearNormalDotUp);
        if (VerticalCm.Num() > Probes.Num() - 1001)
            WalkMaxCm = FMath::Max(WalkMaxCm,Error);
    }
    VerticalCm.Sort();
    const double Rms = FMath::Sqrt(SumSq/Probes.Num());
    auto TriangleCount = [](UProceduralMeshComponent& Mesh)
    {
        int32 Total = 0;
        for (int32 S = 0; S < Mesh.GetNumSections(); ++S)
        {
            const FProcMeshSection* Section = Mesh.GetProcMeshSection(S);
            if (Section && Section->bEnableCollision) Total += Section->ProcIndexBuffer.Num()/3;
        }
        return Total;
    };
    const int32 FarTriangles = TriangleCount(*Field->MeshForDetail(false));
    const int32 NearTriangles = TriangleCount(*Field->MeshForDetail(true));
    AddInfo(FString::Printf(TEXT("%d radial samples; far %d and near %d triangles; maximum LOD jump %.5f cm; authored-height RMS %.3f cm, max %.3f cm"),
        Probes.Num(),FarTriangles,NearTriangles,MaxJumpCm,Rms,MaxSurfaceErrorCm));
    AddInfo(FString::Printf(TEXT("Authored-height p95 %.3f cm, p99 %.3f cm; maximum face-normal distance to authored sample %.3f cm; maximum walking transect radial error %.3f cm"),
        VerticalCm[FMath::FloorToInt(.95*(VerticalCm.Num()-1))],VerticalCm[FMath::FloorToInt(.99*(VerticalCm.Num()-1))],MaxNormalCm,WalkMaxCm));
    return TestTrue(TEXT("Both LODs preserve the volcanic surface within 1 cm"),MaxJumpCm <= 1.)
        && TestTrue(TEXT("Near and far carry different native plain triangulations"),NearTriangles>FarTriangles)
        && TestTrue(TEXT("Sampled field follows authored relief to 5 cm RMS"),Rms<5.);
}
#endif
