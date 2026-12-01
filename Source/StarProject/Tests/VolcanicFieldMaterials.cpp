#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/VolcanicFieldScene.h"
#include "Engine/Texture.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVolcanicFieldMaterials, "StarProject.Prototype.TerrainGroups.FieldMaterials",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FVolcanicFieldMaterials::RunTest(const FString&)
{
    FTestWorldWrapper Scene;
    if (!Scene.CreateTestWorld(EWorldType::Game)) return false;
    UWorld* World = Scene.GetTestWorld();
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!Scene.BeginPlayInTestWorld()) return false;
    auto* Field = World->SpawnActor<AVolcanicFieldScene>();
    if (!TestNotNull(TEXT("Spawn the full-scale Meridian field"),Field)) return false;

    for (bool bNear : {false,true})
    {
        auto* Mesh = Field->MeshForDetail(bNear);
        const auto* Volcanic = Mesh->GetProcMeshSection(0);
        const auto* Native = Mesh->GetProcMeshSection(1);
        auto* Authored = Mesh->GetMaterial(0);
        auto* Regolith = Mesh->GetMaterial(1);
        if (!TestTrue(TEXT("Both surfaces and their materials exist"),Volcanic && Native && Authored && Regolith)) return false;
        TestEqual(TEXT("Meridian material instance"),Authored->GetName(),FString(TEXT("MI_VolcanicField_Meridian")));
        TestEqual(TEXT("Native material uses the parent triangle albedo"),Regolith->GetName(),FString(TEXT("M_VolcanicFieldRegolith")));
        TestTrue(TEXT("Collision is cooked only on the complete base section"),Volcanic->bEnableCollision && !Native->bEnableCollision);
        const TCHAR* Params[][2] = {{TEXT("SideRock"),TEXT("BasaltSide")},{TEXT("TopRock"),TEXT("BasaltTop")},
            {TEXT("Talus"),TEXT("Rubble")},{TEXT("Cover"),TEXT("Dust")}};
        for (const auto& Pair : Params)
        {
            UTexture* Bound = nullptr;
            if (!Authored->GetTextureParameterValue(FName(Pair[0]),Bound) || !Bound)
            {
                AddError(FString::Printf(TEXT("Missing texture parameter %s"),Pair[0]));
                return false;
            }
            TestEqual(Pair[0],Bound->GetName(),FString(TEXT("T_Volcanic"))+Pair[1]);
        }
        int32 Bare = 0, Fade = 0, Cliff = 0, Talus = 0, Dust = 0;
        for (const FProcMeshVertex& V : Volcanic->ProcVertexBuffer)
        {
            if (!V.Color.A) ++Bare;
            else if (V.Color.A < 255) ++Fade;
            else
            {
                const FVector Up = (Mesh->GetRelativeLocation()+V.Position).GetSafeNormal();
                const double CosSlope = Up.Dot(V.Normal);
                Cliff += CosSlope < .57 && V.Color.R > 180;
                Talus += CosSlope > .81 && CosSlope < .87 && V.Color.R > 90;
                Dust += CosSlope > .97 && V.Color.G > 170;
            }
        }
        TestTrue(TEXT("The full-scale mesh drives rock faces, talus and flat dust"),Cliff>0 && Talus>0 && Dust>0);
        TestTrue(TEXT("The apron contains native and partially covered vertices"),Bare>0 && Fade>0);
        int32 NativeIndex = 0;
        for (int32 I=0; I<Volcanic->ProcIndexBuffer.Num(); I+=3)
        {
            const uint32* Tri = Volcanic->ProcIndexBuffer.GetData()+I;
            const auto& V = Volcanic->ProcVertexBuffer;
            if (V[Tri[0]].Color.A == 255 && V[Tri[1]].Color.A == 255 && V[Tri[2]].Color.A == 255) continue;
            for (int32 J=0; J<3; ++J,++NativeIndex)
            {
                if (!Native->ProcIndexBuffer.IsValidIndex(NativeIndex)) { AddError(TEXT("Missing native apron triangles")); return false; }
                const auto& A = V[Tri[J]];
                const auto& B = Native->ProcVertexBuffer[Native->ProcIndexBuffer[NativeIndex]];
                if (A.Position!=B.Position || A.Normal!=B.Normal || A.UV0!=B.UV0 || A.UV1!=B.UV1 || A.Color!=B.Color)
                {
                    AddError(TEXT("The two passes disagree on apron geometry, albedo or coverage")); return false;
                }
            }
        }
        TestEqual(TEXT("Native section ends on last fade triangle"),NativeIndex,Native->ProcIndexBuffer.Num());
        AddInfo(FString::Printf(TEXT("%s: native %d, fading %d, dusty %d, cliff %d, talus %d vertices; %d coincident apron triangles"),
            bNear ? TEXT("near") : TEXT("far"),Bare,Fade,Dust,Cliff,Talus,NativeIndex/3));
    }
    return !HasAnyErrors();
}
#endif
