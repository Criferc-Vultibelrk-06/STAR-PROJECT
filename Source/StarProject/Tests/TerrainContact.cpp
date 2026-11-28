#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyTerrain.h"
#include "../SurveyGeology.h"
#include "../SurveyPort.h"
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
    for (TActorIterator<ASurveyPort> Ports(World); Ports; ++Ports) Query.AddIgnoredActor(*Ports);
    double TotalRadius=0.;
    constexpr int Directions=192;
    for(int I=0;I<Directions;++I)
    {
        const double Z=1.-2.*(I+.5)/Directions, A=I*2.399963229728653;
        const double R=FMath::Sqrt(1.-Z*Z);
        const FVector N(R*FMath::Cos(A),R*FMath::Sin(A),Z);
        FHitResult Hit;
        if(!World->LineTraceSingleByChannel(Hit,N*(SurveyTerrain::MeanRadius+1000000.),
            N*(SurveyTerrain::MeanRadius-1000000.),ECC_Visibility,Query))
        {AddError(TEXT("Missing physical globe in radius survey"));return false;}
        TotalRadius+=Hit.ImpactPoint.Size();
    }
    const double MeanKm=TotalRadius/(Directions*100000.);
    AddInfo(FString::Printf(TEXT("Mean physical radius over %d equal-area directions: %.3f km"),Directions,MeanKm));
    TestTrue(TEXT("Measured planetary radius is in the requested range"),MeanKm>=1000. && MeanKm<=2500.);
    double MaxGrade=0., Relief=0.;
    for(int Bearing=0;Bearing<16;++Bearing)
    {
        const double Angle=Bearing*PI/8.;
        double Previous=0.;
        for(int D=0;D<=1200;D+=10)
        {
            const FVector N=FVector(SurveyTerrain::MeanRadius,(265.+D*FMath::Cos(Angle))*100.,D*FMath::Sin(Angle)*100.).GetSafeNormal();
            const double Height=(N.X*SurveyTerrain::GroundRadius(N)-SurveyTerrain::MeanRadius)/100.;
            if(D) MaxGrade=FMath::Max(MaxGrade,FMath::Abs(Height-Previous)/10.);
            Relief=FMath::Max(Relief,Height);
            Previous=Height;
        }
    }
    AddInfo(FString::Printf(TEXT("Valley transects: peak grade %.1f%%, relief %.1f m"),100.*MaxGrade,Relief));
    TestTrue(TEXT("Port grades into rolling terrain without an abrupt rim"),MaxGrade<.25 && Relief>8.);
    for (const FVector& Sample : Samples)
    {
        const FVector N=Sample.GetSafeNormal();
        FHitResult Hit;
        if (TestTrue(TEXT("Terrain blocks a radial trace"),
            World->LineTraceSingleByChannel(Hit,N*(SurveyTerrain::GroundRadius(N)+20000.),N*(SurveyTerrain::GroundRadius(N)-20000.),ECC_Visibility,Query)))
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
