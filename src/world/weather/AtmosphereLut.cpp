#include "src/world/weather/AtmosphereLut.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/AtmosphereQualityProfile.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kFourPi = 4.0f * kPi;
constexpr float kInvFourPi = 0.07957747154594767f;
constexpr float kRadianceScale = 12.0f;

inline float saturate(float v) { return std::clamp(v, 0.0f, 1.0f); }

inline glm::vec3 maxVec3(const glm::vec3& v, float lo) {
    return glm::vec3(std::max(v.x, lo), std::max(v.y, lo), std::max(v.z, lo));
}

// Solve |origin + t*dir| = radius for the positive exit hit.
bool raySphereExit(const glm::vec3& origin, const glm::vec3& dir, float radius,
                   float& tOut) {
    const float b = glm::dot(origin, dir);
    const float c = glm::dot(origin, origin) - radius * radius;
    const float disc = b * b - c;
    if (disc < 0.0f) return false;
    const float root = std::sqrt(disc);
    const float t = -b + root;
    if (t <= 0.0f) return false;
    tOut = t;
    return true;
}

// Returns a positive distance when the ray hits the ground sphere.
float raySphereEnter(const glm::vec3& origin, const glm::vec3& dir,
                     float radius) {
    const float b = glm::dot(origin, dir);
    const float c = glm::dot(origin, origin) - radius * radius;
    const float disc = b * b - c;
    if (disc < 0.0f) return -1.0f;
    const float root = std::sqrt(disc);
    const float t0 = -b - root;
    const float t1 = -b + root;
    if (t0 > 1.0e-3f) return t0;
    if (t1 > 1.0e-3f) return t1;
    return -1.0f;
}

inline float rayleighPhase(float mu) {
    return (3.0f / (16.0f * kPi)) * (1.0f + mu * mu);
}

inline float miePhase(float mu, float g) {
    const float gg = std::clamp(g, -0.95f, 0.95f);
    const float g2 = gg * gg;
    const float denom = std::pow(std::max(1.0f + g2 - 2.0f * gg * mu, 1.0e-4f), 1.5f);
    return (1.0f - g2) / std::max(denom, 1.0e-4f) * kInvFourPi;
}

// Bilinear sample of an 8-bit-row RGBA float table (u/v in [0,1]).
glm::vec3 sampleRGBA2D(const float* data, int w, int h, float u, float v,
                       bool wrapU, bool clampV) {
    if (!data || w <= 0 || h <= 0) return glm::vec3(0.0f);
    float x = u * static_cast<float>(w) - 0.5f;
    float y = v * static_cast<float>(h) - 0.5f;
    int x0 = static_cast<int>(std::floor(x));
    int y0 = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    auto wrapIndex = [w](int i) {
        i %= w;
        return i < 0 ? i + w : i;
    };
    auto clampIndex = [h](int i) {
        return std::clamp(i, 0, h - 1);
    };
    int x1 = x0 + 1;
    if (wrapU) {
        x0 = wrapIndex(x0);
        x1 = wrapIndex(x1);
    } else {
        x0 = std::clamp(x0, 0, w - 1);
        x1 = std::clamp(x1, 0, w - 1);
    }
    int y1 = y0 + 1;
    if (clampV) {
        y0 = clampIndex(y0);
        y1 = clampIndex(y1);
    } else {
        y0 = clampIndex(y0);
        y1 = clampIndex(y1);
    }
    auto fetch = [data, w](int ix, int iy) {
        const size_t idx = (static_cast<size_t>(iy) * static_cast<size_t>(w) +
                            static_cast<size_t>(ix)) * 4u;
        return glm::vec3(data[idx], data[idx + 1], data[idx + 2]);
    };
    const glm::vec3 a = fetch(x0, y0);
    const glm::vec3 b = fetch(x1, y0);
    const glm::vec3 c = fetch(x0, y1);
    const glm::vec3 d = fetch(x1, y1);
    return glm::mix(glm::mix(a, b, fx), glm::mix(c, d, fx), fy);
}

glm::vec3 sampleRGB3D(const float* data, int w, int h, int d, float u, float v,
                      float wCoord, bool wrapU) {
    if (!data || w <= 0 || h <= 0 || d <= 0) return glm::vec3(0.0f);
    float fx = u * static_cast<float>(w) - 0.5f;
    float fy = v * static_cast<float>(h) - 0.5f;
    float fz = wCoord * static_cast<float>(d) - 0.5f;
    int x0 = static_cast<int>(std::floor(fx));
    int y0 = static_cast<int>(std::floor(fy));
    int z0 = static_cast<int>(std::floor(fz));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    const float tz = fz - static_cast<float>(z0);
    auto wrap = [w](int i) {
        i %= w;
        return i < 0 ? i + w : i;
    };
    auto clamp = [](int i, int n) { return std::clamp(i, 0, n - 1); };
    const int xs[2] = {wrapU ? wrap(x0) : clamp(x0, w),
                       wrapU ? wrap(x0 + 1) : clamp(x0 + 1, w)};
    const int ys[2] = {clamp(y0, h), clamp(y0 + 1, h)};
    const int zs[2] = {clamp(z0, d), clamp(z0 + 1, d)};
    auto fetch = [data, w, h](int ix, int iy, int iz) {
        const size_t idx =
            ((static_cast<size_t>(iz) * static_cast<size_t>(h) +
              static_cast<size_t>(iy)) * static_cast<size_t>(w) +
             static_cast<size_t>(ix)) * 4u;
        return glm::vec3(data[idx], data[idx + 1], data[idx + 2]);
    };
    auto lerpZ = [&](int ix, int iy) {
        return glm::mix(fetch(ix, iy, zs[0]), fetch(ix, iy, zs[1]), tz);
    };
    const glm::vec3 c00 = lerpZ(xs[0], ys[0]);
    const glm::vec3 c10 = lerpZ(xs[1], ys[0]);
    const glm::vec3 c01 = lerpZ(xs[0], ys[1]);
    const glm::vec3 c11 = lerpZ(xs[1], ys[1]);
    return glm::mix(glm::mix(c00, c10, tx), glm::mix(c01, c11, tx), ty);
}

// Resample a source RGBA float table into destination storage dimensions.
void resample2D(const std::vector<float>& src, int sw, int sh,
                std::vector<float>& dst, int dw, int dh) {
    dst.assign(static_cast<size_t>(dw) * static_cast<size_t>(dh) * 4u, 0.0f);
    for (int y = 0; y < dh; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(dh);
        for (int x = 0; x < dw; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(dw);
            const glm::vec3 c = sampleRGBA2D(src.data(), sw, sh, u, v, false, true);
            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(dw) +
                                static_cast<size_t>(x)) * 4u;
            dst[idx] = c.x;
            dst[idx + 1] = c.y;
            dst[idx + 2] = c.z;
            dst[idx + 3] = 1.0f;
        }
    }
}

void resample3D(const std::vector<float>& src, int sw, int sh, int sd,
                std::vector<float>& dst, int dw, int dh, int dd) {
    dst.assign(static_cast<size_t>(dw) * static_cast<size_t>(dh) *
                   static_cast<size_t>(dd) * 4u,
               0.0f);
    for (int z = 0; z < dd; ++z) {
        const float wCoord = (static_cast<float>(z) + 0.5f) / static_cast<float>(dd);
        for (int y = 0; y < dh; ++y) {
            const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(dh);
            for (int x = 0; x < dw; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(dw);
                const glm::vec3 c =
                    sampleRGB3D(src.data(), sw, sh, sd, u, v, wCoord, true);
                const size_t idx =
                    ((static_cast<size_t>(z) * static_cast<size_t>(dh) +
                      static_cast<size_t>(y)) * static_cast<size_t>(dw) +
                     static_cast<size_t>(x)) * 4u;
                dst[idx] = c.x;
                dst[idx + 1] = c.y;
                dst[idx + 2] = c.z;
                dst[idx + 3] = 1.0f;
            }
        }
    }
}

} // namespace

void AtmosphereLut::bake(const AtmosphereSettings& settings,
                         AtmosphereQuality quality) {
    const AtmosphereQualityProfile profile =
        AtmosphereQualityProfile::forQuality(quality);
    const float scale = std::isfinite(settings.scatteringScale)
                            ? std::max(settings.scatteringScale, 0.0f)
                            : 1.0f;
    betaR_ = maxVec3(settings.rayleigh, 0.0f) * scale;
    const float aerosol = std::clamp(settings.aerosolDensity, 0.0f, 4.0f);
    betaM_ = maxVec3(settings.mie, 0.0f) * scale * aerosol;
    betaO_ = glm::vec3(0.65f, 1.0f, 0.30f) *
             (1.4e-6f * std::max(settings.absorption, 0.0f));
    planetRadius_ = std::clamp(settings.planetRadiusKm, 100.0f, 30000.0f) * 1000.0f;
    topAltitude_ = std::clamp(settings.atmosphereThicknessKm, 5.0f, 500.0f) * 1000.0f;
    topAltitude_ = std::min(topAltitude_, planetRadius_ * 0.5f);
    scaleHR_ = std::max(settings.atmosphereHeight, 500.0f);
    scaleHM_ = std::max(1200.0f, scaleHR_ * 0.15f);
    mieG_ = std::clamp(settings.mieAnisotropy, -0.95f, 0.95f);
    multiScatter_ = std::max(settings.multiScattering, 0.0f);
    skyExposure_ = std::max(settings.skyExposure, 0.0f);

    effTransmittanceWidth_ =
        std::clamp(profile.transmittanceWidth, 8, kTransmittanceStorageWidth);
    effTransmittanceHeight_ =
        std::clamp(profile.transmittanceHeight, 4, kTransmittanceStorageHeight);
    effSkyWidth_ = std::clamp(profile.skyLutAzimuth, 4, kSkyStorageWidth);
    effSkyHeight_ = std::clamp(profile.skyLutElevation, 4, kSkyStorageHeight);
    effSkyDepth_ = std::clamp(profile.skyLutSunElevation, 4, kSkyStorageDepth);
    integrationSteps_ = std::clamp(profile.skyIntegrationSteps, 4, 32);

    bakeTransmittance();
    bakeSky();
    valid_ = true;
}

void AtmosphereLut::bakeTransmittance() {
    std::vector<float> temp(
        static_cast<size_t>(effTransmittanceWidth_) *
            static_cast<size_t>(effTransmittanceHeight_) * 4u,
        0.0f);

    // 48-64 samples through the spherical shell. Uniform steps are adequate
    // for the compact LUT; the shader samples it bilinearly.
    constexpr int kSteps = 48;
    for (int y = 0; y < effTransmittanceHeight_; ++y) {
        const float v =
            (static_cast<float>(y) + 0.5f) / static_cast<float>(effTransmittanceHeight_);
        const float altitude = v * v * topAltitude_;
        const float radius = planetRadius_ + altitude;
        for (int x = 0; x < effTransmittanceWidth_; ++x) {
            const float u =
                (static_cast<float>(x) + 0.5f) / static_cast<float>(effTransmittanceWidth_);
            const float zenith = u * kPi;
            const float sinZ = std::sin(zenith);
            const float cosZ = std::cos(zenith);
            const glm::vec3 origin(0.0f, radius, 0.0f);
            const glm::vec3 dir(sinZ, cosZ, 0.0f);

            float tTop = 0.0f;
            glm::vec3 trans(0.0f);
            const bool hitsTop = raySphereExit(origin, dir, planetRadius_ + topAltitude_, tTop);
            const float tGround = raySphereEnter(origin, dir, planetRadius_);
            if (hitsTop && !(tGround > 1.0e-3f && tGround < tTop)) {
                glm::vec3 tau(0.0f);
                const float ds = tTop / static_cast<float>(kSteps);
                for (int i = 0; i < kSteps; ++i) {
                    const float t = (static_cast<float>(i) + 0.5f) * ds;
                    const glm::vec3 p = origin + dir * t;
                    const float h = std::max(glm::length(p) - planetRadius_, 0.0f);
                    const float rhoR = std::exp(-h / scaleHR_);
                    const float rhoM = std::exp(-h / scaleHM_);
                    const float z = (h - ozoneCenter_) / ozoneHalfWidth_;
                    const float rhoO = std::exp(-z * z);
                    tau += (betaR_ * rhoR + betaM_ * rhoM + betaO_ * rhoO) * ds;
                }
                trans = glm::exp(-tau);
            }
            const size_t idx =
                (static_cast<size_t>(y) * static_cast<size_t>(effTransmittanceWidth_) +
                 static_cast<size_t>(x)) * 4u;
            temp[idx] = trans.x;
            temp[idx + 1] = trans.y;
            temp[idx + 2] = trans.z;
            temp[idx + 3] = 1.0f;
        }
    }
    resample2D(temp, effTransmittanceWidth_, effTransmittanceHeight_,
               transmittance_, kTransmittanceStorageWidth,
               kTransmittanceStorageHeight);
}

glm::vec3 AtmosphereLut::sampleTransmittanceStorage(float altitudeMeters,
                                                    float cosZenith) const {
    if (!valid_ && transmittance_.empty()) return glm::vec3(1.0f);
    const float alt = std::clamp(altitudeMeters, 0.0f, topAltitude_);
    const float zenith = std::acos(std::clamp(cosZenith, -1.0f, 1.0f));
    const float u = zenith / kPi;
    const float v = std::sqrt(alt / topAltitude_);
    return sampleRGBA2D(transmittance_.data(), kTransmittanceStorageWidth,
                        kTransmittanceStorageHeight, u, v, false, true);
}

void AtmosphereLut::bakeSky() {
    std::vector<float> temp(
        static_cast<size_t>(effSkyWidth_) * static_cast<size_t>(effSkyHeight_) *
            static_cast<size_t>(effSkyDepth_) * 4u,
        0.0f);

    // Observer at sea level, planet centre at the origin. The LUT is invariant
    // under yaw/translation, so the sun's horizontal azimuth is fixed along +X.
    const glm::vec3 origin(0.0f, planetRadius_, 0.0f);
    const int steps = integrationSteps_;
    for (int z = 0; z < effSkyDepth_; ++z) {
        const float wCoord =
            (static_cast<float>(z) + 0.5f) / static_cast<float>(effSkyDepth_);
        const float sinSunElev = 2.0f * wCoord * wCoord - 1.0f;
        const float cosSunElev = std::sqrt(std::max(1.0f - sinSunElev * sinSunElev, 0.0f));
        const glm::vec3 sunDir(cosSunElev, sinSunElev, 0.0f);

        for (int y = 0; y < effSkyHeight_; ++y) {
            const float v =
                (static_cast<float>(y) + 0.5f) / static_cast<float>(effSkyHeight_);
            const float rawViewY = 2.0f * v * v - 1.0f;
            // Below-horizon texels mirror the horizon so bilinear filtering
            // across y=0 never pulls toward black.
            const float sinViewElev = std::max(rawViewY, 0.0f);
            const float cosViewElev =
                std::sqrt(std::max(1.0f - sinViewElev * sinViewElev, 0.0f));

            for (int x = 0; x < effSkyWidth_; ++x) {
                const float u =
                    (static_cast<float>(x) + 0.5f) / static_cast<float>(effSkyWidth_);
                const float deltaAz = (u - 0.5f) * 2.0f * kPi;
                const glm::vec3 viewDir(cosViewElev * std::cos(deltaAz),
                                        sinViewElev,
                                        cosViewElev * std::sin(deltaAz));

                glm::vec3 radiance(0.0f);
                float tTop = 0.0f;
                if (raySphereExit(origin, viewDir, planetRadius_ + topAltitude_,
                                  tTop)) {
                    const float mu = glm::dot(viewDir, sunDir);
                    const float phaseR = rayleighPhase(mu);
                    const float phaseM = miePhase(mu, mieG_);
                    glm::vec3 Tview(1.0f);
                    glm::vec3 tauView(0.0f);
                    float tPrev = 0.0f;
                    for (int i = 0; i < steps; ++i) {
                        const float s = (static_cast<float>(i) + 1.0f) /
                                        static_cast<float>(steps);
                        // Quadratic spacing packs samples near the observer,
                        // where the exponential density and horizon path
                        // change fastest.
                        const float t = tTop * s * s;
                        const float ds = t - tPrev;
                        const float tm = 0.5f * (t + tPrev);
                        const glm::vec3 p = origin + viewDir * tm;
                        const float radius = glm::length(p);
                        const float h = std::max(radius - planetRadius_, 0.0f);
                        const float rhoR = std::exp(-h / scaleHR_);
                        const float rhoM = std::exp(-h / scaleHM_);
                        const float zz = (h - ozoneCenter_) / ozoneHalfWidth_;
                        const float rhoO = std::exp(-zz * zz);
                        const glm::vec3 sigma =
                            betaR_ * rhoR + betaM_ * rhoM + betaO_ * rhoO;
                        const glm::vec3 Tstep = glm::exp(-sigma * ds);
                        const glm::vec3 Tmid = Tview * glm::exp(-sigma * (0.5f * ds));
                        const glm::vec3 up = p / std::max(radius, 1.0f);
                        const glm::vec3 Tsun =
                            sampleTransmittanceStorage(h, glm::dot(up, sunDir));
                        const glm::vec3 scatter =
                            betaR_ * (rhoR * phaseR) + betaM_ * (rhoM * phaseM);
                        radiance += Tmid * scatter * Tsun * ds;
                        Tview *= Tstep;
                        tauView += sigma * ds;
                        tPrev = t;
                    }

                    // Isotropic multiple-scattering lift (two-stream style):
                    // bounded, zero for zero scattering/sun, and naturally
                    // fades at night. This is an approximation, not a second
                    // ray-marched integral.
                    if (multiScatter_ > 0.0f) {
                        const glm::vec3 TsunGround =
                            sampleTransmittanceStorage(0.0f, sunDir.y);
                        const float sunUp = std::max(sunDir.y, 0.0f);
                        const float skyOpen = 1.0f - glm::exp(-tauView.g);
                        const glm::vec3 ambient =
                            glm::vec3(0.35f, 0.48f, 0.65f) *
                            (multiScatter_ * 0.18f * (0.25f + 0.75f * sunUp) *
                             skyOpen);
                        radiance += TsunGround * ambient;
                    }
                }
                radiance *= kRadianceScale * skyExposure_;
                if (!(radiance.x == radiance.x) || !(radiance.y == radiance.y) ||
                    !(radiance.z == radiance.z)) {
                    radiance = glm::vec3(0.0f);
                }
                radiance = glm::max(radiance, glm::vec3(0.0f));
                const size_t idx =
                    ((static_cast<size_t>(z) * static_cast<size_t>(effSkyHeight_) +
                      static_cast<size_t>(y)) * static_cast<size_t>(effSkyWidth_) +
                     static_cast<size_t>(x)) * 4u;
                temp[idx] = radiance.x;
                temp[idx + 1] = radiance.y;
                temp[idx + 2] = radiance.z;
                temp[idx + 3] = 1.0f;
            }
        }
    }
    resample3D(temp, effSkyWidth_, effSkyHeight_, effSkyDepth_,
               sky_, kSkyStorageWidth, kSkyStorageHeight, kSkyStorageDepth);
}

glm::vec3 AtmosphereLut::sampleTransmittance(float altitudeMeters,
                                             float cosZenith) const {
    if (!valid_) return glm::vec3(1.0f);
    return sampleTransmittanceStorage(altitudeMeters, cosZenith);
}

glm::vec3 AtmosphereLut::sunTransmittance(float altitudeMeters,
                                          const glm::vec3& sunDir) const {
    const float len2 = glm::dot(sunDir, sunDir);
    const glm::vec3 d = len2 > 1.0e-12f ? sunDir / std::sqrt(len2)
                                        : glm::vec3(0.0f, 1.0f, 0.0f);
    return sampleTransmittance(altitudeMeters, d.y);
}

glm::vec3 AtmosphereLut::sampleSkyRaw(const glm::vec3& dir,
                                      const glm::vec3& sunDir) const {
    if (!valid_) return glm::vec3(0.0f);
    const float dirLen2 = glm::dot(dir, dir);
    const float sunLen2 = glm::dot(sunDir, sunDir);
    glm::vec3 d = dirLen2 > 1.0e-12f ? dir / std::sqrt(dirLen2)
                                     : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 s = sunLen2 > 1.0e-12f ? sunDir / std::sqrt(sunLen2)
                                           : glm::vec3(0.0f, 1.0f, 0.0f);
    const float viewY = std::max(d.y, 0.0f);
    const float vCoord = std::sqrt(saturate(0.5f + 0.5f * viewY));
    const float wCoord = std::sqrt(saturate(0.5f + 0.5f * s.y));
    // Relative azimuth in the horizontal plane, wrapped to [-pi, pi].
    float delta = std::atan2(d.z, d.x) - std::atan2(s.z, s.x);
    delta = std::atan2(std::sin(delta), std::cos(delta));
    const float uCoord = delta / (2.0f * kPi) + 0.5f;
    return sampleRGB3D(sky_.data(), kSkyStorageWidth, kSkyStorageHeight,
                       kSkyStorageDepth, uCoord, vCoord, wCoord, true);
}

glm::vec3 AtmosphereLut::sampleSky(const glm::vec3& dir,
                                   const glm::vec3& sunDir,
                                   float cameraAltitudeMeters) const {
    glm::vec3 radiance = sampleSkyRaw(dir, sunDir);
    const float alt = std::max(cameraAltitudeMeters, 0.0f);
    const float h01 = saturate(alt / 6000.0f);
    const float rho = std::exp(-std::clamp(alt / std::max(scaleHR_, 1.0f),
                                           0.0f, 30.0f));
    const float densityScale = (1.0f - h01) + h01 * (0.35f + 0.65f * rho);
    const glm::vec3 tUp = sampleTransmittance(alt, 1.0f);
    const glm::vec3 tGround = sampleTransmittance(0.0f, 1.0f);
    const glm::vec3 ratio = tUp / glm::max(tGround, glm::vec3(0.05f));
    return radiance * densityScale *
           glm::mix(glm::vec3(1.0f), ratio, 0.10f);
}

std::size_t AtmosphereLut::memoryBytes() const {
    return transmittance_.size() * sizeof(float) +
           sky_.size() * sizeof(float);
}
