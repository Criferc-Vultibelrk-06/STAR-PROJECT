#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyTerrain.h"
#include "../SurveyGeology.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainContactTest, "StarProject.Terrain.MeshContact",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerrainContactTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!TestNotNull(TEXT("Game world"),World)) return false;
    const FVector Samples[] = {{1,.34,.09},{.89,.42,-.17},{1,1.00002,.23},{1,.99998,.23},
        {-1,-.5,.5},{.001,.002,1},{.001,.002,-1},{-1,-.73,.114}};
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SurveyTerrainContact),true);
    for (TActorIterator<ASurveyGeology> Beds(World); Beds; ++Beds) Query.AddIgnoredActor(*Beds);
    for (const FVector& Sample : Samples)
    {
        const FVector N=Sample.GetSafeNormal();
        FHitResult Hit;
        if (TestTrue(TEXT("Terrain blocks a radial trace"),
            World->LineTraceSingleByChannel(Hit,N*40000.,N*15000.,ECC_Visibility,Query)))
        {
            TestTrue(TEXT("Mesh collision and movement agree within 2 cm"),
                FMath::Abs(Hit.ImpactPoint.Size()-SurveyTerrain::GroundRadius(N))<2.);
        }
    }
    TestTrue(TEXT("Ridge rises at least 30 m above the basin"),
        SurveyTerrain::GroundRadius(Samples[0])-SurveyTerrain::GroundRadius(Samples[1])>3000.);
    return true;
}
#endif
