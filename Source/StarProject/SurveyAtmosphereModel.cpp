#include "SurveyAtmosphereModel.h"

#include <algorithm>
#include <cmath>

namespace SurveyAtmosphere
{
    namespace
    {
        constexpr double Pi = 3.14159265358979323846;
        constexpr double GravitationalConstant = 6.67430e-11;
        constexpr double UniversalGasConstant = 8.314462618;
        // Equilibrium column inventories are world-building inputs. Escape, outgassing
        // and chemistry are not integrated over geological time.
        constexpr FPlanet Planets[] = {
            { TEXT("Meridian"), 1500., 5050., 4.01e17, 252., 28., 29.,
                { .25, 0., .74, .01 }, .075 },
            { TEXT("Ferrum"),   4900., 5550., 3.17e17, 310., 52., 19.,
                { .09, 0., .89, .02 }, .12 },
            { TEXT("Rime"),     2200., 2600., 6.09e17, 126., 20., 44.,
                { .99, 0., 0., .01 }, .015 },
            { TEXT("Cinder"),   3400., 3550., 3.87e15, 278., 42., 33.,
                { .02, 0., .97, .01 }, .003 }
        };
        static_assert(sizeof(Planets) / sizeof(FPlanet) == PlanetCount);
    }

    const FPlanet& GetPlanet(int32 Index)
    {
        return Planets[Index >= 0 && Index < PlanetCount ? Index : 0];
    }

    double GravityAtAltitude(const FPlanet& Planet, double AltitudeM)
    {
        const double Radius = Planet.RadiusKm * 1000.;
        const double Ratio = Radius / (Radius + std::max(AltitudeM, -0.01 * Radius));
        return (4. * Pi / 3.) * GravitationalConstant * Planet.BulkDensityKgM3 * Radius * Ratio * Ratio;
    }

    FSample Sample(const FPlanet& Planet, double AltitudeM, double LatitudeRad)
    {
        const double Radius = Planet.RadiusKm * 1000.;
        // The column spans exterior gas and shallow terrain depressions only.
        const double Altitude = std::max(AltitudeM, -0.01 * Radius);
        const double Distance = Radius + Altitude;
        const double RadiusRatio = Radius / Distance;
        const double SurfaceGravity = GravityAtAltitude(Planet, 0.);
        FSample Result;
        Result.GravityMS2 = SurfaceGravity * RadiusRatio * RadiusRatio;
        if (Planet.AtmosphereMassKg <= 0.) return Result;

        const FGasMix& Gas = Planet.Gas;
        const double MolarMass = 0.0280134 * Gas.Nitrogen + 0.0319988 * Gas.Oxygen
            + 0.0440095 * Gas.CarbonDioxide + 0.039948 * Gas.Argon;
        const double GasConstant = UniversalGasConstant / MolarMass;
        // Representative constant molar heat capacities, J/(mol K).
        const double SpecificHeat = (29.12 * Gas.Nitrogen + 29.38 * Gas.Oxygen
            + 37.13 * Gas.CarbonDioxide + 20.79 * Gas.Argon) / MolarMass;
        const double Latitude = std::clamp(LatitudeRad, -Pi / 2., Pi / 2.);
        const double SinLatitude = std::sin(Latitude);
        const double SinSquared = SinLatitude * SinLatitude;
        const double SurfaceT = Planet.SurfaceTemperatureK - Planet.PoleCoolingK * SinSquared;
        const double SurfaceH = GasConstant * SurfaceT / SurfaceGravity;
        const double GeopotentialHeight = Altitude * RadiusRatio;
        // End the continuum column at a negligible pressure. This is a gameplay
        // cutoff, not a calculated exobase; the exosphere is outside this model.
        if (GeopotentialHeight >= 20. * SurfaceH) return Result;

        // Thin-shell inventory: mean surface pressure = atmospheric weight / area.
        // The spherical area mean of sin^2(latitude) is 1/3. This small
        // prescribed pressure anomaly redistributes air without changing its mean.
        const double MeanP = Planet.AtmosphereMassKg * SurfaceGravity / (4. * Pi * Radius * Radius);
        constexpr double PressureContrast = 0.014;
        const double PressureFactor = 1. + PressureContrast * (SinSquared - 1. / 3.);
        const double SurfaceP = MeanP * PressureFactor;

        // Integrate dP/dz=-rho*g(z) in geopotential height. Use a subadiabatic
        // tropospheric lapse and match both temperature and pressure to an
        // isothermal upper layer. The lapse fraction and lid are climate inputs.
        const double Lapse = 0.65 * SurfaceGravity / SpecificHeat;
        const double LidT = 0.78 * SurfaceT;
        const double LidHeight = (SurfaceT - LidT) / Lapse;
        Result.TemperatureK = std::max(LidT, SurfaceT - Lapse * GeopotentialHeight);
        const double LogPressureRatio = (SurfaceGravity / (GasConstant * Lapse))
            * std::log(Result.TemperatureK / SurfaceT)
            - SurfaceGravity * std::max(0., GeopotentialHeight - LidHeight) / (GasConstant * LidT);
        Result.PressurePa = SurfaceP * std::exp(LogPressureRatio);
        Result.DensityKgM3 = Result.PressurePa / (GasConstant * Result.TemperatureK);
        Result.ScaleHeightM = GasConstant * Result.TemperatureK / Result.GravityMS2;

        // Axisymmetric, steady horizontal balance of thermal pressure forcing,
        // Coriolis and Rayleigh drag. No longitude, storm or weather time step.
        // d(log P)/d(latitude) is analytic on both sides of the layer boundary.
        const double SinDoubleLatitude = 2. * SinLatitude * std::cos(Latitude);
        const double Gradient = SinDoubleLatitude * (PressureContrast / PressureFactor
            - Planet.PoleCoolingK * SurfaceGravity * GeopotentialHeight
            / (GasConstant * SurfaceT * Result.TemperatureK));
        const double NorthAcceleration = -GasConstant * Result.TemperatureK * Gradient / Distance;
        const double Coriolis = (4. * Pi / (Planet.RotationHours * 3600.)) * SinLatitude;
        constexpr double Drag = 1. / (6. * 3600.);
        const double Balance = Drag * Drag + Coriolis * Coriolis;
        // Restrict this lower-atmosphere closure to the appreciable gas layer.
        const double WindWeight = std::clamp((7. - GeopotentialHeight / SurfaceH) / 3., 0., 1.);
        Result.EastWindMS = WindWeight * NorthAcceleration * Coriolis / Balance;
        Result.NorthWindMS = WindWeight * NorthAcceleration * Drag / Balance;
        return Result;
    }

    FOptics SampleOptics(const FPlanet& Planet, double AltitudeM, double DustOpticalDepth)
    {
        // One spherical exponential column, as used by UE Sky Atmosphere.
        const FSample Surface = Sample(Planet, 0., std::asin(1. / std::sqrt(3.)));
        FOptics Optics{};
        if (Surface.PressurePa <= 0.) return Optics;
        Optics.GasHeightKm = Surface.ScaleHeightM / 1000.;
        Optics.DustHeightKm = .12 * Optics.GasHeightKm;
        const double HeightKm = std::max(-.01 * Planet.RadiusKm, AltitudeM / 1000.);
        if (HeightKm >= 8. * Optics.GasHeightKm) return Optics;
        const FGasMix& Gas = Planet.Gas;
        // Molecular cross sections at 525.07 nm, Jordan et al. (2019), Table 1.
        const double Sigma = 1.e-31 * (5.60 * Gas.Nitrogen + 4.93 * Gas.Oxygen
            + 14.1 * Gas.CarbonDioxide + 4.82 * Gas.Argon);
        const double NumberDensity = Surface.PressurePa / (1.380649e-23 * Surface.TemperatureK);
        const double Beta = NumberDensity * Sigma * 1000. * std::exp(-HeightKm / Optics.GasHeightKm);
        Optics.Red = Beta * std::pow(525.07 / 680., 4.);
        Optics.Green = Beta * std::pow(525.07 / 550., 4.);
        Optics.Blue = Beta * std::pow(525.07 / 440., 4.);
        Optics.DustExtinction = std::max(0., DustOpticalDepth) / Optics.DustHeightKm
            * std::exp(-HeightKm / Optics.DustHeightKm);
        return Optics;
    }

    double FOptics::GreenTransmission(double DistanceKm) const
    {
        // Beer-Lambert along a local constant-altitude path. Green aerosol
        // scattering and absorption use the same spectral weights as the renderer.
        return std::exp(-std::max(0., DistanceKm) * (Green + DustExtinction * (.93 * .95 + .07)));
    }

    double PressureDifferencePa(double InteriorPressurePa, const FSample& Exterior)
    {
        return InteriorPressurePa - Exterior.PressurePa;
    }

    double LockerPressurePa(double InitialPa, double ReservoirPa, double ElapsedSeconds, bool bVenting)
    {
        // At fixed temperature, n = PV/(RT). The assumed net molar flow is
        // S(P_reservoir - P)/(RT), giving an exact exponential for a fixed reservoir.
        constexpr double FreeVolumeM3 = .72;
        const double ConductanceM3S = bVenting ? .12 : .06;
        const double Fraction = -std::expm1(-ConductanceM3S * std::max(0., ElapsedSeconds) / FreeVolumeM3);
        return InitialPa + (ReservoirPa - InitialPa) * Fraction;
    }
}
