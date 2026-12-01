#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyCoordinates.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyCoordinatesTest, "StarProject.System.CoordinateFrames",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveyCoordinatesTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("Legacy Survey-01 saves identify Meridian"),
        ResolveLegacySurveyBody(TEXTVIEW("Survey-01")) == ESurveyBodyId::Meridian);
    TestTrue(TEXT("Mixed-case legacy IDs match the journal comparison"),
        ResolveLegacySurveyBody(TEXTVIEW("sUrVeY-01")) == ESurveyBodyId::Meridian);
    TestTrue(TEXT("Unrecognized save IDs are not mapped to Meridian"),
        ResolveLegacySurveyBody(TEXTVIEW("Survey-02")) == ESurveyBodyId::Unknown);
    TestTrue(TEXT("An empty ID is unknown"),
        ResolveLegacySurveyBody(FStringView()) == ESurveyBodyId::Unknown);

    FSurveyBodyFrame Frame;
    Frame.OriginCm = FVector3d(100., -20., 30.);
    Frame.LocalToSystemRotation = FQuat4d(FVector3d::ZAxisVector, UE_DOUBLE_PI / 2.);
    Frame.OriginVelocityCmPerSecond = FVector3d(100., 200., 300.);
    Frame.AngularVelocityRadPerSecond = FVector3d(0.002, 0., 0.001);

    const FSurveyFlightState Local = {FVector3d(1000., 0., 50.), FVector3d(7., -3., 2.)};
    // A quarter turn puts the offset at (0, 1000, 50) and the spin velocity at (-1, -0.1, 2).
    const FSurveyFlightState ExpectedSystem = {FVector3d(100., 980., 80.), FVector3d(102., 206.9, 304.)};
    const FSurveyFlightState System = Frame.ToSystem(Local);
    TestEqual(TEXT("Local position rotates and translates"), System.PositionCm, ExpectedSystem.PositionCm, 1.e-9f);
    TestEqual(TEXT("Velocity includes translation, spin and local motion"),
        System.VelocityCmPerSecond, ExpectedSystem.VelocityCmPerSecond, 1.e-9f);
    const FSurveyFlightState FromSystem = Frame.ToLocal(ExpectedSystem);
    TestEqual(TEXT("System position resolves in body axes"), FromSystem.PositionCm, Local.PositionCm, 1.e-9f);
    TestEqual(TEXT("Body-relative velocity excludes translation and spin"),
        FromSystem.VelocityCmPerSecond, Local.VelocityCmPerSecond, 1.e-9f);

    const FSurveyFlightState Surface = Frame.ToSystem({Local.PositionCm, FVector3d::ZeroVector});
    TestEqual(TEXT("A fixed point moves with its body"), Surface.VelocityCmPerSecond,
        FVector3d(99., 199.9, 302.), 1.e-9f);

    FSurveyBodyFrame DistantFrame;
    DistantFrame.OriginCm = FVector3d(1.e13, -2.e13, 3.e13);
    DistantFrame.LocalToSystemRotation = FQuat4d(FVector3d(1., -2., 3.).GetSafeNormal(), 0.73);
    DistantFrame.OriginVelocityCmPerSecond = FVector3d(1.73e6, -2.11e6, 0.62e6);
    DistantFrame.AngularVelocityRadPerSecond = FVector3d(0., -0.00008, 0.00003);
    const FSurveyFlightState NearSurface = {
        FVector3d(1.5e8 + 0.12345, -421.98765, 68.31415), FVector3d(37.12345, -523.88391, 0.00721)};
    const FSurveyFlightState Recovered = DistantFrame.ToLocal(DistantFrame.ToSystem(NearSurface));
    // At 3e13 cm, adjacent doubles are ~0.004 cm apart. Spin couples that rounding into velocity.
    TestEqual(TEXT("Fractional surface position survives a system round trip"),
        Recovered.PositionCm, NearSurface.PositionCm, 0.005f);
    TestEqual(TEXT("Fractional local velocity survives a system round trip"),
        Recovered.VelocityCmPerSecond, NearSurface.VelocityCmPerSecond, 1.e-6f);
    return true;
}
#endif
