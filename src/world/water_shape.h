#pragma once
#include "builder/nature.h"
#include "world/edits.h"
// A lake or creek as it will be dug: the generator and the World Builder's preview go by the same curve.
inline builder::nature::Body waterBody(const MapEdits::Water& w) { // with rounded corners: a curve through the points, every few meters
    builder::nature::Body b{w.id, w.preset, w.spline, w.channel, w.over, {}}; const int n = (int)w.nodes.size();
    for (int i = 0; i < (w.spline ? n - 1 : n); i++) {
        auto at = [&](int k) -> const MapEdits::WaterNode& { return w.nodes[w.spline ? std::clamp(k, 0, n - 1) : (k % n + n) % n]; };
        const auto &p0 = at(i - 1), &p1 = at(i), &p2 = at(i + 1), &p3 = at(i + 2); const int steps = std::clamp((int)std::ceil(glm::length(p2.p - p1.p) / 3.f), 1, 60);
        for (int s = 0; s < steps; s++) { const float t = s / (float)steps, t2 = t * t, t3 = t2 * t; auto cr = [&](auto a, auto b_, auto c, auto d) { return 0.5f * (2.f * b_ + (c - a) * t + (2.f * a - 5.f * b_ + 4.f * c - d) * t2 + (3.f * b_ - a - 3.f * c + d) * t3); };
            const vec2 p = cr(p0.p, p1.p, p2.p, p3.p); b.nodes.push_back({{p.x, p.y}, lerpf(p1.width, p2.width, t), lerpf(p1.depth, p2.depth, t), lerpf(p1.y, p2.y, t), lerpf(p1.speed, p2.speed, t)}); }
    }
    if (w.spline) { const auto& e = w.nodes.back(); b.nodes.push_back({{e.p.x, e.p.y}, e.width, e.depth, e.y, e.speed}); }
    return b;
}

