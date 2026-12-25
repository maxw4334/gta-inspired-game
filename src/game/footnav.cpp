#include "game/footnav.h"
#include <algorithm>
#include <queue>

namespace footnav {
static constexpr float BODY = 0.42f;

static bool blocksBody(const CollisionBox& b, float y) {
    return b.center.y - b.half.y < y + 1.4f && b.center.y + b.half.y > y + 0.6f;
}

bool clearOf(const std::vector<CollisionBox>& boxes, vec2 a, vec2 b, float y) {
    for (auto& bx : boxes) {
        if (!blocksBody(bx, y)) continue;
        // clip the segment against the box in its own frame
        quat inv = glm::conjugate(bx.rot);
        vec3 la = inv * vec3(a.x - bx.center.x, 0, a.y - bx.center.z), lb = inv * vec3(b.x - bx.center.x, 0, b.y - bx.center.z);
        vec3 d = lb - la;
        float t0 = 0, t1 = 1;
        bool miss = false;
        for (int ax : {0, 2}) {
            float h = bx.half[ax] + BODY * 0.8f;
            if (std::fabs(d[ax]) < 1e-5f) { if (std::fabs(la[ax]) > h) miss = true; continue; }
            float u = (-h - la[ax]) / d[ax], v = (h - la[ax]) / d[ax];
            if (u > v) std::swap(u, v);
            t0 = std::max(t0, u); t1 = std::min(t1, v);
        }
        if (!miss && t0 < t1) return false;
    }
    return true;
}

bool path(const WorldData& w, const std::vector<CollisionBox>& cars, vec3 from, vec3 to, std::vector<vec2>& out, float body, bool* reached) {
    struct Timer { // debug: BK_NAV_TRACE reports how long searches take
        double t0 = nowMs();
        ~Timer() {
            static const bool trace = getenv("BK_NAV_TRACE") != nullptr;
            static double sum = 0, worst = 0; static int n = 0;
            double ms = nowMs() - t0; sum += ms; worst = std::max(worst, ms);
            if (trace && ++n % 50 == 0) LOGI("footnav: %d searches, avg %.2f ms, worst %.2f ms", n, sum / n, worst);
        }
    } timer;
    out.clear();
    if (reached) *reached = false;
    vec2 a(from.x, from.z), b(to.x, to.z);
    if (glm::length(b - a) > 90.f) b = a + glm::normalize(b - a) * 90.f; // long trips: one stretch at a time
    const float margin = 34.f;
    vec2 mn = glm::floor(glm::min(a, b) - vec2(margin)), mx = glm::ceil(glm::max(a, b) + vec2(margin));
    int W = (int)(mx.x - mn.x), H = (int)(mx.y - mn.y);
    static std::vector<uint8_t> blocked;
    static std::vector<float> cost;
    static std::vector<int> prev;
    blocked.assign((size_t)W * H, 0);
    auto raster = [&](const CollisionBox& bx) {
        if (!blocksBody(bx, from.y)) return;
        float r = glm::length(vec2(bx.half.x, bx.half.z)) + body;
        int x0 = std::max(0, (int)(bx.center.x - r - mn.x)), x1 = std::min(W - 1, (int)(bx.center.x + r - mn.x));
        int z0 = std::max(0, (int)(bx.center.z - r - mn.y)), z1 = std::min(H - 1, (int)(bx.center.z + r - mn.y));
        if (x0 > x1 || z0 > z1) return;
        quat inv = glm::conjugate(bx.rot);
        for (int z = z0; z <= z1; z++)
            for (int x = x0; x <= x1; x++) {
                vec3 l = inv * vec3(mn.x + x + 0.5f - bx.center.x, 0, mn.y + z + 0.5f - bx.center.z);
                // thin walls must still block a cell: never less than half a cell either side
                if (std::fabs(l.x) < std::max(bx.half.x + body, 0.71f) && std::fabs(l.z) < std::max(bx.half.z + body, 0.71f)) blocked[(size_t)z * W + x] = 1;
            }
    };
    auto chunkOf = [](float v) { return std::clamp((int)((v - HM_ORIGIN) / CHUNK_SIZE), 0, CHUNKS - 1); };
    for (int cz = chunkOf(mn.y - 60.f); cz <= chunkOf(mx.y + 60.f); cz++)
        for (int cx = chunkOf(mn.x - 60.f); cx <= chunkOf(mx.x + 60.f); cx++)
            for (auto& bx : w.chunks[cz][cx].boxes) raster(bx);
    for (auto& c : cars) raster(c);

    auto cell = [&](vec2 p) { return std::clamp((int)(p.y - mn.y), 0, H - 1) * W + std::clamp((int)(p.x - mn.x), 0, W - 1); };
    auto center = [&](int i) { return mn + vec2(i % W + 0.5f, i / W + 0.5f); };
    auto freeNear = [&](vec2 p, int reach) {
        int c = cell(p);
        if (!blocked[c]) return c;
        int best = -1; float bd = 1e9f;
        for (int dz = -reach; dz <= reach; dz++)
            for (int dx = -reach; dx <= reach; dx++) {
                int x = c % W + dx, z = c / W + dz;
                if (x < 0 || z < 0 || x >= W || z >= H || blocked[(size_t)z * W + x]) continue;
                float d = glm::length(center(z * W + x) - p);
                if (d < bd) { bd = d; best = z * W + x; }
            }
        return best;
    };
    int s = freeNear(a, 3), g = freeNear(b, 9);
    if (s < 0 || g < 0) return false;
    bool exact = !blocked[cell(b)];
    cost.assign((size_t)W * H, 1e30f);
    prev.assign((size_t)W * H, -1);
    using QE = std::pair<float, int>;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
    vec2 gp = center(g);
    cost[s] = 0; q.push({0.f, s});
    int closest = s; float cd = glm::length(center(s) - gp);
    while (!q.empty()) {
        auto [f, n] = q.top(); q.pop();
        float h = glm::length(center(n) - gp);
        if (f > cost[n] + h + 0.01f) continue;
        if (h < cd) { cd = h; closest = n; }
        if (n == g) break;
        int x = n % W, z = n / W;
        for (int dz = -1; dz <= 1; dz++)
            for (int dx = -1; dx <= 1; dx++) {
                if (!dx && !dz) continue;
                int nx = x + dx, nz = z + dz;
                if (nx < 0 || nz < 0 || nx >= W || nz >= H) continue;
                int m = nz * W + nx;
                if (blocked[m]) continue;
                if (dx && dz && (blocked[(size_t)z * W + nx] || blocked[(size_t)nz * W + x])) continue; // no squeezing past corners
                float nc = cost[n] + (dx && dz ? 1.414f : 1.f);
                if (nc < cost[m]) { cost[m] = nc; prev[m] = n; q.push({nc + glm::length(center(m) - gp), m}); }
            }
    }
    if (prev[g] < 0 && g != s) { g = closest; exact = false; }
    if (reached) *reached = exact;
    if (g == s) return false;
    static std::vector<vec2> raw;
    raw.clear();
    for (int n = g; n != s && n >= 0; n = prev[n]) raw.push_back(center(n));
    std::reverse(raw.begin(), raw.end());
    if (exact) raw.back() = b;
    // pull the string tight: skip ahead to the furthest cell reachable in a straight line
    auto open = [&](vec2 p, vec2 r) {
        float len = glm::length(r - p);
        int n = std::max(1, (int)(len / 0.4f));
        for (int i = 1; i <= n; i++) if (blocked[cell(glm::mix(p, r, (float)i / n))]) return false;
        return true;
    };
    vec2 at = a;
    for (size_t i = 0; i < raw.size();) {
        size_t k = i;
        for (size_t j = i + 1; j < raw.size() && j < i + 50; j++) if (open(at, raw[j])) k = j;
        out.push_back(raw[k]); at = raw[k]; i = k + 1;
    }
    return !out.empty();
}
}
