#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyCoordinates.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyCoordinatesTest, "StarProject.System.CoordinateFrames",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveyCoordinatesTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("Legacy Survey-01 saves identify Meridian"),
        ResolveLegacySurveyBody(TEXTVIEW("Survey-01")) == ESurveyBodyId::Meridian);
    TestTrue(TEXT("Unrecognized save IDs are not mapped to Meridian"),
        ResolveLegacySurveyBody(TEXTVIEW("Survey-02")) == ESurveyBodyId::Unknown);

    FSurveyBodyFrame Frame;
    Frame.OriginCm = FVector3d(1.e12, -2.e12, 3.e12);
    Frame.LocalToSystemRotation = FQuat4d(FVector3d::ZAxisVector, UE_DOUBLE_PI / 2.);
    Frame.OriginVelocityCmPerSecond = FVector3d(100., 200., 300.);
    Frame.AngularVelocityRadPerSecond = FVector3d(0., 0., 0.001);

    const FSurveyFlightState Local = {FVector3d(1000., 0., 50.), FVector3d(7., 0., 0.)};
    const FSurveyFlightState System = Frame.ToSystem(Local);
    TestTrue(TEXT("Local position rotates and translates at system distance"),
        System.PositionCm.Equals(Frame.OriginCm + FVector3d(0., 1000., 50.), 0.01));
    TestTrue(TEXT("Velocity includes body translation and rotation"),
        System.VelocityCmPerSecond.Equals(FVector3d(99., 207., 300.), 1.e-8));

    const FSurveyFlightState Recovered = Frame.ToLocal(System);
    TestTrue(TEXT("Position round-trips within one centimetre"),
        Recovered.PositionCm.Equals(Local.PositionCm, 1.));
    TestTrue(TEXT("Velocity round-trips in the moving frame"),
        Recovered.VelocityCmPerSecond.Equals(Local.VelocityCmPerSecond, 1.e-8));

    const FSurveyFlightState Surface = Frame.ToSystem({Local.PositionCm, FVector3d::ZeroVector});
    TestTrue(TEXT("A stationary point on the surface moves with its body"),
        Surface.VelocityCmPerSecond.Equals(FVector3d(99., 200., 300.), 1.e-8));
    return true;
}
#endif
