#include "src/world/weather/SolarCalculator.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/weather/document/WeatherSimulationConfig.hpp"
#include <glm/glm.hpp>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = 180.0 / kPi;

double clamp01(double value) { return std::clamp(value, 0.0, 1.0); }
double smoothstep(double edge0, double edge1, double x) {
    if (edge1 <= edge0) return x >= edge1 ? 1.0 : 0.0;
    const double t = clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0 - 2.0 * t);
}
double normHour(double hour) {
    double h = std::fmod(hour, 24.0);
    if (h < 0.0) h += 24.0;
    return h;
}
double refractionLiftDeg(double elevationDeg, double refractionDeg) {
    if (refractionDeg <= 0.0 || elevationDeg < -3.0 || elevationDeg > 90.0) return 0.0;
    const double el = std::max(elevationDeg, -1.0);
    const double arcmin = 1.02 / std::tan(glm::radians(el + 10.3 / (el + 5.11)));
    const double bounded = std::clamp(arcmin, 0.0, 35.0);
    return (bounded / 60.0) * (refractionDeg / 0.833) *
           smoothstep(-3.0, 0.0, elevationDeg);
}

struct HourAngles {
    bool alwaysAbove = false; // polar day
    bool alwaysBelow = false; // polar night
    double hourAngleDeg = 0.0;
};

HourAngles hourAngleForAltitude(double latitudeDeg, double declinationDeg,
                                double altitudeDeg) {
    const double lat = latitudeDeg * kPi / 180.0;
    const double dec = declinationDeg * kPi / 180.0;
    const double alt = altitudeDeg * kPi / 180.0;
    const double denom = std::cos(lat) * std::cos(dec);
    if (std::abs(denom) < 1.0e-9) {
        // At the poles the sun is above/below the horizon all day.
        const bool above = std::sin(lat) * std::sin(dec) > std::sin(alt);
        return {above, !above, 0.0};
    }
    const double cosH =
        (std::sin(alt) - std::sin(lat) * std::sin(dec)) / denom;
    if (cosH < -1.0) return {true, false, 0.0};
    if (cosH > 1.0) return {false, true, 0.0};
    return {false, false, std::acos(std::clamp(cosH, -1.0, 1.0)) * kDeg};
}
} // namespace

double SolarCalculator::dayOfYear(int year, int month, int day, double hour) {
    int doy = day;
    for (int m = 1; m < month; ++m)
        doy += WeatherSimulationConfig::daysInMonth(year, m);
    return static_cast<double>(doy) + std::clamp(hour, 0.0, 24.0) / 24.0 - 1.0;
}

double SolarCalculator::solarDeclinationDeg(double dayOfYear) {
    const double gamma = 2.0 * kPi / 365.0 * (dayOfYear - 0.5);
    const double decl =
        0.006918 - 0.399912 * std::cos(gamma) + 0.070257 * std::sin(gamma) -
        0.006758 * std::cos(2.0 * gamma) + 0.000907 * std::sin(2.0 * gamma) -
        0.002697 * std::cos(3.0 * gamma) + 0.00148 * std::sin(3.0 * gamma);
    return decl * kDeg;
}

double SolarCalculator::equationOfTimeMinutes(double dayOfYear) {
    const double gamma = 2.0 * kPi / 365.0 * (dayOfYear - 0.5);
    return 229.18 * (0.000075 + 0.001868 * std::cos(gamma) -
                     0.032077 * std::sin(gamma) -
                     0.014615 * std::cos(2.0 * gamma) -
                     0.040849 * std::sin(2.0 * gamma));
}

SolarPosition SolarCalculator::compute(int year, int month, int day,
                                       double hour,
                                       const WeatherAstronomyConfig& config) {
    SolarPosition out;
    const double doy = dayOfYear(year, month, day, hour);
    const double decl = solarDeclinationDeg(doy);
    const double eqTime = equationOfTimeMinutes(doy);
    const double lat = config.effectiveLatitudeDeg();
    const double hourNorm = normHour(hour);

    // Use the profile longitude to derive a local standard meridian offset,
    // keeping simulated local clock hours aligned near solar noon.
    const double standardMeridian = std::round(config.longitudeDeg / 15.0) * 15.0;
    const double solarTime = hourNorm + eqTime / 60.0 +
                             (config.longitudeDeg - standardMeridian) / 15.0;
    const double hourAngleDeg = 15.0 * (solarTime - 12.0);
    const double H = hourAngleDeg * kPi / 180.0;
    const double latRad = lat * kPi / 180.0;
    const double decRad = decl * kPi / 180.0;
    const double sinEl = std::clamp(
        std::sin(latRad) * std::sin(decRad) +
        std::cos(latRad) * std::cos(decRad) * std::cos(H),
        -1.0, 1.0);
    double elevation = std::asin(sinEl) * kDeg;
    elevation += refractionLiftDeg(elevation, config.atmosphericRefractionDeg);

    // Solar azimuth measured clockwise from north (0=N, 90=E, 180=S).
    const double cosEl = std::max(std::cos(elevation / kDeg), 1.0e-5);
    const double sinAz =
        -std::cos(decRad) * std::sin(H) / cosEl;
    const double cosAz =
        (std::sin(decRad) - std::sin(latRad) * std::sin(elevation / kDeg)) /
        std::max(std::cos(latRad) * cosEl, 1.0e-5);
    double az = std::atan2(sinAz, cosAz) * kDeg;
    az = std::fmod(az + 360.0, 360.0);

    const double horizonAltitude = -static_cast<double>(config.atmosphericRefractionDeg);
    const HourAngles rise = hourAngleForAltitude(lat, decl, horizonAltitude);
    out.polarDay = rise.alwaysAbove;
    out.polarNight = rise.alwaysBelow;
    if (out.polarDay) {
        out.sunriseHour = 0.0;
        out.sunsetHour = 24.0;
        out.daylightHours = 24.0;
    } else if (out.polarNight) {
        out.sunriseHour = 12.0;
        out.sunsetHour = 12.0;
        out.daylightHours = 0.0;
    } else {
        const double h0 = rise.hourAngleDeg / 15.0;
        out.sunriseHour = normHour(12.0 - h0 - eqTime / 60.0 -
                                   (config.longitudeDeg - standardMeridian) / 15.0);
        out.sunsetHour = normHour(12.0 + h0 - eqTime / 60.0 -
                                  (config.longitudeDeg - standardMeridian) / 15.0);
        out.daylightHours = 2.0 * h0;
    }

    auto twilightHours = [&](double altitudeDeg, double& dawn, double& dusk) {
        const HourAngles h = hourAngleForAltitude(lat, decl, altitudeDeg);
        if (h.alwaysAbove) {
            dawn = 0.0; dusk = 24.0;
        } else if (h.alwaysBelow) {
            dawn = 12.0; dusk = 12.0;
        } else {
            const double hh = h.hourAngleDeg / 15.0;
            dawn = normHour(12.0 - hh - eqTime / 60.0 -
                            (config.longitudeDeg - standardMeridian) / 15.0);
            dusk = normHour(12.0 + hh - eqTime / 60.0 -
                            (config.longitudeDeg - standardMeridian) / 15.0);
        }
    };
    twilightHours(config.civilTwilightDeg, out.civilDawnHour, out.civilDuskHour);
    twilightHours(config.nauticalTwilightDeg, out.nauticalDawnHour, out.nauticalDuskHour);
    twilightHours(config.astronomicalTwilightDeg, out.astronomicalDawnHour,
                  out.astronomicalDuskHour);

    if (config.artisticOverride) {
        const double hours = std::clamp<double>(config.artificialDaylightHours, 0.0, 24.0);
        out.daylightHours = hours;
        if (hours >= 24.0) {
            out.polarDay = true; out.polarNight = false;
            out.sunriseHour = 0.0; out.sunsetHour = 24.0;
        } else if (hours <= 0.0) {
            out.polarDay = false; out.polarNight = true;
            out.sunriseHour = 12.0; out.sunsetHour = 12.0;
        } else {
            out.polarDay = false; out.polarNight = false;
            out.sunriseHour = normHour(12.0 - hours * 0.5);
            out.sunsetHour = normHour(12.0 + hours * 0.5);
            // Continuous artistic solar arc between the configured rise/set.
            const double dayPhase = (hourNorm - out.sunriseHour) /
                                    std::max(out.daylightHours, 1.0e-4);
            const double maxElevation = std::max(10.0, 90.0 - std::abs(lat) * 0.65);
            if (dayPhase >= 0.0 && dayPhase <= 1.0) {
                elevation = std::sin(dayPhase * kPi) * maxElevation;
                az = 90.0 + dayPhase * 180.0;
            } else {
                const double nightPhase = std::fmod(
                    hourNorm - out.sunsetHour + 24.0, 24.0) /
                    std::max(24.0 - out.daylightHours, 1.0e-4);
                elevation = -std::sin(std::clamp(nightPhase, 0.0, 1.0) * kPi) *
                            std::min(60.0, 20.0 + std::abs(lat) * 0.4);
                az = 270.0 + std::clamp(nightPhase, 0.0, 1.0) * 180.0;
                if (az >= 360.0) az -= 360.0;
            }
        }
    }

    out.sunElevationDeg = elevation;
    out.sunAzimuthDeg = std::fmod(az + 360.0, 360.0);
    out.isDay = elevation > horizonAltitude;

    if (elevation > horizonAltitude) out.daylightPhase = "Day";
    else if (elevation > config.civilTwilightDeg) out.daylightPhase = "CivilTwilight";
    else if (elevation > config.nauticalTwilightDeg) out.daylightPhase = "NauticalTwilight";
    else if (elevation > config.astronomicalTwilightDeg)
        out.daylightPhase = "AstronomicalTwilight";
    else out.daylightPhase = "Night";

    // darkness01: 0 during the day, ramps to 1 at astronomical twilight.
    out.darkness01 = 1.0 - smoothstep(config.astronomicalTwilightDeg, 0.0, elevation);
    if (out.polarDay) out.darkness01 = 0.0;
    if (out.polarNight) out.darkness01 = 1.0;

    if (out.polarDay) {
        out.timeUntilSunriseMinutes = 0.0;
        out.timeUntilSunsetMinutes = 0.0;
    } else if (out.polarNight) {
        out.timeUntilSunriseMinutes = 0.0;
        out.timeUntilSunsetMinutes = 0.0;
    } else if (out.isDay) {
        double minutes = (out.sunsetHour - hourNorm) * 60.0;
        if (minutes < 0.0) minutes += 1440.0;
        out.timeUntilSunsetMinutes = minutes;
        out.timeUntilSunriseMinutes = 0.0;
    } else {
        double minutes = (out.sunriseHour - hourNorm) * 60.0;
        if (minutes < 0.0) minutes += 1440.0;
        out.timeUntilSunriseMinutes = minutes;
        out.timeUntilSunsetMinutes = 0.0;
    }
    return out;
}
