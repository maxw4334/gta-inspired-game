#pragma once
// A police radio: every word of a stitched message goes through one and the same box, so that takes made on different days sound
// like one voice on one set. Narrow band, a little grit, the carrier opening and a squelch beep at the end.
#include <algorithm>
#include <cmath>
#include <vector>

struct RadioChain {
    struct Biquad { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float run(float x) { const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; } };
    static Biquad pass(bool high, float hz, float q, float sr) { Biquad f; const float w = 6.2831853f * hz / sr, c = std::cos(w), a = std::sin(w) / (2 * q), n = 1 + a; const float k = high ? (1 + c) * .5f : (1 - c) * .5f; f.b0 = f.b2 = k / n; f.b1 = (high ? -2 : 2) * k / n; f.a1 = -2 * c / n; f.a2 = (1 - a) / n; return f; }
    static Biquad bump(float hz, float q, float db, float sr) { Biquad f; const float A = std::pow(10.f, db / 40), w = 6.2831853f * hz / sr, c = std::cos(w), a = std::sin(w) / (2 * q), n = 1 + a / A; f.b0 = (1 + a * A) / n; f.b1 = f.a1 = -2 * c / n; f.b2 = (1 - a * A) / n; f.a2 = (1 - a / A) / n; return f; }

    // words: mono, all at rate sr. The words are brought to one loudness first; 30 ms of each overlap nothing, 45 ms of air lie between them.
    static std::vector<float> message(const std::vector<std::vector<float>>& words, float sr) {
        std::vector<float> in; const int gap = (int)(sr * .045f); in.assign((size_t)(sr * .09f), 0.f);
        for (auto& w : words) { double e = 0; size_t n = 0; float top = 0; for (float x : w) { top = std::max(top, std::fabs(x)); } for (float x : w) if (std::fabs(x) > top * .08f) { e += x * x; n++; }
            if (!n || !std::isfinite(top)) continue; const float g = std::min(.16f / std::max((float)std::sqrt(e / n), 1e-4f), 8.f); const int edge = (int)std::min<size_t>(w.size() / 4, (size_t)(sr * .004f));
            for (size_t i = 0; i < w.size(); i++) { const float in_ = edge ? std::min({1.f, (i + 1.f) / edge, (w.size() - i) / (float)edge}) : 1.f; in.push_back(w[i] * g * in_); } in.insert(in.end(), gap, 0.f); }
        Biquad hp1 = pass(true, 330, .71f, sr), hp2 = pass(true, 330, .71f, sr), lp1 = pass(false, 3100, .71f, sr), lp2 = pass(false, 3100, .71f, sr), nose = bump(1700, .9f, 5.f, sr), nh = pass(true, 700, .71f, sr), nl = pass(false, 2800, .71f, sr);
        unsigned seed = 22222; float level = 0; std::vector<float> out(in.size());
        for (size_t i = 0; i < in.size(); i++) {
            seed = seed * 1664525u + 1013904223u; const float hiss = nl.run(nh.run((int)seed / 2147483648.f));
            level += (std::fabs(in[i]) - level) * (std::fabs(in[i]) > level ? .02f : .0006f); const float even = .22f / std::max(level, .07f); // the set evens out loud and soft
            float x = nose.run(hp2.run(hp1.run(in[i] * std::min(even, 2.4f)))); x = std::tanh(x * 2.6f + .06f) - .06f; x = std::round(x * 220.f) / 220.f; // driven a little too hard, and coarse
            out[i] = lp2.run(lp1.run(x)) * .62f + hiss * .022f * (1.3f - std::min(1.f, level * 4));
        }
        auto tone = [&](float hz, float secs, float vol) { const int n = (int)(secs * sr); for (int i = 0; i < n; i++) { const float e = std::min({1.f, i / (sr * .003f), (n - i) / (sr * .003f)}); out.push_back(std::sin(6.2831853f * hz * i / sr) * vol * e); } };
        auto noise = [&](float secs, float vol, bool dies) { const int n = (int)(secs * sr); for (int i = 0; i < n; i++) { seed = seed * 1664525u + 1013904223u; out.push_back(nl.run(nh.run((int)seed / 2147483648.f)) * vol * (dies ? 1.f - i / (float)n : 1.f)); } };
        noise(.03f, .10f, false); tone(1180, .075f, .20f); noise(.085f, .26f, true); // the beep, and the squelch closing behind it
        const int open = (int)(sr * .028f); for (int i = 0; i < open && i < (int)out.size(); i++) { seed = seed * 1664525u + 1013904223u; out[i] += nl.run(nh.run((int)seed / 2147483648.f)) * .22f * (1.f - i / (float)open); } // and it opening
        for (float& x : out) x = std::isfinite(x) ? std::clamp(x, -1.f, 1.f) : 0.f; return out;
    }
};
