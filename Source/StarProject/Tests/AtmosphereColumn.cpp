#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyAtmosphereModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyAtmosphereColumnTest, "StarProject.Atmosphere.HydrostaticColumn",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveyAtmosphereColumnTest::RunTest(const FString& Parameters)
{
    using namespace SurveyAtmosphere;
    for (int32 Index = 0; Index < PlanetCount; ++Index)
    {
        const FPlanet& Body = GetPlanet(Index);
        const double Radius = Body.RadiusKm * 1000.;
        const FSample Equator = Sample(Body, 0.);
        const FSample Mid = Sample(Body, 0., 0.6);
        const FSample South = Sample(Body, 0., -0.6);
        const FSample Pole = Sample(Body, 0., UE_DOUBLE_PI / 2.);
        TestTrue(TEXT("Mole fractions sum to one"), FMath::IsNearlyEqual(
            Body.Gas.Nitrogen + Body.Gas.Oxygen + Body.Gas.CarbonDioxide + Body.Gas.Argon, 1., 1.e-12));
        TestTrue(TEXT("Polar surface is colder"), Pole.TemperatureK < Equator.TemperatureK);
        const double MeanP = (Equator.PressurePa * 2. + Pole.PressurePa) / 3.;
        const double RecoveredMass = MeanP * 4. * UE_DOUBLE_PI * Radius * Radius / Equator.GravityMS2;
        TestTrue(TEXT("Area mean surface pressure recovers the specified inventory"),
            FMath::Abs(RecoveredMass / Body.AtmosphereMassKg - 1.) < 1.e-12);
        TestTrue(TEXT("Near-surface flow is equatorward"), Mid.NorthWindMS < 0. && South.NorthWindMS > 0.);
        TestTrue(TEXT("Symmetric east winds"), FMath::IsNearlyEqual(Mid.EastWindMS, South.EastWindMS, 1.e-9));
        TestTrue(TEXT("Pole and equator stay regular"),
            FMath::Abs(Pole.EastWindMS) < 1.e-8 && FMath::Abs(Equator.NorthWindMS) < 1.e-8);

        const FOptics Optical = SampleOptics(Body, 0., Body.DustOpticalDepth);
        const FOptics High = SampleOptics(Body, Optical.DustHeightKm * 1000., Body.DustOpticalDepth);
        TestTrue(TEXT("Blue scatters more than red"), Optical.Blue > Optical.Green && Optical.Green > Optical.Red);
        TestTrue(TEXT("Dust profile integrates to its authored optical depth"),
            FMath::IsNearlyEqual(Optical.DustExtinction * Optical.DustHeightKm, Body.DustOpticalDepth, 1.e-10));
        TestTrue(TEXT("Dust falls by one e-fold at its scale height"),
            FMath::IsNearlyEqual(High.DustExtinction / Optical.DustExtinction, FMath::Exp(-1.), 1.e-10));
        TestTrue(TEXT("Fixed path clears with altitude"), High.GreenTransmission(10.) > Optical.GreenTransmission(10.));
        TestTrue(TEXT("Above the rendered atmosphere light passes unattenuated"),
            SampleOptics(Body, 9000. * Optical.GasHeightKm, Body.DustOpticalDepth).GreenTransmission(10.) == 1.);
        TestTrue(TEXT("Transmission composes along a horizontal path"),
            FMath::IsNearlyEqual(Optical.GreenTransmission(10.), FMath::Square(Optical.GreenTransmission(5.)), 1.e-12));

        double PreviousPressure = Mid.PressurePa;
        const double SampleAltitudes[] = {100., 0.8 * Mid.ScaleHeightM, 3. * Mid.ScaleHeightM, 9. * Mid.ScaleHeightM};
        for (double Altitude : SampleAltitudes)
        {
            const FSample Here = Sample(Body, Altitude, 0.6);
            const double Gradient = 0.5 * (Sample(Body, Altitude + 1., 0.6).PressurePa
                - Sample(Body, Altitude - 1., 0.6).PressurePa);
            TestTrue(TEXT("Air pressure decreases through each layer"),
                Here.PressurePa < PreviousPressure && Here.PressurePa > 0.);
            PreviousPressure = Here.PressurePa;
            TestTrue(TEXT("Numerical pressure gradient balances local weight"),
                FMath::Abs(Gradient / (-Here.DensityKgM3 * Here.GravityMS2) - 1.) < 1.e-5);
        }

        TestTrue(TEXT("Cabin above exterior pressure gives positive difference"),
            PressureDifferencePa(Mid.PressurePa + 4000., Mid) > 3999.9);
        TestTrue(TEXT("Vacuum chamber gives negative difference"), PressureDifferencePa(0., Mid) < 0.);
        const double Outside = Mid.PressurePa;
        const double Vent6 = LockerPressurePa(LockerSetpointPa, Outside, 6., true);
        TestTrue(TEXT("One vent time constant leaves 1/e of the original difference"),
            FMath::IsNearlyEqual((Vent6 - Outside) / (LockerSetpointPa - Outside), FMath::Exp(-1.), 1.e-10));
        const double Refilled = LockerPressurePa(Vent6, LockerSetpointPa, 12., false);
        TestTrue(TEXT("Reversing valve preserves pressure and refills without overshoot"),
            LockerPressurePa(Vent6, LockerSetpointPa, 0., false) == Vent6 &&
            Refilled > Vent6 && Refilled < LockerSetpointPa);
        TestTrue(TEXT("Split elapsed intervals recover the same pressure"),
            FMath::IsNearlyEqual(LockerPressurePa(Vent6, Outside, 9., true),
                LockerPressurePa(LockerSetpointPa, Outside, 15., true), 1.e-8));
        const FSample Space = Sample(Body, 10. * Radius);
        TestTrue(TEXT("Deep space has no drag or ambient pressure"),
            Space.DensityKgM3 == 0. && Space.PressurePa == 0. && Space.EastWindMS == 0.);
        TestTrue(TEXT("Gravity continues as inverse square in space"),
            FMath::IsNearlyEqual(Space.GravityMS2, Equator.GravityMS2 / 121., 1.e-10));
    }
    return true;
}
#endif
