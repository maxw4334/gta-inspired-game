// Trees lean and flutter, more with height above the ground. Shared by what is seen and the shadow it casts, so the two move together.
vec3 windSwayAt(vec3 rel, vec3 inPos, bool leaf, float t) {
    vec3 w = rel + g.camPos.xyz;
    float h = max(w.y - max(terrainHeightAt(w.xz), g.worldInfo.z), 0.0);
    float ws = length(g.wind.xy);
    if (ws > 0.1 && h > 0.5) {
        vec2 wd = g.wind.xy / ws;
        float phase = dot(w.xz, vec2(0.031, 0.047));
        float bend = h * h * 0.0032 * min(ws / 10.0, 2.0);
        // slow trunk sway (~0.1-0.15 Hz) with a gentle secondary gust term
        float sway = 0.8 + 0.2 * sin(t * (0.7 + ws * 0.02) + phase) + 0.06 * sin(t * 1.6 + phase * 2.3);
        rel.xz += wd * bend * sway;
        rel.y -= bend * bend * 0.08;
        if (leaf) { // fronds flutter
            // coherent per-frond motion: phase varies smoothly along the frond, not per vertex
            float fp = phase * 7.0 + dot(inPos.xz, vec2(0.35, 0.27));
            float f = sin(t * (2.2 + ws * 0.06) + fp) * 0.008 * min(ws, 18.0) * min(h * 0.1, 1.0);
            rel += vec3(-wd.y, 0.6, wd.x) * f;
        }
    }
    return rel;
}
vec3 windSway(vec3 rel, vec3 inPos, bool leaf) { return windSwayAt(rel, inPos, leaf, g.camPos.w); }
