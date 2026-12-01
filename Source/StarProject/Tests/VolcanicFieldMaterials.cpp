#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/VolcanicFieldScene.h"
#include "VolcanicFieldMaterialHit.h"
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
        const auto* Stock = Mesh->GetProcMeshSection(1);
        const auto* Mixed = Mesh->GetProcMeshSection(2);
        auto* Authored = Mesh->GetMaterial(0);
        auto* Regolith = Mesh->GetMaterial(1);
        auto* Apron = Mesh->GetMaterial(2);
        if (!TestTrue(TEXT("All three disjoint surfaces are present"),Volcanic && Stock && Mixed && Authored && Regolith && Apron)) return false;
        TestEqual(TEXT("Fully volcanic triangles use Claude's original Meridian instance"),Authored->GetPathName(),
            FString(TEXT("/Game/Survey/Volcanic/MI_VolcanicSurface_Meridian.MI_VolcanicSurface_Meridian")));
        TestEqual(TEXT("Mixed triangles use the single blended apron"),Apron->GetName(),FString(TEXT("MI_VolcanicApron_Meridian")));
        TestEqual(TEXT("Stock planet material at zero coverage"),Regolith->GetPathName(),FString(TEXT("/Game/Survey/M_Regolith.M_Regolith")));
        TestTrue(TEXT("All surface materials render opaque"),Authored->GetBlendMode()==BLEND_Opaque &&
            Regolith->GetBlendMode()==BLEND_Opaque && Apron->GetBlendMode()==BLEND_Opaque);
        TestTrue(TEXT("Each disjoint visible section participates in collision"),Volcanic->bEnableCollision &&
            Stock->bEnableCollision && Mixed->bEnableCollision && Mesh->GetNumSections()==3);
        TestTrue(TEXT("Untouched native geometry uses stock vertex-color layout"),!Stock->ProcVertexBuffer.IsEmpty() &&
            !Stock->ProcVertexBuffer.ContainsByPredicate([](const FProcMeshVertex& V)
            { return V.UV0!=FVector2D::ZeroVector || V.UV1!=FVector2D::ZeroVector || V.Color.R==0; }));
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
            UTexture* ApronTexture=nullptr;
            TestTrue(TEXT("The blended apron retains the same texture"),
                Apron->GetTextureParameterValue(FName(Pair[0]),ApronTexture) && ApronTexture==Bound);
        }
        int32 Cliff=0, Talus=0, Dust=0, Fade=0;
        for (const FProcMeshVertex& V : Volcanic->ProcVertexBuffer)
        {
            if (V.Color.A!=255) { AddError(TEXT("Partially covered vertex on the pure volcanic material")); return false; }
            const FVector Up=(Mesh->GetRelativeLocation()+V.Position).GetSafeNormal();
            const double CosSlope=Up.Dot(V.Normal);
            Cliff += CosSlope < .57 && V.Color.R > 180;
            Talus += CosSlope > .81 && CosSlope < .87 && V.Color.R > 90;
            Dust += CosSlope > .97 && V.Color.G > 170;
        }
        for (const auto& V : Mixed->ProcVertexBuffer)
            Fade += V.Color.A>0 && V.Color.A<255;
        for (int32 I=0; I<Mixed->ProcIndexBuffer.Num(); I+=3)
        {
            const uint32* Tri=Mixed->ProcIndexBuffer.GetData()+I;
            const auto& V=Mixed->ProcVertexBuffer;
            const uint8 A=V[Tri[0]].Color.A, B=V[Tri[1]].Color.A, C=V[Tri[2]].Color.A;
            if (FMath::Max3(A,B,C)==0 || FMath::Min3(A,B,C)==255)
            { AddError(TEXT("Pure material triangle in the blended section")); return false; }
        }
        TestTrue(TEXT("The mesh drives rock faces, talus, dusty flats and the native transition"),Cliff>0 && Talus>0 && Dust>0 && Fade>0);
        AddInfo(FString::Printf(TEXT("%s: native %d, fading %d, dusty %d, cliff %d, talus %d vertices; %d singly drawn mixed triangles"),
            bNear ? TEXT("near") : TEXT("far"),Stock->ProcVertexBuffer.Num(),Fade,Dust,Cliff,Talus,Mixed->ProcIndexBuffer.Num()/3));

        // Diagnose the bright change of slope at the east talus toe in fixed view V5.
        // The original camera is held at 1.75 m above the apron, 720 m outside the cliff.
        if (bNear)
        {
            const FVector Eye(149963282.308,2926647.598,1534624.256);
            const FRotationMatrix Camera(FRotator(.153931,-74.779508,89.434260));
            const double FocalPixels = 960. / FMath::Tan(FMath::DegreesToRadians(65. / 2.));
            FCollisionQueryParams Query(SCENE_QUERY_STAT(ApronMaterial),true);
            Query.bReturnFaceIndex = true;
            for (int32 Y : {760,812,824,832,840,850,870,920,1030})
            {
                const FVector Ray = Camera.GetUnitAxis(EAxis::X) + Camera.GetUnitAxis(EAxis::Z)*((540.-Y)/FocalPixels);
                FHitResult Hit;
                if (!Mesh->LineTraceComponent(Hit,Eye,Eye + Ray*5000000.,Query) || Hit.FaceIndex<0)
                { AddError(TEXT("V5 centreline material ray missed the field")); return false; }
                double Coverage, Slope;
                if (!VolcanicFieldMaterialHit::Read(*Mesh,Hit,Coverage,Slope))
                { AddError(TEXT("V5 ray missed a submitted physics face")); return false; }
                AddInfo(FString::Printf(TEXT("V5 pixel (960,%d): range %.1f m, slope %.2f deg, volcanic coverage %.4f"),Y,
                    FVector::Dist(Eye,Hit.ImpactPoint)*.01,Slope,Coverage));
            }
        }
    }
    return !HasAnyErrors();
}
#endif
