// g++ -std=c++20 -Isrc tests/police_search.cpp -o police_search_test
#include "game/police_search.h"
#include <cassert>

struct Point { float x, y; };
struct Node { Point pos; };
struct Edge { int a, b; };
struct Map {
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    std::vector<std::vector<int>> nodeEdges;
};
int main() {
    Point origin{0,0};
    auto freeStreet = [](Point) { return false; };
    Map map;
    assert(police_search::target(map, -1, origin, origin, freeStreet) == -1);
    // Disconnected island, excessive bridge detour, then two reachable streets.
    map.nodes = {{{0,0}}, {{90,0}}, {{0,220}}, {{0,90}}, {{-80,0}}, {{0,-105}}};
    map.edges = {{0,2},{2,3},{0,4},{0,5}};
    map.nodeEdges = {{0,2,3},{},{0,1},{1},{2},{3}};
    assert(police_search::target(map, 0, origin, origin, freeStreet) == 4);
    assert(police_search::target(map, 0, origin, origin, [](Point p){ return p.x < 0; }) == 5);
    assert(police_search::target(map, 4, map.nodes[4].pos, origin, freeStreet) == 5);
    assert(police_search::target(map, 0, origin, Point{500,0}, freeStreet) == -1);
}
