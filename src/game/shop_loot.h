#pragma once
#include <algorithm>
#include <limits>
#include <string>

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

enum class Kind { Mixed, Jewelry, Tech, Cargo };
enum class Buyer { None, Watch, Pawn, Club, Port, Storage };
inline Buyer buyer(const std::string& name) {
    if (name.rfind("Fence - ",0)!=0) return Buyer::None;
    if (name.find("Watch")!=std::string::npos) return Buyer::Watch;
    if (name.find("Pawn")!=std::string::npos) return Buyer::Pawn;
    if (name.find("Lounge")!=std::string::npos) return Buyer::Club;
    if (name.find("Export")!=std::string::npos) return Buyer::Port;
    return Buyer::Storage;
}
inline int wash(int marked, Buyer b, float base) {
    if (b==Buyer::None || marked<=0) return 0;
    return int((long long)marked*(b==Buyer::Club?85:std::clamp(int(base*100+.5f),0,100))/100);
}
class Goods {
    int jewelry=0, tech=0, cargo=0;
    int retail = 0;
public:
    int value() const { return retail; }
    int part(Kind k) const { return k==Kind::Jewelry?jewelry:k==Kind::Tech?tech:k==Kind::Cargo?cargo:retail-jewelry-tech-cargo; }
    void restore(int amount,int j=0,int t=0,int c=0) {
        retail=std::max(0,amount);
        jewelry=std::clamp(j,0,retail);
        tech=std::clamp(t,0,retail-jewelry);
        cargo=std::clamp(c,0,retail-jewelry-tech);
    }
    bool take(int amount,Kind k=Kind::Mixed) {
        if (amount <= 0 || amount > std::numeric_limits<int>::max()-retail) return false;
        retail += amount;
        if(k==Kind::Jewelry) jewelry+=amount;
        if(k==Kind::Tech) tech+=amount;
        if(k==Kind::Cargo) cargo+=amount;
        return true;
    }
    int quote() const { return retail/2 + retail%2; }
    int quote(Buyer b) const {
        if(b==Buyer::None) return 0;
        int bonus=b==Buyer::Watch?jewelry:b==Buyer::Pawn?tech:b==Buyer::Port?cargo:0;
        return quote()+bonus/4;
    }
    bool sell(int& wallet, int confirmed, Buyer b=Buyer::Storage) {
        if (confirmed <= 0 || confirmed != quote(b) || wallet > std::numeric_limits<int>::max()-confirmed) return false;
        wallet += confirmed;
        restore(0);
        return true;
    }
};
}
