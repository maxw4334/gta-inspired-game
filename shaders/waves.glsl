// Gerstner waves. Mirrored on the CPU in game/waves.h so boats ride the same surface.
const int NUM_WAVES = 4;
const vec4 WAVES[NUM_WAVES] = vec4[](
    // dir.x, dir.y, wavelength, amplitude
    vec4( 0.80,  0.60, 38.0, 0.38),
    vec4( 0.30,  0.95, 21.0, 0.20),
    vec4(-0.55,  0.83, 13.0, 0.11),
    vec4( 0.95, -0.31,  7.5, 0.06));
vec3 gerstner(vec2 p, float t) {
    vec3 d = vec3(0.0);
    for (int i = 0; i < NUM_WAVES; i++) {
        vec2 dir = normalize(WAVES[i].xy);
        float k = 6.2831853 / WAVES[i].z;
        float c = sqrt(9.81 / k);
        float a = WAVES[i].w;
        float f = k * (dot(dir, p) - c * t);
        float q = 0.6 / (k * a * float(NUM_WAVES));
        d.x += q * a * dir.x * cos(f);
        d.z += q * a * dir.y * cos(f);
        d.y += a * sin(f);
    }
    return d;
}
vec3 gerstnerNormal(vec2 p, float t, float fade) {
    vec3 n = vec3(0.0, 1.0, 0.0);
    for (int i = 0; i < NUM_WAVES; i++) {
        vec2 dir = normalize(WAVES[i].xy);
        float k = 6.2831853 / WAVES[i].z;
        float c = sqrt(9.81 / k);
        float a = WAVES[i].w * fade;
        float f = k * (dot(dir, p) - c * t);
        n.x -= dir.x * k * a * cos(f);
        n.z -= dir.y * k * a * cos(f);
    }
    return normalize(n);
}
