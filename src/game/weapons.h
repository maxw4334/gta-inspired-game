#pragma once
#include "core/common.h"
#include "game/recoil.h"
// Weapon definitions and the player's inventory.

enum WeaponId : int { W_FIST = 0, W_PISTOL, W_SMG, W_SHOTGUN, W_RIFLE, W_GRENADE, W_REVOLVER, W_CARBINE, W_MARKSMAN, W_COUNT };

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
};

extern const WeaponDef WEAPONS[W_COUNT];

// What is left of a round's damage that far out: shot loses its bite quickly, a rifle round hardly at all.
inline float carry(int w, float d) {
    if (w == W_SHOTGUN) return lerpf(1.f, 0.30f, smoothstepf(13.f, 38.f, d));
    if (w == W_RIFLE || w == W_MARKSMAN || w == W_CARBINE) return 1.f;
    return lerpf(1.f, 0.65f, smoothstepf(30.f, 80.f, d));
}

struct Arsenal {
    gunfeel::Recoil recoil;
    bool owned[W_COUNT] = {true, false, false, false, false, false};
    int clip[W_COUNT] = {};
    int reserve[W_COUNT] = {};
    int current = W_FIST;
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
