#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace race_timing {
// Distances include completed laps. Store first passages only, so a spin or
// recovery cannot overwrite a faster split. Times are seconds since green.
struct Splits {
    static constexpr float spacing = 10.f;
    std::vector<double> times;
    void prepare(float total) { times.reserve(1 + static_cast<std::size_t>(total / spacing)); }

    double advance(float from, float to, float total, double start, double dt) {
        if (to <= from) return -1;
        auto crossing = [&](float mark) {
            return start + dt * std::clamp((double(mark) - from) / (double(to) - from), 0., 1.);
        };
        while (times.size() * spacing <= std::min(to, total))
            times.push_back(crossing(times.size() * spacing));
        return from < total && to >= total ? crossing(total) : -1;
    }

    bool gap(const Splits& other, double& result) const {
        auto count = std::min(times.size(), other.times.size());
        if (!count) return false;
        result = times[count - 1] - other.times[count - 1];
        return true;
    }
};

// Compare the whole field after the tick. For truly simultaneous finishes
// use starting grid order, independent of the order in which cars update.
template<class Field> void classify(Field& cars) {
    for (auto& r : cars) if (r.finish >= 0) {
        r.order = 0;
        for (const auto& o : cars)
            if (o.finish >= 0 && (o.finish < r.finish || (o.finish == r.finish && o.grid < r.grid))) ++r.order;
    }
}
inline int hundredths(double seconds) { return static_cast<int>(std::lround(seconds * 100.)); }
}
