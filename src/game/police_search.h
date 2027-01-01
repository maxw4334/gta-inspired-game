#pragma once
#include <cmath>
#include <functional>
#include <queue>
#include <utility>
#include <vector>

namespace police_search {
// Walk only roads reachable from this car. A nearby island across water
// can be kilometres away by road. Prefer streets another unit isn't sweeping.
template<class Map, class Point, class Occupied>
int target(const Map& map, int start, Point car, Point report, Occupied occupied, Point heading = {}) {
    if (start < 0 || start >= int(map.nodes.size())) return -1;
    auto distance = [](Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); };
    using Visit = std::pair<float, int>;
    std::priority_queue<Visit, std::vector<Visit>, std::greater<Visit>> queue;
    std::vector<float> cost(map.nodes.size(), 551.f);
    cost[start] = distance(car, map.nodes[start].pos);
    queue.emplace(cost[start], start);
    float best = 1e9f;
    int choice = -1;
    while (!queue.empty()) {
        auto [travel, i] = queue.top();
        queue.pop();
        if (travel > cost[i] || travel > 550.f) continue;
        auto p = map.nodes[i].pos;
        float radius = distance(report, p);
        if (radius > 40.f && radius < 260.f && distance(car, p) > 30.f) {
            float score = std::abs(radius - 90.f) + travel * 0.2f + (occupied(p) ? 500.f : 0.f);
            float norm=std::hypot(heading.x,heading.y);
            if(norm>.01f) score-=60.f*((p.x-report.x)*heading.x+(p.y-report.y)*heading.y)/(radius*norm);
            if (score < best) { best = score; choice = i; }
        }
        for (int e : map.nodeEdges[i]) {
            const auto& edge = map.edges[e];
            if constexpr(requires {edge.oneWay;}) if(edge.oneWay && edge.a!=i)continue;
            int j = edge.a == i ? edge.b : edge.a;
            float next = travel + distance(p, map.nodes[j].pos);
            if (next <= 550.f && next < cost[j]) {
                cost[j] = next;
                queue.emplace(next, j);
            }
        }
    }
    return choice;
}
}
