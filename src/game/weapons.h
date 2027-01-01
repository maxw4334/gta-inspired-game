#pragma once
#include "game/armory.h"
#include <array>
#include <vector>
#include <string>
#include "game/recoil.h"
// Weapon definitions and the player's inventory.

enum WeaponId : int { W_FIST = 0, W_PISTOL, W_SMG, W_SHOTGUN, W_RIFLE, W_GRENADE, W_REVOLVER, W_CARBINE, W_MARKSMAN,
    W_COMPACT38, W_MILITARY9, W_HEAVY45, W_MICRO, W_SAWED, W_COMBAT, W_SNIPER,
    W_MOLOTOV, W_GL40, W_RPG, W_SERVICE_ELITE, W_CARBINE_ELITE, W_COUNT };

struct WeaponDef {
    const char* name;
    float damage;     // per pellet
    float interval;   // seconds between shots
    float spread;     // radians (aimed); hip fire is wider
    int pellets;
    float range;
    int mag;          // rounds per magazine (grenades: 1)
    float reload;     // seconds
    bool automatic;
    int price;        // to unlock (includes a starting supply)
    int ammoPrice;    // per pack
    int ammoPack;     // rounds per pack
    float impulse;    // knock-back on peds
    int sound;        // audio shot kind
    bool twoHanded;
    const char *mesh, *family, *caliber, *style;
    armory::Slot slot;
    int tier,proxy,maxReserve,accuracy,handling,extended;
    bool driveBy,exclusive,suppressor;
    float zoom;
    armory::Projectile projectile;
    unsigned compatible()const{return (suppressor?1u:0u)|(extended>mag?2u:0u)|(zoom>1?4u:0u);}
};

extern WeaponDef WEAPONS[W_COUNT];

// What is left of a round's damage that far out: shot loses its bite quickly, a rifle round hardly at all.
inline float carry(int w, float d) {
    auto fade=[](float a,float b,float x){
        float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3-2*t);
    };
    auto& def=WEAPONS[w];
    if(def.pellets>1)return 1.f-.70f*fade(.28f*def.range,.85f*def.range,d);
    if(def.proxy==W_RIFLE)return 1.f;
    return 1.f-.35f*fade(30.f,80.f,d);
}
struct Stock { int id; const char* category; int tier; bool exclusive; };
std::vector<Stock> gunShopStock();

struct Arsenal {
    gunfeel::Recoil recoil;
    bool owned[W_COUNT] = {true, false, false, false, false, false};
    int clip[W_COUNT] = {};
    int reserve[W_COUNT] = {};
    unsigned unlocked[W_COUNT]{},mods[W_COUNT]{};
    int current = W_FIST;
    // One quick-access sidearm, one shared shoulder slot, and one throwable.
    int belt=W_FIST,shoulder=W_FIST,pouch=W_FIST,stowed=-1;
    void enterCar();
    void leaveCar();
    int capacity(int w)const{return (mods[w]&armory::Extended)?WEAPONS[w].extended:WEAPONS[w].mag;}
    bool suppressed()const{return (mods[current]&armory::Suppressor)!=0;}
    float optic()const{return (mods[current]&armory::Optic)?def().zoom:1.f;}
    int modPrice(int w,unsigned bit)const;
    bool toggle(int w,unsigned bit,int& wallet);
    int refillPrice(int w)const; // -1 means every owned weapon
    bool refill(int w,int& wallet);
    bool refillAll(int& wallet){return refill(-1,wallet);}
    bool equip(int w,bool inVehicle);
    void holster(){select(W_FIST);}
    bool selectDriveBy();
    float cooldown = 0, reloadTimer = 0;

    const WeaponDef& def() const { return WEAPONS[current]; }
    bool reloading() const { return reloadTimer > 0; }
    int total(int w) const { return clip[w] + reserve[w]; }
    void give(int w, int rounds);
    void select(int w);
    bool cycle(int dir);    // false: nothing else to switch to
    void sidearm();         // never without a pistol and a few magazines for it
    void startReload();
    void update(float dt);  // finishes reloads
};
