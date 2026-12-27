#pragma once
// The fast way round a road course: the road's centre line is laid out as evenly spaced points, then the line is
// pulled as straight as the kerbs allow (outside, inside, outside), and each car gets the speed it can carry at every
// point, working back from the corners for braking and forward for its engine.
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

struct RaceLine {
    std::vector<glm::vec2> centre, line; // x east, y south
    std::vector<glm::vec2> knots;        // the junctions it goes through
    std::vector<float> knotAt;           // and how far along they are
    std::vector<float> half;             // how far from the centre a car may be, at each point
    std::vector<float> bend;             // of the line, 1/m
    float step = 5.f, length = 0;
    bool loop = false;
    int size() const { return (int)centre.size(); }
    int wrap(int i) const { int n = size(); return loop ? ((i % n) + n) % n : std::clamp(i, 0, n - 1); }
    glm::vec2 at(const std::vector<glm::vec2>& p, float s) const { // s: metres from the first point
        float f = s / step; int i = (int)std::floor(f);
        if (!loop && f <= 0) return p.front();
        if (!loop && f >= size() - 1) return p.back();
        return glm::mix(p[wrap(i)], p[wrap(i + 1)], f - (float)i);
    }
    glm::vec2 dir(const std::vector<glm::vec2>& p, float s) const {
        glm::vec2 d = at(p, s + 2.5f) - at(p, s - 2.5f); float l = glm::length(d);
        return l > 1e-3f ? d / l : glm::vec2(0, 1);
    }

    // knots: the corners of the route; widths[i]: usable half width from knot i to the next.
    bool build(const std::vector<glm::vec2>& k, const std::vector<float>& widths, bool closed, int rounds = 1800) {
        loop = closed; knots = k; centre.clear(); half.clear(); knotAt.clear(); length = 0;
        const int legs = (int)k.size() - (closed ? 0 : 1);
        if (legs < 1 || (int)widths.size() < legs) return false;
        for (int i = 0; i < legs; i++) { knotAt.push_back(length); length += glm::length(k[(i + 1) % k.size()] - k[i]); }
        if (!closed) knotAt.push_back(length);
        if (length < 100.f) return false;
        const int n = std::max(8, (int)std::lround(length / 5.f)) + (closed ? 0 : 1);
        step = length / (float)(closed ? n : n - 1);
        std::vector<int> leg(n);
        int g = 0;
        for (int i = 0; i < n; i++) {
            float s = step * (float)i;
            while (g + 1 < legs && knotAt[g + 1] <= s) g++;
            glm::vec2 a = k[g], b = k[(g + 1) % k.size()]; float l = std::max(glm::length(b - a), 1e-3f);
            centre.push_back(a + (b - a) * std::min(1.f, (s - knotAt[g]) / l)); half.push_back(widths[g]); leg[i] = g;
        }
        line = centre;
        // back onto the road: into the nearest of the legs around this point
        auto keep = [&](glm::vec2 p, int i) {
            glm::vec2 best = p; float least = 1e30f;
            for (int o = -2; o <= 2; o++) {
                int q = leg[i] + o; if (closed) q = (q + legs) % legs; else if (q < 0 || q >= legs) continue;
                glm::vec2 a = k[q], ab = k[(q + 1) % k.size()] - a;
                glm::vec2 c = a + ab * std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f), d = p - c;
                float l = glm::length(d), out = l - widths[q];
                if (out <= 0) return p;
                if (out < least) { least = out; best = c + d * (widths[q] / l); }
            }
            return best;
        };
        const int lo = closed ? 0 : 2, hi = closed ? n : n - 2; // the ends of a sprint stay where they are
        for (int r = 0; r < rounds; r++)
            for (int i = lo; i < hi; i++) {
                const glm::vec2 a = line[wrap(i - 2)], b = line[wrap(i - 1)], p = line[i], c = line[wrap(i + 1)], d = line[wrap(i + 2)];
                glm::vec2 smooth = (4.f * (b + c) - a - d) / 6.f; // least change of bend
                line[i] = keep(p + (smooth - p) * 0.9f + ((b + c) * 0.5f - p) * 0.06f, i);
            }
        bend.assign(n, 0.f);
        for (int i = 0; i < n; i++) {
            glm::vec2 a = line[wrap(i - 2)], p = line[i], c = line[wrap(i + 2)], u = p - a, v = c - p;
            float w = glm::length(u) * glm::length(v) * glm::length(c - a);
            bend[i] = w > 1e-3f ? 2.f * std::fabs(u.x * v.y - u.y * v.x) / w : 0.f;
        }
        return true;
    }

    // The speed to be doing at every point. side, slow: what the tyres give in corners and under the brakes (m/s2);
    // pull: what is left of the engine's push at a speed.
    template <class Pull> std::vector<float> speeds(float side, float slow, float top, Pull pull) const {
        const int n = size(); std::vector<float> v(n);
        for (int i = 0; i < n; i++) v[i] = std::min(top, std::sqrt(side / std::max({bend[i], bend[wrap(i - 1)] * 0.9f, bend[wrap(i + 1)] * 0.9f, 1e-4f})));
        for (int pass = 0; pass < (loop ? 2 : 1); pass++) {
            for (int i = n - (loop ? 1 : 2); i >= 0; i--) { // turning uses up part of the grip
                int j = wrap(i + 1); float d = glm::length(line[j] - line[i]), used = std::min(1.f, v[j] * v[j] * bend[i] / side);
                v[i] = std::min(v[i], std::sqrt(v[j] * v[j] + 2.f * d * slow * std::sqrt(std::max(0.1f, 1.f - used * used))));
            }
        }
        for (int pass = 0; pass < (loop ? 2 : 1); pass++)
            for (int i = loop ? 0 : 1; i < n; i++) {
                int j = wrap(i - 1); float d = glm::length(line[i] - line[j]);
                v[i] = std::min(v[i], std::sqrt(v[j] * v[j] + 2.f * d * std::max(0.2f, pull(v[j])) ) + (loop || i > 1 ? 0.f : 5.f));
            }
        return v;
    }

    // Nearest point to p between two distances along; distances may run past the length on a loop. Returns metres along.
    float nearest(glm::vec2 p, float from, float to, float* off = nullptr) const {
        float best = 1e30f, at_ = from;
        for (int i = (int)std::floor(from / step); i <= (int)std::ceil(to / step); i++) {
            if (!loop && (i < 0 || i + 1 >= size())) continue;
            glm::vec2 a = centre[wrap(i)], ab = centre[wrap(i + 1)] - a;
            float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f), d = glm::length(a + ab * t - p);
            if (d < best - 0.01f) { best = d; at_ = ((float)i + t) * step; }
        }
        if (off) *off = best;
        return at_;
    }
};
