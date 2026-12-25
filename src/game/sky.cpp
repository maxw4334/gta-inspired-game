#include "game/sky.h"

namespace {
const vec3 betaR(5.8e-6f, 13.5e-6f, 33.1e-6f);
const float betaM = 21e-6f;
const float Hr = 7994.f, Hm = 1200.f;
const float Re = 6360e3f, Ra = 6420e3f;

bool raySphere(vec3 o, vec3 d, float r, float& t1) {
    float b = glm::dot(o, d), c = glm::dot(o, o) - r * r;
    float disc = b * b - c;
    if (disc < 0) return false;
    t1 = -b + std::sqrt(disc);
    return t1 > 0;
}

vec3 transmittance(vec3 o, vec3 d) {
    float t1; if (!raySphere(o, d, Ra, t1)) return vec3(1);
    const int N = 12; float ds = t1 / N; float odR = 0, odM = 0;
    for (int i = 0; i < N; i++) {
        vec3 p = o + d * (ds * (i + 0.5f));
        float h = glm::length(p) - Re;
        if (h < 0) return vec3(0);
        odR += std::exp(-h / Hr) * ds; odM += std::exp(-h / Hm) * ds;
    }
    return glm::exp(-(betaR * odR + vec3(betaM * 1.1f * odM)));
}

vec3 scatter(vec3 dir, vec3 sun) {
    vec3 o(0, Re + 2.f, 0);
    float t1; raySphere(o, dir, Ra, t1);
    const int N = 16; float ds = t1 / N;
    float mu = glm::dot(dir, sun);
    float phaseR = 3.f / (16.f * PI) * (1 + mu * mu);
    float gg = 0.76f;
    float phaseM = 3.f / (8.f * PI) * ((1 - gg * gg) * (1 + mu * mu)) / ((2 + gg * gg) * std::pow(1 + gg * gg - 2 * gg * mu, 1.5f));
    vec3 sumR(0), sumM(0); float odR = 0, odM = 0;
    for (int i = 0; i < N; i++) {
        vec3 p = o + dir * (ds * (i + 0.5f));
        float h = glm::length(p) - Re;
        float hr = std::exp(-h / Hr) * ds, hm = std::exp(-h / Hm) * ds;
        odR += hr; odM += hm;
        vec3 tl = transmittance(p, sun);
        vec3 att = glm::exp(-(betaR * odR + vec3(betaM * 1.1f * odM))) * tl;
        sumR += att * hr; sumM += att * hm;
    }
    return (sumR * betaR * phaseR + sumM * betaM * phaseM * 0.45f) * 20.f;
}
}

Lighting computeLighting(float hours, float clouds, float rain, float storm) {
    Lighting L;
    // Sun path: rises in the east (+x), sets in the west (-x), tilted toward the south (+z).
    float ang = (hours - 6.f) / 24.f * 2.f * PI;          // 0 at 6:00 (horizon), PI/2 at noon
    vec3 sun = glm::normalize(vec3(std::cos(ang), std::sin(ang), 0.35f));
    vec3 moon = glm::normalize(vec3(-std::cos(ang + 0.3f), -std::sin(ang + 0.3f), -0.25f));
    L.sunDir = sun;
    L.moonDir = moon;
    float elev = sun.y;
    vec3 sunScatterDir = glm::normalize(vec3(sun.x, std::max(sun.y, 0.02f), sun.z));

    vec3 zen = scatter(vec3(0, 1, 0), sunScatterDir);
    // Horizon: average of the sun side and the far side
    vec3 hzSun = scatter(glm::normalize(vec3(sun.x, 0.04f, sun.z)), sunScatterDir);
    vec3 hzAway = scatter(glm::normalize(vec3(-sun.x, 0.04f, -sun.z)), sunScatterDir);
    vec3 side = scatter(glm::normalize(vec3(-sun.z, 0.04f, sun.x)), sunScatterDir);
    vec3 horizon = (hzSun * 0.25f + hzAway * 0.35f + side * 0.4f);
    vec3 trans = transmittance(vec3(0, Re + 2.f, 0), sunScatterDir);
    // Without ozone the low-sample model yellows the horizon; pull it toward a pale blue of equal luminance
    // while the sun is well up, but leave sunrise/sunset warm.
    {
        float hl = glm::dot(horizon, vec3(0.2126f, 0.7152f, 0.0722f));
        float k = 0.6f * smoothstepf(0.08f, 0.35f, sun.y);
        horizon = glm::mix(horizon, hl * vec3(0.78f, 0.95f, 1.25f), k);
        zen = glm::mix(zen, glm::dot(zen, vec3(0.2126f, 0.7152f, 0.0722f)) * vec3(0.45f, 0.75f, 1.6f), 0.35f * k);
    }

    float dayAmt = smoothstepf(-0.12f, 0.08f, elev);     // fades through civil twilight
    float sunUp = smoothstepf(-0.02f, 0.04f, elev);
    L.sunVisible = sunUp; // clouds shadow per pixel (cloud field in the shaders)
    L.sunColor = trans * 3.2f;
    L.zenith = zen * dayAmt;
    L.horizon = horizon * dayAmt;

    // Night sky
    float night = 1.f - smoothstepf(-0.2f, 0.0f, elev);
    vec3 nightZen(0.004f, 0.007f, 0.018f), nightHor(0.012f, 0.016f, 0.03f);
    L.zenith += nightZen * (1 - dayAmt);
    L.horizon += nightHor * (1 - dayAmt);
    L.night = night;
    L.moonIntensity = std::max(0.f, moon.y) > 0.05f ? night * 0.12f : night * 0.03f;

    // Ambient from the sky dome; ground bounce tinted by the sun.
    L.ambientSky = (L.zenith * 0.65f + L.horizon * 0.5f) * 1.1f + vec3(0.01f, 0.012f, 0.02f);
    L.ambientGround = L.horizon * 0.25f + L.sunColor * 0.06f * sunUp * std::max(elev, 0.f) + vec3(0.006f, 0.006f, 0.008f);

    // Auto exposure keyed on the clear-sky brightness, only partly compensating for cloud, so storms stay dark.
    float lum = glm::dot(L.ambientSky + L.sunColor * L.sunVisible * std::max(elev, 0.f) * 0.5f, vec3(0.2126f, 0.7152f, 0.0722f));
    lum *= 1.f - 0.55f * clouds;
    L.exposure = clampf(0.5f / std::pow(std::max(lum, 0.0005f), 0.5f), 0.35f, 2.6f);

    // What the eye expects over a warm sea at midday: deep blue overhead, pale and clean at the horizon. The scattering
    // above is too coarse to give it, so it is steered there while the sun is well up; dawn and dusk keep their own colours.
    {
        float day = smoothstepf(0.04f, 0.27f, elev);
        L.zenith = glm::mix(L.zenith, vec3(0.085f, 0.235f, 0.60f) / L.exposure, day * 0.92f);
        L.horizon = glm::mix(L.horizon, vec3(0.44f, 0.60f, 0.80f) / L.exposure, day * 0.90f);
        L.ambientSky = glm::mix(L.ambientSky, vec3(0.30f, 0.40f, 0.56f) / L.exposure, day * 0.75f);
        L.ambientGround = glm::mix(L.ambientGround, vec3(0.200f, 0.190f, 0.170f) / L.exposure, day * 0.75f);
    }

    // Clouds / rain grey things out; storms darken the whole sky.
    float grey = saturate(clouds * 0.6f + rain * 0.3f);
    vec3 overcast = vec3(glm::dot(L.horizon, vec3(0.3f, 0.5f, 0.2f)));
    L.horizon = glm::mix(L.horizon, overcast * 0.9f, grey);
    L.zenith = glm::mix(L.zenith, overcast * 0.7f, grey);
    float dark = 1.f - saturate(storm * 0.55f + rain * 0.2f + clouds * 0.1f);
    L.horizon *= dark; L.zenith *= dark;
    L.ambientSky = glm::mix(L.ambientSky, vec3(glm::dot(L.ambientSky, vec3(0.3f, 0.5f, 0.2f))), grey * 0.7f) * dark;
    L.ambientGround *= dark;
    L.clouds = clouds;
    L.wetness = rain;
    L.rain = rain;
    L.storm = storm;

    L.fogDensity = 0.00018f + rain * 0.0005f + (1 - dayAmt) * 0.0001f;
    L.fogFalloff = 0.012f;
    // lights come on early under a storm
    L.cityLights = std::max(smoothstepf(0.25f, -0.02f, elev), saturate(storm * 0.9f + rain * 0.3f) * 0.8f);
    return L;
}
