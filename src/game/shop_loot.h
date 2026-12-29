#pragma once
#include <algorithm>
#include <limits>

namespace shop_loot {
enum class Tier { Low, Medium, High };
enum class Response { Comply, Hesitate, Flee, Resist };
inline Response reaction(int roll, Tier tier = Tier::Medium) {
    roll = std::clamp(roll, 0, 99);
    const int resistance = tier == Tier::Low ? 0 : tier == Tier::Medium ? 5 : 8;
    if (roll >= 100-resistance) return Response::Resist;
    if (roll >= 90-resistance) return Response::Flee;
    return roll >= 70-resistance ? Response::Hesitate : Response::Comply;
}

class Goods {
    int retail = 0;
public:
    int value() const { return retail; }
    void restore(int amount) { retail = std::max(0, amount); }
    bool take(int amount) {
        if (amount <= 0 || amount > std::numeric_limits<int>::max()-retail) return false;
        retail += amount;
        return true;
    }
    int quote() const { return retail/2 + retail%2; }
    bool sell(int& wallet, int confirmed) {
        if (confirmed <= 0 || confirmed != quote() || wallet > std::numeric_limits<int>::max()-confirmed) return false;
        wallet += confirmed;
        retail = 0;
        return true;
    }
};
}
