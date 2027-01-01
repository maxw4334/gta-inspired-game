#include "game/weapons.h"
#include <algorithm>

// Fallback for builds without packaged tuning data. Keep IDs append-only.
WeaponDef WEAPONS[W_COUNT] = {
    {"Fists", 22, 0.6f, 0.0f, 1, 1.8f, 0, 0, false, 0, 0, 0, 3.5f, 0, false, "wp_fists", "melee", "none", "melee",
        armory::Slot::Sidearm, 0, 0, 0, 100, 90, 0, false, false, false, 1, {armory::Path::Contact, 0, 0, 0, 0, 0}},
    {"Service 9mm", 47, 0.3f, 0.01f, 1, 120, 12, 1.9f, false, 300, 60, 36, 2.5f, 1, false, "wp_service9", "pistol", "9mm", "semi",
        armory::Slot::Sidearm, 2, 1, 144, 90, 80, 18, true, false, true, 1.5f, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Tactical SMG", 26, 0.075f, 0.028f, 1, 90, 30, 2.3f, true, 1250, 120, 90, 2, 2, true, "wp_tactical_smg", "smg", "9mm", "auto",
        armory::Slot::Longarm, 2, 2, 240, 72, 72, 45, false, false, true, 1.5f, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Pump-Action", 24, 0.85f, 0.04f, 8, 45, 6, 3.1f, false, 1600, 100, 18, 2.2f, 3, true, "wp_pump", "shotgun", "12ga", "pump",
        armory::Slot::Longarm, 2, 3, 60, 60, 50, 9, false, false, false, 1.5f, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Compact AK", 54, 0.11f, 0.01f, 1, 220, 30, 2.6f, true, 3200, 200, 90, 3, 4, true, "wp_compact_ak", "rifle", "7.62", "auto",
        armory::Slot::Longarm, 1, 4, 240, 90, 51, 45, false, false, false, 1.5f, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Frag Grenade", 260, 0.9f, 0.0f, 1, 40, 1, 0.5f, false, 500, 400, 5, 0, 0, false, "wp_frag", "throwable", "frag", "throw",
        armory::Slot::Throwable, 2, 5, 9, 100, 53, 0, false, false, false, 1, {armory::Path::Bounce, 15, 9.81f, 0, 2.6f, 1}},
    {"Heavy Revolver", 78, 0.55f, 0.008f, 1, 135, 6, 2.7f, false, 850, 90, 18, 2.5f, 1, false, "wp_revolver", "revolver", ".44", "double_action",
        armory::Slot::Sidearm, 3, 1, 72, 92, 52, 0, true, false, false, 1.5f, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Standard Carbine", 39, 0.09f, 0.008f, 1, 205, 24, 2, true, 2250, 145, 72, 3, 4, true, "wp_carbine", "rifle", "5.56", "auto",
        armory::Slot::Longarm, 2, 4, 240, 92, 69, 36, false, false, true, 1.5f, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Marksman Rifle", 105, 0.65f, 0.003f, 1, 310, 8, 3, false, 4400, 240, 24, 3, 4, true, "wp_marksman", "rifle", "7.62", "semi",
        armory::Slot::Longarm, 3, 4, 72, 97, 43, 12, false, false, true, 3, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Compact .38", 32, 0.25f, 0.018f, 1, 75, 8, 1.5f, false, 180, 35, 24, 2.5f, 1, false, "wp_compact38", "pistol", ".38", "semi",
        armory::Slot::Sidearm, 1, 1, 96, 82, 95, 12, true, false, false, 1, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Military 9mm", 50, 0.26f, 0.008f, 1, 135, 17, 1.8f, false, 720, 85, 51, 2.5f, 1, false, "wp_military9", "pistol", "9mm", "semi",
        armory::Slot::Sidearm, 3, 1, 153, 92, 75, 26, true, false, true, 1.5f, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Heavy .45", 67, 0.38f, 0.011f, 1, 125, 7, 2.1f, false, 950, 75, 21, 2.5f, 1, false, "wp_heavy45", "pistol", ".45", "semi",
        armory::Slot::Sidearm, 3, 1, 84, 89, 62, 11, true, false, true, 1, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Micro-SMG", 20, 0.065f, 0.038f, 1, 68, 20, 1.8f, true, 900, 90, 60, 2, 2, false, "wp_micro_smg", "smg", "9mm", "auto",
        armory::Slot::Sidearm, 1, 2, 200, 62, 88, 30, true, false, true, 1, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Double-Barrel Sawed-Off", 26, 0.22f, 0.072f, 10, 28, 2, 2.1f, false, 800, 35, 6, 2.2f, 3, true, "wp_sawed_off", "shotgun", "12ga", "break",
        armory::Slot::Longarm, 1, 3, 40, 28, 72, 0, false, false, false, 1, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Combat Shotgun", 21, 0.33f, 0.034f, 9, 55, 8, 3.4f, false, 3650, 170, 24, 2.2f, 3, true, "wp_combat_shotgun", "shotgun", "12ga", "semi",
        armory::Slot::Longarm, 3, 3, 64, 66, 47, 12, false, false, false, 1.5f, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Bolt-Action Sniper", 170, 1.35f, 0.001f, 1, 550, 5, 3.5f, false, 7800, 260, 15, 3, 4, true, "wp_bolt_sniper", "rifle", "7.62", "bolt",
        armory::Slot::Longarm, 4, 4, 35, 99, 25, 0, false, false, true, 5, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Molotov", 22, 1.1f, 0.0f, 1, 32, 1, 0.6f, false, 280, 250, 5, 0, 0, false, "wp_molotov", "throwable", "incendiary", "throw",
        armory::Slot::Throwable, 1, 5, 7, 100, 60, 0, false, false, false, 1, {armory::Path::Fire, 13, 9.81f, 0, 3, 0.45f}},
    {"40mm Grenade Launcher", 325, 1, 0.0f, 1, 105, 1, 1.7f, false, 12500, 425, 1, 3, 4, true, "wp_gl40", "launcher", "40mm", "single",
        armory::Slot::Heavy, 3, 4, 12, 100, 35, 0, false, false, false, 1, {armory::Path::Impact, 39, 9.81f, 0, 2.4f, 1.25f}},
    {"Rocket Launcher", 520, 1.4f, 0.0f, 1, 320, 1, 2.8f, false, 23500, 1200, 1, 3, 4, true, "wp_rpg", "launcher", "rocket", "single",
        armory::Slot::Heavy, 4, 4, 6, 100, 18, 0, false, false, false, 1, {armory::Path::Rocket, 32, 0, 38, 3.35f, 2}},
    {"Service 9 Elite", 54, 0.23f, 0.005f, 1, 145, 18, 1.5f, false, 7200, 115, 54, 2.5f, 1, false, "wp_service_elite", "pistol", "9mm", "semi",
        armory::Slot::Sidearm, 4, 1, 162, 95, 91, 27, true, true, true, 1.5f, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
    {"Carbine Elite", 47, 0.088f, 0.005f, 1, 260, 32, 1.9f, true, 15800, 280, 96, 3, 4, true, "wp_carbine_elite", "rifle", "5.56", "auto",
        armory::Slot::Longarm, 4, 4, 256, 95, 78, 48, false, true, true, 2, {armory::Path::Hitscan, 0, 0, 0, 0, 0}},
};

void Arsenal::give(int w, int rounds) {
    if(w<=W_FIST || w>=W_COUNT || rounds<0)return;
    owned[w] = true;
    rounds=std::min(rounds,std::max(0,WEAPONS[w].maxReserve-reserve[w]+(clip[w]?0:capacity(w))));
    reserve[w] += rounds;
    if (clip[w] == 0 && capacity(w) > 0) {
        int take = std::min(capacity(w), reserve[w]);
        clip[w] += take; reserve[w] -= take;
    }
}

void Arsenal::select(int w) {
    if (w < 0 || w >= W_COUNT || !owned[w] || w == current) return;
    if(stowed>=0 && w!=W_FIST && !WEAPONS[w].driveBy)return;
    if(w!=W_FIST){
        auto slot=WEAPONS[w].slot;
        if(slot==armory::Slot::Sidearm)belt=w;
        else if(slot==armory::Slot::Throwable)pouch=w;
        else shoulder=w;
    }
    current = w;
    reloadTimer = 0;
    cooldown = std::max(cooldown, .7f-.004f*def().handling); // draw time
}

void Arsenal::sidearm() {
    const int least = WEAPONS[W_PISTOL].mag * 3;
    if (!owned[W_PISTOL] || total(W_PISTOL) < least) give(W_PISTOL, least - total(W_PISTOL));
}

bool Arsenal::cycle(int dir) {
    for (int i = 1; i < W_COUNT; i++) {
        int w = ((current + dir * i) % W_COUNT + W_COUNT) % W_COUNT;
        if (owned[w] && (stowed<0 || !w || WEAPONS[w].driveBy) && (w == W_FIST || total(w) > 0)) { if (w == current) return false; select(w); return true; }
    }
    return false;
}

void Arsenal::startReload() {
    const WeaponDef& d = def();
    if (d.mag <= 0 || reloadTimer > 0 || clip[current] >= capacity(current) || reserve[current] <= 0) return;
    reloadTimer = d.reload;
}

void Arsenal::update(float dt) {
    cooldown = std::max(0.f, cooldown - dt);
    if (reloadTimer > 0) {
        reloadTimer -= dt;
        if (reloadTimer <= 0) {
            reloadTimer = 0;
            int need = capacity(current) - clip[current];
            int take = std::min(need, reserve[current]);
            clip[current] += take; reserve[current] -= take;
        }
    }
}

std::vector<Stock> gunShopStock(){
    std::vector<Stock> rows;
    for(int id=1;id<W_COUNT;id++){
        const auto& d=WEAPONS[id];rows.push_back({id,d.family,d.tier,d.exclusive});
    }
    std::stable_sort(rows.begin(),rows.end(),[](const Stock& a,const Stock& b){
        int diff=std::string(a.category).compare(b.category);
        return diff?diff<0:a.tier<b.tier;
    });
    return rows;
}
bool Arsenal::equip(int w,bool car){
    if(w<0 || w>=W_COUNT || !owned[w] || (car && w && !WEAPONS[w].driveBy))return false;
    select(w);return current==w;
}
bool Arsenal::selectDriveBy(){
    if(def().driveBy && total(current)>0)return true;
    if(belt && total(belt)>0 && equip(belt,true))return true;
    for(int w:{W_MICRO,W_PISTOL,W_MILITARY9,W_HEAVY45,W_REVOLVER,W_COMPACT38,W_SERVICE_ELITE})
        if(total(w)>0 && equip(w,true))return true;
    return false;
}
int Arsenal::modPrice(int w,unsigned bit)const{
    if(w<=0 || w>=W_COUNT || !owned[w] || !bit || (bit&(bit-1)) || !(WEAPONS[w].compatible()&bit))return -1;
    if(unlocked[w]&bit)return 0;
    return bit==armory::Optic?(WEAPONS[w].zoom>2?950:350):bit==armory::Extended?250:500;
}
bool Arsenal::toggle(int w,unsigned bit,int& wallet){
    int cost=modPrice(w,bit);
    if(cost<0 || cost>wallet || (current==w && reloading()))return false;
    if(bit==armory::Extended && (mods[w]&bit)){
        int extra=std::max(0,clip[w]-WEAPONS[w].mag);
        if(extra>0 && extra+reserve[w]>WEAPONS[w].maxReserve)return false;
        clip[w]-=extra;reserve[w]+=extra;
    }
    wallet-=cost;unlocked[w]|=bit;mods[w]^=bit;
    return true;
}
int Arsenal::refillPrice(int w)const{
    if(w==-1){int sum=0;for(int i=1;i<W_COUNT;i++)if(owned[i])sum+=refillPrice(i);return sum;}
    if(w<=0 || w>=W_COUNT || !owned[w])return -1;
    const auto& d=WEAPONS[w];
    long long need=std::max(0,d.maxReserve-reserve[w])+std::max(0,capacity(w)-clip[w]);
    return int((need*d.ammoPrice+d.ammoPack-1)/d.ammoPack);
}
bool Arsenal::refill(int w,int& wallet){
    int cost=refillPrice(w);
    if(cost<=0 || cost>wallet)return false;
    wallet-=cost;
    for(int i=1;i<W_COUNT;i++)if(owned[i] && (w==-1 || w==i)){
        clip[i]=capacity(i);reserve[i]=std::max(reserve[i],WEAPONS[i].maxReserve);
        if(current==i)reloadTimer=0;
    }
    return true;
}

void Arsenal::enterCar(){
    if(stowed>=0)return;
    stowed=current;
    if(!def().driveBy)holster();
}
void Arsenal::leaveCar(){
    int prev=stowed;stowed=-1;
    if(prev>=0)select(prev);
}
