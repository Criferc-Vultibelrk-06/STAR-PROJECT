#pragma once

#include "CoreTypes.h"

namespace SurveyAtmosphere
{
    constexpr int32 PlanetCount = 4;

    // Volume (mole) fractions for a well-mixed, dry ideal gas.
    struct FGasMix
    {
        double Nitrogen, Oxygen, CarbonDioxide, Argon;
    };

    struct FPlanet
    {
        const TCHAR* Name;
        double RadiusKm;
        double BulkDensityKgM3;
        double AtmosphereMassKg;
        double SurfaceTemperatureK; // equatorial reference temperature
        double PoleCoolingK;
        double RotationHours; // positive for prograde rotation
        FGasMix Gas;
        double DustOpticalDepth; // Authored vertical aerosol extinction at the datum.
    };

    struct FSample
    {
        double GravityMS2 = 0.0;
        double PressurePa = 0.0;
        double DensityKgM3 = 0.0;
        double TemperatureK = 0.0;
        double ScaleHeightM = 0.0;
        double EastWindMS = 0.0;
        double NorthWindMS = 0.0;
    };

    const FPlanet& GetPlanet(int32 Index); // Unknown IDs use the survey planet.
    double GravityAtAltitude(const FPlanet& Planet, double AltitudeM); // m/s²
    // Geometric altitude relative to the reference sphere, irrespective of terrain relief.
    // Exterior vacuum has zero gas fields. Gravity is still defined there.
    FSample Sample(const FPlanet& Planet, double AltitudeM, double LatitudeRad = 0.0);
    struct FOptics
    {
        double Red, Green, Blue; // Molecular scattering in inverse km at 680, 550 and 440 nm.
        double DustExtinction; // Aerosol extinction amplitude in inverse km.
        double GasHeightKm, DustHeightKm;
        double GreenTransmission(double DistanceKm) const;
    };
    FOptics SampleOptics(const FPlanet& Planet, double AltitudeM, double DustOpticalDepth);
    double PressureDifferencePa(double InteriorPressurePa, const FSample& Exterior);

    // Isothermal rigid sample locker with a linear flow regulator or exterior vent.
    constexpr double LockerSetpointPa = 75000.;
    double LockerPressurePa(double InitialPa, double ReservoirPa, double ElapsedSeconds, bool bVenting);
}
