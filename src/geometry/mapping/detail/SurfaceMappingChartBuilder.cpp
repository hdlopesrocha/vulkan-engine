#include "src/geometry/mapping/detail/SurfaceMappingChartBuilder.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

#include "src/geometry/mapping/SurfaceMappingGeodesic.hpp"
#include "src/geometry/mapping/SurfaceMappingSdf.hpp"

namespace surface_mapping::detail {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr int kMaxSubsteps = 96;
constexpr int kBisectSteps = 12;

glm::vec3 normalizeOr(const glm::vec3& v, const glm::vec3& fallback) {
    const float len = glm::length(v);
    if (!std::isfinite(len) || len < 1.0e-9f) return fallback;
    return v / len;
}

float wrapAngle(float a) {
    a = std::fmod(a, kTwoPi);
    if (a < 0.0f) a += kTwoPi;
    return a;
}

// Solve a tridiagonal system with general diagonal b[0..n-1] and constant
// off-diagonal `off` (sub = super = off). Double precision for stable spline
// second derivatives; n is at most kMaxRadialSteps*2+1 or kMaxRadialCurves.
bool solveTridiagonal(const std::vector<double>& b, double off,
                      const std::vector<double>& rhs,
                      std::vector<double>& x) {
    const int n = static_cast<int>(b.size());
    if (n <= 0) {
        x.clear();
        return true;
    }
    std::vector<double> cp(n, 0.0), dp(n, 0.0);
    const double denom0 = b[0];
    if (std::abs(denom0) < 1.0e-14) return false;
    cp[0] = (n > 1 ? off / denom0 : 0.0);
    dp[0] = rhs[0] / denom0;
    for (int i = 1; i < n; ++i) {
        const double denom = b[i] - off * cp[i - 1];
        if (std::abs(denom) < 1.0e-14) return false;
        cp[i] = (i + 1 < n) ? off / denom : 0.0;
        dp[i] = (rhs[i] - off * dp[i - 1]) / denom;
    }
    x.assign(n, 0.0);
    x[n - 1] = dp[n - 1];
    for (int i = n - 2; i >= 0; --i)
        x[i] = dp[i] - cp[i] * x[i + 1];
    return true;
}

// Cyclic tridiagonal (diag, off, corner) via Sherman-Morrison + Thomas.
// Matrix entries: diag on the diagonal, off on +-1, corner at (0,n-1) and
// (n-1,0). Valid for n >= 3.
bool solveCyclicTridiagonalImpl(int n, double diag, double off, double corner,
                                const std::vector<double>& rhs,
                                std::vector<double>& x) {
    if (n <= 0) {
        x.clear();
        return true;
    }
    if (n == 1) {
        const double d = diag + corner;
        if (std::abs(d) < 1.0e-14) return false;
        x = {rhs[0] / d};
        return true;
    }
    if (n == 2) {
        const double a = diag;
        const double b = off + corner;
        const double det = a * a - b * b;
        if (std::abs(det) < 1.0e-14) return false;
        x = {(a * rhs[0] - b * rhs[1]) / det,
             (a * rhs[1] - b * rhs[0]) / det};
        return true;
    }
    const double gamma = -diag;
    std::vector<double> b(n, diag);
    b[0] = diag - gamma;
    b[n - 1] = diag - corner * corner / gamma;
    std::vector<double> y, z;
    if (!solveTridiagonal(b, off, rhs, y)) return false;
    std::vector<double> u(n, 0.0);
    u[0] = gamma;
    u[n - 1] = corner;
    if (!solveTridiagonal(b, off, u, z)) return false;
    const double denom = 1.0 + z[0] + corner * z[n - 1] / gamma;
    if (std::abs(denom) < 1.0e-14) return false;
    const double fact = (y[0] + corner * y[n - 1] / gamma) / denom;
    x.resize(n);
    for (int i = 0; i < n; ++i) x[i] = y[i] - fact * z[i];
    return true;
}

struct Spline3 {
    std::vector<glm::vec3> base;
    std::vector<glm::vec3> b;
    std::vector<glm::vec3> c;
    std::vector<glm::vec3> d;

    void resize(size_t n) {
        base.assign(n, glm::vec3(0.0f));
        b.assign(n, glm::vec3(0.0f));
        c.assign(n, glm::vec3(0.0f));
        d.assign(n, glm::vec3(0.0f));
    }
};

// Periodic uniform C2 cubic spline through K points at spacing h.
bool solvePeriodicSpline(const std::vector<glm::vec3>& points, float h,
                         Spline3& out) {
    const int n = static_cast<int>(points.size());
    if (n < 3) return false;
    const double hd = static_cast<double>(h);
    const double invH2 = 1.0 / (hd * hd);
    std::vector<double> rhsX(n), rhsY(n), rhsZ(n);
    for (int i = 0; i < n; ++i) {
        const glm::vec3 pPrev = points[(i + n - 1) % n];
        const glm::vec3 pNext = points[(i + 1) % n];
        const glm::vec3 r = float(6.0 * invH2) *
                            (pNext - 2.0f * points[i] + pPrev);
        rhsX[i] = r.x;
        rhsY[i] = r.y;
        rhsZ[i] = r.z;
    }
    std::vector<double> mx, my, mz;
    if (!solveCyclicTridiagonalImpl(n, 4.0, 1.0, 1.0, rhsX, mx) ||
        !solveCyclicTridiagonalImpl(n, 4.0, 1.0, 1.0, rhsY, my) ||
        !solveCyclicTridiagonalImpl(n, 4.0, 1.0, 1.0, rhsZ, mz))
        return false;
    out.resize(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const int next = (i + 1) % n;
        const glm::vec3 m0(static_cast<float>(mx[i]), static_cast<float>(my[i]),
                           static_cast<float>(mz[i]));
        const glm::vec3 m1(static_cast<float>(mx[next]), static_cast<float>(my[next]),
                           static_cast<float>(mz[next]));
        out.base[i] = points[i];
        out.b[i] = (points[next] - points[i]) / h -
                   (h / 6.0f) * (2.0f * m0 + m1);
        out.c[i] = 0.5f * m0;
        out.d[i] = (m1 - m0) / (6.0f * h);
    }
    return true;
}

// Natural uniform C2 cubic spline through n+1 points at spacing h.
bool solveNaturalSpline(const std::vector<glm::vec3>& points, float h,
                        Spline3& out) {
    const int pointCount = static_cast<int>(points.size());
    if (pointCount < 2) return false;
    const int n = pointCount - 1; // segments
    std::vector<glm::vec3> M(pointCount, glm::vec3(0.0f));
    if (n > 1) {
        const int unknowns = n - 1;
        std::vector<double> b(unknowns, 4.0);
        std::vector<double> rhsX(unknowns), rhsY(unknowns), rhsZ(unknowns);
        const double invH2 = 1.0 / (static_cast<double>(h) * h);
        for (int i = 1; i <= n - 1; ++i) {
            const glm::vec3 r = float(6.0 * invH2) *
                (points[i + 1] - 2.0f * points[i] + points[i - 1]);
            rhsX[i - 1] = r.x;
            rhsY[i - 1] = r.y;
            rhsZ[i - 1] = r.z;
        }
        std::vector<double> mx, my, mz;
        if (!solveTridiagonal(b, 1.0, rhsX, mx) ||
            !solveTridiagonal(b, 1.0, rhsY, my) ||
            !solveTridiagonal(b, 1.0, rhsZ, mz))
            return false;
        for (int i = 1; i <= n - 1; ++i)
            M[i] = glm::vec3(static_cast<float>(mx[i - 1]),
                             static_cast<float>(my[i - 1]),
                             static_cast<float>(mz[i - 1]));
    }
    out.resize(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        out.base[i] = points[i];
        out.b[i] = (points[i + 1] - points[i]) / h -
                   (h / 6.0f) * (2.0f * M[i] + M[i + 1]);
        out.c[i] = 0.5f * M[i];
        out.d[i] = (M[i + 1] - M[i]) / (6.0f * h);
    }
    return true;
}

glm::vec3 applyChannel(const glm::vec4& w) {
    return glm::vec3(w.x, w.y, w.z);
}

// Rotate a tangent vector about `normal` by `angle` (Rodrigues).
glm::vec3 rotateAbout(const glm::vec3& t, const glm::vec3& normal, float angle) {
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return c * t + s * glm::cross(normal, t) +
           (1.0f - c) * glm::dot(normal, t) * normal;
}

// Trace one radial curve by a target chord length with curvature-sensitive
// bisection substepping (normal alignment gate) and Newton projection.
bool advanceCurve(const SurfaceMappingSdf& sdf, glm::vec3& p, glm::vec3& n,
                  glm::vec3& t, float targetDistance, float normalAlignment,
                  float radialStep) {
    const float threshold = std::clamp(normalAlignment, 0.05f, 0.99f);
    const float tol = std::max(radialStep * 0.02f, 1.0e-4f);
    float travelled = 0.0f;
    int substeps = 0;
    while (targetDistance - travelled > tol) {
        if (++substeps > kMaxSubsteps) return false;
        const float remaining = targetDistance - travelled;
        auto normalAt = [&](const glm::vec3& q, glm::vec3& outN) -> bool {
            float v = 0.0f;
            glm::vec3 g(0.0f);
            if (!sdf.valueAndGradient(q, v, g)) return false;
            const float gl = glm::length(g);
            if (!std::isfinite(gl) || gl < 1.0e-6f) return false;
            outN = g / gl;
            return true;
        };
        float stepT = remaining;
        glm::vec3 nEnd(0.0f);
        bool okEnd = normalAt(p + t * remaining, nEnd);
        if (!okEnd || glm::dot(nEnd, n) < threshold) {
            float lo = 0.0f;
            float hi = remaining;
            for (int i = 0; i < kBisectSteps; ++i) {
                const float mid = 0.5f * (lo + hi);
                glm::vec3 nm(0.0f);
                if (normalAt(p + t * mid, nm) && glm::dot(nm, n) >= threshold)
                    lo = mid;
                else
                    hi = mid;
            }
            stepT = lo;
        }
        if (stepT < std::max(1.0e-4f, radialStep * 0.002f)) return false;
        const glm::vec3 target = p + t * stepT;
        glm::vec3 pNext(0.0f), nNext(0.0f);
        const float projTol = std::max(1.0e-3f, radialStep * 1.0e-4f);
        if (!SurfaceMappingGeodesic::projectOntoSurface(sdf, target, pNext,
                                                        nNext, 10, projTol))
            return false;
        const glm::vec3 chordVec = pNext - p;
        const float chord = glm::length(chordVec);
        if (!std::isfinite(chord) || chord < 1.0e-5f) return false;
        if (glm::dot(nNext, n) < 0.05f) return false;
        const glm::mat3 R = SurfaceMappingGeodesic::minimalRotation(n, nNext);
        glm::vec3 tNext = R * t;
        tNext = SurfaceMappingGeodesic::projectOntoTangent(tNext, nNext);
        const float tl = glm::length(tNext);
        if (!std::isfinite(tl) || tl < 1.0e-5f) return false;
        tNext /= tl;
        p = pNext;
        n = nNext;
        t = tNext;
        travelled += chord;
        if (!std::isfinite(travelled)) return false;
    }
    return true;
}

// Holonomy smoothing of a closed ring of radial tangents (Madan & Levin):
// solve (cyclic Laplacian + kappa I) theta = (a_i - a_{i+1}) where a_i are
// signed residual misalignments between neighbouring transported tangents.
bool smoothHolonomy(const std::vector<glm::vec3>& normals,
                    std::vector<glm::vec3>& tangents, float strength) {
    const int n = static_cast<int>(normals.size());
    if (n < 3 || tangents.size() != normals.size()) return false;
    const double kappa = std::clamp(static_cast<double>(strength), 1.0e-5, 4.0);
    std::vector<float> wedge(n, 0.0f);
    for (int k = 0; k < n; ++k) {
        const int next = (k + 1) % n;
        const glm::mat3 R = SurfaceMappingGeodesic::minimalRotation(normals[k],
                                                                    normals[next]);
        const glm::vec3 transported = R * tangents[k];
        // Compare the next curve's tangent against the transported previous one
        // in the next curve's tangent plane.
        const glm::vec3& t0 = tangents[next];
        glm::vec3 t1 = transported;
        t1 = SurfaceMappingGeodesic::projectOntoTangent(t1, normals[next]);
        const float tl = glm::length(t1);
        if (!std::isfinite(tl) || tl < 1.0e-6f) return false;
        t1 /= tl;
        const float sn = glm::dot(glm::cross(t0, t1), normals[next]);
        const float cs = glm::clamp(glm::dot(t0, t1), -1.0f, 1.0f);
        float a = std::atan2(sn, cs);
        const float alt = -std::atan2(-sn, cs);
        if (std::abs(alt) < std::abs(a)) a = alt;
        wedge[next] = a;
    }
    std::vector<double> rhs(n);
    for (int k = 0; k < n; ++k) {
        const int next = (k + 1) % n;
        rhs[k] = static_cast<double>(wedge[k] - wedge[next]);
    }
    std::vector<double> theta;
    if (!solveCyclicTridiagonalImpl(n, 2.0 + kappa, -1.0, -1.0, rhs, theta))
        return false;
    for (int k = 0; k < n; ++k) {
        const float th = static_cast<float>(theta[k]);
        if (!std::isfinite(th)) return false;
        glm::vec3 t = rotateAbout(tangents[k], normals[k], th);
        t = SurfaceMappingGeodesic::projectOntoTangent(t, normals[k]);
        const float len = glm::length(t);
        if (!std::isfinite(len) || len < 1.0e-5f) return false;
        tangents[k] = t / len;
    }
    return true;
}

}  // namespace

bool solvePeriodicTridiagonal(int n, double diag, double off, double corner,
                              const std::vector<double>& rhs,
                              std::vector<double>& out) {
    if (n <= 0 || static_cast<int>(rhs.size()) != n) return false;
    return solveCyclicTridiagonalImpl(n, diag, off, corner, rhs, out);
}

bool buildChart(const SurfaceMappingSdf& sdf, const glm::vec3& originIn,
                const glm::vec3& normalIn, const ChartBuildParams& paramsIn,
                ChartRecord& out) {
    out = ChartRecord{};
    const int K = std::clamp(paramsIn.radialCurves & ~1, 4, int(kMaxRadialCurves));
    const float dr = std::max(paramsIn.radialStep, 0.1f);
    const float maxRadius = std::max(paramsIn.maxRadius, dr * 2.0f);
    const int maxSteps = std::clamp(paramsIn.maxRadialSteps, 1,
                                    int(kMaxRadialSteps));
    int targetSteps = std::min(maxSteps, static_cast<int>(std::floor(maxRadius / dr + 1.0e-4f)));
    targetSteps = std::max(targetSteps, 1);

    const glm::vec3 origin = originIn;
    const glm::vec3 normal = normalizeOr(normalIn, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 e1(0.0f), e2(0.0f);
    SurfaceMappingGeodesic::tangentFrame(normal, e1, e2);
    const float dtheta = kTwoPi / float(K);

    std::vector<glm::vec3> P(K, origin);
    std::vector<glm::vec3> N(K, normal);
    std::vector<glm::vec3> T(K);
    for (int k = 0; k < K; ++k) {
        const float theta = float(k) * dtheta;
        T[k] = normalizeOr(std::cos(theta) * e1 + std::sin(theta) * e2, e1);
    }

    std::vector<std::vector<glm::vec3>> control;
    control.reserve(targetSteps);
    int completedSteps = 0;

    for (int s = 0; s < targetSteps; ++s) {
        std::vector<glm::vec3> nextP = P;
        std::vector<glm::vec3> nextN = N;
        std::vector<glm::vec3> nextT = T;
        bool allOk = true;
        for (int k = 0; k < K; ++k) {
            if (!advanceCurve(sdf, nextP[k], nextN[k], nextT[k], dr,
                              paramsIn.normalAlignment, dr)) {
                allOk = false;
                break;
            }
        }
        if (!allOk) break;
        if (!smoothHolonomy(nextN, nextT, paramsIn.holonomyStrength)) break;
        P.swap(nextP);
        N.swap(nextN);
        T.swap(nextT);
        control.push_back(P);
        completedSteps = s + 1;
    }

    if (completedSteps < 2) return false;
    const int sCount = completedSteps;

    // Build natural radial splines per sector and extract the forward half.
    // Per radial segment q and sector k store four vec3 functions:
    //   F0=P_q(k) (base), F1=B_q(k), F2=C_q(k), F3=D_q(k).
    std::array<std::vector<std::vector<glm::vec3>>, 4> radial;
    for (int c = 0; c < 4; ++c) {
        radial[c].assign(static_cast<size_t>(sCount),
                         std::vector<glm::vec3>(static_cast<size_t>(K),
                                                glm::vec3(0.0f)));
    }
    for (int k = 0; k < K; ++k) {
        const int kOpp = (k + K / 2) % K;
        std::vector<glm::vec3> points;
        points.reserve(static_cast<size_t>(2 * sCount + 1));
        for (int r = sCount - 1; r >= 0; --r)
            points.push_back(control[r][kOpp]);
        points.push_back(origin);
        for (int r = 0; r < sCount; ++r)
            points.push_back(control[r][k]);
        Spline3 spline;
        if (!solveNaturalSpline(points, dr, spline)) return false;
        for (int q = 0; q < sCount; ++q) {
            const int seg = q + sCount;
            if (seg >= static_cast<int>(spline.base.size())) return false;
            radial[0][q][k] = spline.base[seg];
            radial[1][q][k] = spline.b[seg];
            radial[2][q][k] = spline.c[seg];
            radial[3][q][k] = spline.d[seg];
        }
    }

    out.origin = origin;
    out.normal = normal;
    out.e1 = e1;
    out.e2 = e2;
    out.radialCount = K;
    out.radialSegments = sCount;
    out.radialStep = dr;
    out.maxRadius = maxRadius;
    out.validityRadius = std::min(maxRadius, float(sCount) * dr);
    out.data.assign(static_cast<size_t>(sCount * K * kChartCellWords),
                    glm::vec4(0.0f));

    // Periodic angular splines for every radial segment function.
    for (int q = 0; q < sCount; ++q) {
        for (int c = 0; c < 4; ++c) {
            Spline3 angular;
            if (!solvePeriodicSpline(radial[c][q], dtheta, angular)) return false;
            for (int k = 0; k < K; ++k) {
                const size_t cellBase =
                    (static_cast<size_t>(q) * K + k) * kChartCellWords;
                const size_t base = cellBase + static_cast<size_t>(c * 4);
                out.data[base + 0] = glm::vec4(angular.base[k], 0.0f);
                out.data[base + 1] = glm::vec4(angular.b[k], 0.0f);
                out.data[base + 2] = glm::vec4(angular.c[k], 0.0f);
                out.data[base + 3] = glm::vec4(angular.d[k], 0.0f);
            }
        }
    }
    out.valid = true;
    return true;
}

bool evaluateChart(const ChartRecord& chart, float r, float theta,
                   glm::vec3& pos, glm::vec3* dPosDr,
                   glm::vec3* dPosDTheta) {
    if (!chart.valid) return false;
    const int segments = chart.radialSegments;
    const int K = chart.radialCount;
    if (segments <= 0 || K < 3 || chart.data.empty()) return false;
    const float dr = chart.radialStep;
    if (!std::isfinite(r) || !std::isfinite(theta) || dr <= 0.0f) return false;
    if (r < -1.0e-4f || r > float(segments) * dr + 1.0e-3f) return false;
    r = std::clamp(r, 0.0f, float(segments) * dr);
    int q = static_cast<int>(std::floor(r / dr));
    if (q >= segments) q = segments - 1;
    if (q < 0) q = 0;
    const float localR = r - float(q) * dr;
    const float dtheta = kTwoPi / float(K);
    const float wrapped = wrapAngle(theta);
    int sector = static_cast<int>(std::floor(wrapped / dtheta));
    sector = ((sector % K) + K) % K;
    const float t = wrapped - float(sector) * dtheta;
    const size_t cellBase =
        (static_cast<size_t>(q) * static_cast<size_t>(K) +
         static_cast<size_t>(sector)) * kChartCellWords;

    std::array<glm::vec3, 4> val{};
    std::array<glm::vec3, 4> der{};
    for (int c = 0; c < 4; ++c) {
        const size_t base = cellBase + static_cast<size_t>(c * 4);
        const glm::vec3 p = applyChannel(chart.data[base + 0]);
        const glm::vec3 b = applyChannel(chart.data[base + 1]);
        const glm::vec3 cc = applyChannel(chart.data[base + 2]);
        const glm::vec3 d = applyChannel(chart.data[base + 3]);
        val[c] = p + b * t + cc * (t * t) + d * (t * t * t);
        der[c] = b + 2.0f * cc * t + 3.0f * d * (t * t);
    }
    const float r2 = localR * localR;
    const float r3 = r2 * localR;
    pos = val[0] + val[1] * localR + val[2] * r2 + val[3] * r3;
    if (dPosDr) {
        *dPosDr = val[1] + 2.0f * val[2] * localR + 3.0f * val[3] * r2;
    }
    if (dPosDTheta) {
        *dPosDTheta = der[0] + der[1] * localR + der[2] * r2 + der[3] * r3;
    }
    return std::isfinite(pos.x) && std::isfinite(pos.y) && std::isfinite(pos.z);
}

bool invertChart(const ChartRecord& chart, const glm::vec3& posIn, float& rOut,
                 float& thetaOut, float& residualOut, int maxIterations,
                 float tolerance) {
    rOut = 0.0f;
    thetaOut = 0.0f;
    residualOut = std::numeric_limits<float>::infinity();
    if (!chart.valid) return false;
    const glm::vec3 rel = posIn - chart.origin;
    const float u0 = glm::dot(rel, chart.e1);
    const float v0 = glm::dot(rel, chart.e2);
    float r = std::clamp(std::sqrt(u0 * u0 + v0 * v0), 1.0e-4f,
                         chart.validityRadius * 1.25f + 0.1f);
    if (r > chart.maxRadius * 1.5f) return false;
    float theta = (r > 1.0e-5f) ? std::atan2(v0, u0) : 0.0f;
    const float maxR = float(chart.radialSegments) * chart.radialStep;
    const float tol = std::max(tolerance, 1.0e-4f);
    const int iters = std::clamp(maxIterations, 1, 24);
    for (int it = 0; it < iters; ++it) {
        glm::vec3 s(0.0f), dDr(0.0f), dDt(0.0f);
        if (!evaluateChart(chart, std::clamp(r, 0.0f, maxR), theta, s,
                           &dDr, &dDt))
            return false;
        const glm::vec3 res = posIn - s;
        const float resLen = glm::length(res);
        if (!std::isfinite(resLen)) return false;
        if (resLen <= tol) {
            if (r < -1.0e-3f || r > chart.validityRadius + tol * 2.0f)
                return false;
            rOut = r;
            thetaOut = theta;
            residualOut = resLen;
            return true;
        }
        const float a = glm::dot(dDr, dDr);
        const float b = glm::dot(dDr, dDt);
        const float c = glm::dot(dDt, dDt);
        const float det = a * c - b * b;
        if (!std::isfinite(det) || det < 1.0e-10f) return false;
        const float rhs1 = glm::dot(dDr, res);
        const float rhs2 = glm::dot(dDt, res);
        float drStep = (rhs1 * c - rhs2 * b) / det;
        float dthStep = (a * rhs2 - b * rhs1) / det;
        if (!std::isfinite(drStep) || !std::isfinite(dthStep)) return false;
        const float maxDr = chart.radialStep * 0.75f;
        drStep = std::clamp(drStep, -maxDr, maxDr);
        dthStep = std::clamp(dthStep, -1.0f, 1.0f);
        r = std::clamp(r + drStep, 0.0f, maxR);
        theta = wrapAngle(theta + dthStep);
    }
    glm::vec3 s(0.0f);
    if (!evaluateChart(chart, std::clamp(r, 0.0f, maxR), theta, s)) return false;
    const float resLen = glm::length(posIn - s);
    residualOut = resLen;
    if (!std::isfinite(resLen) || resLen > tol * 2.0f) return false;
    if (r < -1.0e-3f || r > chart.validityRadius + tol * 2.0f) return false;
    rOut = r;
    thetaOut = theta;
    return true;
}

}  // namespace surface_mapping::detail
