#include "game/weapons.h"
#include <algorithm>

//                         name        dmg  intvl  spread pel range mag reload auto   price ammo$ pack impulse snd 2h
const WeaponDef WEAPONS[W_COUNT] = {
    {"Fists",            22.f, 0.60f, 0.000f, 1,   1.8f,  0, 0.0f, false,    0,    0,  0,  3.5f, 0, false},
    {"Pistol",           47.f, 0.30f, 0.010f, 1, 120.f,  12, 1.9f, false,  300,   60, 36,  2.5f, 1, false},
    {"SMG",              26.f, 0.075f, 0.028f, 1, 90.f,  30, 2.3f, true,  1250,  120, 90,  2.0f, 2, true},
    {"Shotgun",          24.f, 0.85f, 0.040f, 8,  45.f,   6, 3.1f, false, 1600,  100, 24,  2.2f, 3, true},
    {"Assault Rifle",    54.f, 0.11f, 0.010f, 1, 220.f,  30, 2.6f, true,  3200,  200, 90,  3.0f, 4, true},
    {"Grenades",          0.f, 0.90f, 0.000f, 1,  40.f,   1, 0.5f, false,  500,  400,  5,  0.0f, 0, false},
    {"Harbor Six",       78.f, .55f, .008f, 1, 135.f, 6, 2.7f, false, 850, 90, 18, 4.f, 1, false},
    {"Compact Carbine",  34.f, .09f, .016f, 1, 155.f, 24, 2.f, true, 2250, 145, 72, 2.3f, 4, true},
    {"Marksman",        105.f, .65f, .003f, 1, 310.f, 8, 3.f, false, 4400, 240, 24, 4.f, 4, true},
};

void Arsenal::give(int w, int rounds) {
    owned[w] = true;
    reserve[w] += rounds;
    if (clip[w] == 0 && WEAPONS[w].mag > 0) {
        int take = std::min(WEAPONS[w].mag, reserve[w]);
        clip[w] += take; reserve[w] -= take;
    }
}

void Arsenal::select(int w) {
    if (w < 0 || w >= W_COUNT || !owned[w] || w == current) return;
    current = w;
    reloadTimer = 0;
    cooldown = std::max(cooldown, 0.45f); // draw time
}

void Arsenal::sidearm() {
    const int least = WEAPONS[W_PISTOL].mag * 3;
    if (!owned[W_PISTOL] || total(W_PISTOL) < least) give(W_PISTOL, least - total(W_PISTOL));
}

bool Arsenal::cycle(int dir) {
    for (int i = 1; i < W_COUNT; i++) {
        int w = ((current + dir * i) % W_COUNT + W_COUNT) % W_COUNT;
        if (owned[w] && (w == W_FIST || total(w) > 0)) { if (w == current) return false; select(w); return true; }
    }
    return false;
}

void Arsenal::startReload() {
    const WeaponDef& d = def();
    if (d.mag <= 0 || reloadTimer > 0 || clip[current] >= d.mag || reserve[current] <= 0) return;
    reloadTimer = d.reload;
}

void Arsenal::update(float dt) {
    cooldown = std::max(0.f, cooldown - dt);
    if (reloadTimer > 0) {
        reloadTimer -= dt;
        if (reloadTimer <= 0) {
            reloadTimer = 0;
            int need = def().mag - clip[current];
            int take = std::min(need, reserve[current]);
            clip[current] += take; reserve[current] -= take;
        }
    }
}
